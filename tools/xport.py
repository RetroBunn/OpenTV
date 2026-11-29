"""Pair the functions of two sibling engines and say how alike each pair is.

tools/xmatch.py ranks: it says which function to read beside which.  This
decides.  The 1995 engines were built from one source tree on the same day,
so a function they share is not merely similar, it is the same instructions,
and that can be checked exactly once the things a relink changes are taken
out of the comparison:

  * every dword the relocation table marks is an absolute address, and is
    compared as "an address" rather than by value;
  * a call or jump that leaves the function is compared as "a call out";
  * a branch inside the function is compared by which instruction it lands on.

Two functions equal after that are level SAME: same code, same struct
offsets, same constants.  Whatever C was written for one is right for the
other once its addresses are swapped.  Level LAYOUT additionally lets any
displacement or immediate of 0x100 or more differ -- the same code over a
different struct layout or with different table sizes -- and what differed
is listed, because those are exactly the edits the C would need.  Level REGS
is LAYOUT again with the registers renamed: Spanish and Italian were compiled
the same night, and the allocator still chose differently for what is plainly
the same function.  Everything else is DIFF, with a similarity ratio measured
with the register choice and the frame offsets taken out, or has no partner
at all.

Pairs are found from the code alone: functions whose fingerprint is unique
in both images seed the map, and each pair then pairs off the calls the two
make in step, and the addresses they name in step, which is where the data
map comes from.

Usage:
    python tools/xport.py <src.dll> <src-work> <dst.dll> <dst-work>
                          [--names srcdir] [--out prefix]

--names takes the directory whose /* @0x... */ annotations name the source
side.  --out writes <prefix>.funcs.txt and <prefix>.data.txt.
"""
import argparse
import difflib
import os
import sys
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import disasm  # noqa: E402
from disasm import load_analysis  # noqa: E402
from gen_hookmap import scan_annotations  # noqa: E402

# analysis.pickle was written with disasm as __main__
for _n in ("Insn", "Function", "Analysis"):
    setattr(sys.modules["__main__"], _n, getattr(disasm, _n))


def s32(v):
    return v - (1 << 32) if v & 0x80000000 else v


# A register, as (family, width).  The stack pointer keeps its own name: it is
# never something the allocator chose.
REGS = {}
for _f, _names in (("a", ("eax", "ax", "al", "ah")), ("c", ("ecx", "cx", "cl", "ch")),
                   ("d", ("edx", "dx", "dl", "dh")), ("b", ("ebx", "bx", "bl", "bh")),
                   ("si", ("esi", "si")), ("di", ("edi", "di")), ("bp", ("ebp", "bp"))):
    for _n, _w in zip(_names, ("32", "16", "8", "8h")):
        REGS[_n] = (_f, _w)


def blind(r):
    """A register's name with the allocator's choice taken out."""
    return "R" + REGS[r][1] if r in REGS else str(r)


class Shift:
    """Where the fields of the source's object went in the destination's.

    Written lo:hi:delta[,lo:hi:delta...], or as a file of such lines: a
    displacement in [lo, hi) is delta higher in the destination."""

    def __init__(self, text=""):
        if text and os.path.exists(text):
            text = ",".join(l.split("#")[0].strip() for l in open(text))
        self.ranges = [tuple(int(v, 0) for v in r.split(":"))
                       for r in text.split(",") if r.strip()]

    def to(self, v):
        """The destination's displacement for the source's."""
        for lo, hi, delta in self.ranges:
            if lo <= v < hi:
                return v + delta
        return v

    def small(self, v, is_src):
        """A displacement too small to be masked on one side and not on the
        other, as it reads on the side where it is small; or None."""
        for lo, hi, delta in self.ranges:
            if is_src and v >= 0x100 and lo <= v < hi and 0 <= v + delta < 0x100:
                return v + delta
            if not is_src and v >= 0x100 and lo + delta <= v < hi + delta and                     v - delta < 0x100:
                return v - delta
        return None


class Fn:
    """One function, canonicalised at each level."""

    def __init__(self, an, f, shift=None, is_src=True):
        img = an.img
        self.entry = f.entry
        self.size = f.end - f.entry
        idx = {a: i for i, a in enumerate(f.insn_addrs)}
        self.t0, self.t1, self.t2 = [], [], []
        self.regs = []    # per instruction, the registers it names, in order
        self.ext = []     # (insn index, target) for branches that leave
        self.addrs = []   # (insn index, address) for relocated operands
        self.vals = []    # (insn index, kind, base, value) for what LAYOUT masks
        for n, a in enumerate(f.insn_addrs):
            ins = an.insns[a]
            rel = [img.u32(p) for p in range(a, a + ins.size - 3) if p in img.relocs]
            branch = (ins.mnem == "call" or ins.mnem.startswith("j") or
                      ins.mnem.startswith("loop"))
            if branch and len(ins.operands) == 1 and ins.operands[0][0] == "imm":
                tgt = ins.operands[0][1]
                if tgt in idx:
                    tok = "%s @%d" % (ins.mnem, idx[tgt])
                else:
                    tok = "%s EXT" % ins.mnem
                    self.ext.append((n, tgt))
                self.t0.append(tok)
                self.t1.append(tok)
                self.t2.append("%s EXT" % ins.mnem if tgt not in idx else ins.mnem + " @")
                self.regs.append(())
                continue
            p0, p1, p2, rr = [ins.mnem], [ins.mnem], [ins.mnem], []
            for o in ins.operands:
                if o[0] == "reg":
                    p0.append(o[1])
                    p1.append(o[1])
                    p2.append(blind(o[1]))
                    rr.append(o[1])
                elif o[0] == "imm":
                    v = o[1]
                    if v in rel:
                        rel.remove(v)
                        self.addrs.append((n, v))
                        p0.append("ADDR")
                        p1.append("ADDR")
                    else:
                        p0.append("#%x" % v)
                        if abs(s32(v)) >= 0x100:
                            p1.append("#N")
                            self.vals.append((n, "imm", None, v))
                        else:
                            p1.append("#%x" % v)
                    p2.append(p1[-1])
                else:
                    _, base, index, scale, disp, size, seg = o
                    head = "[%s+%s*%d:%d:%s" % (base, index, scale, size, seg)
                    bhead = "[%s+%s*%d:%d:%s" % (blind(base), blind(index), scale, size, seg)
                    rr.extend(r for r in (base, index) if r)
                    if disp in rel:
                        rel.remove(disp)
                        self.addrs.append((n, disp))
                        p0.append(head + "+ADDR]")
                        p1.append(head + "+ADDR]")
                        p2.append(bhead + "+ADDR]")
                    else:
                        p0.append(head + "+%x]" % disp)
                        near = shift.small(disp, is_src) if shift else None
                        if near is not None:
                            p1.append(head + "+%x]" % near)
                            p2.append(bhead + "+%x]" % near)
                        elif abs(s32(disp)) >= 0x100:
                            p1.append(head + "+N]")
                            self.vals.append((n, "disp", base, disp))
                            p2.append(bhead + "+N]")
                        elif base == "esp":
                            # a frame offset moves with what was pushed
                            p1.append(head + "+%x]" % disp)
                            p2.append(bhead + "+F]")
                        else:
                            p1.append(head + "+%x]" % disp)
                            p2.append(bhead + "+%x]" % disp)
            self.t0.append(" ".join(p0))
            self.t1.append(" ".join(p1))
            self.t2.append(" ".join(p2))
            self.regs.append(tuple(rr))
        self.h0 = hash(tuple(self.t0))
        self.h1 = hash(tuple(self.t1))
        self.h2 = hash(tuple(self.t2))


def load(dll, work, shift=None, is_src=True):
    an = load_analysis(dll, os.path.join(work, "analysis.pickle"))
    return an, {e: Fn(an, f, shift, is_src) for e, f in an.funcs.items()}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src_dll")
    ap.add_argument("src_work")
    ap.add_argument("dst_dll")
    ap.add_argument("dst_work")
    ap.add_argument("--names")
    ap.add_argument("--out")
    ap.add_argument("--pins", help="a file of settled pairs, '<src> <dst>' or "
                                   "'<src> -' for a function with no partner")
    ap.add_argument("--shift", default="",
                    help="lo:hi:delta[,...] or a file of them: where the object's "
                         "fields went, for an engine whose layout moved some past "
                         "the size LAYOUT masks")
    ap.add_argument("--min", type=float, default=0.5,
                    help="lowest similarity that still counts as a DIFF pair")
    args = ap.parse_args()

    shift = Shift(args.shift)
    san, S = load(args.src_dll, args.src_work, shift, True)
    dan, D = load(args.dst_dll, args.dst_work, shift, False)
    names = {}
    if args.names:
        for d in args.names.split(","):
            names.update({v: k for k, v in scan_annotations(d).items()})

    pair, back = {}, {}   # src entry -> dst entry, and the reverse

    def level(a, b):
        if S[a].h0 == D[b].h0 and S[a].t0 == D[b].t0:
            return "SAME"
        if S[a].h1 == D[b].h1 and S[a].t1 == D[b].t1:
            return "LAYOUT"
        if S[a].h2 == D[b].h2 and S[a].t2 == D[b].t2 and renamed(a, b):
            return "REGS"
        return "DIFF"

    def renamed(a, b):
        """True if one renaming of registers turns the first into the second."""
        fwd, rev = {}, {}
        for ra, rb in zip(S[a].regs, D[b].regs):
            for x, y in zip(ra, rb):
                fx, fy = REGS.get(x, (x,))[0], REGS.get(y, (y,))[0]
                if fwd.setdefault(fx, fy) != fy or rev.setdefault(fy, fx) != fx:
                    return False
        return True

    rcache = {}

    def ratio(a, b):
        if (a, b) not in rcache:
            rcache[(a, b)] = difflib.SequenceMatcher(
                None, S[a].t2, D[b].t2, autojunk=False).ratio()
        return rcache[(a, b)]

    nopair = set()        # source functions settled as having no partner

    def add(a, b):
        if a in pair or b in back or a in nopair:
            return False
        pair[a] = b
        back[b] = a
        return True

    # 1. seeds: a fingerprint held by exactly one function on each side
    for key in ("h0", "h1", "h2"):
        sh, dh = defaultdict(list), defaultdict(list)
        for e, f in S.items():
            if len(f.t0) >= 8:
                sh[getattr(f, key)].append(e)
        for e, f in D.items():
            if len(f.t0) >= 8:
                dh[getattr(f, key)].append(e)
        for h, es in sh.items():
            if len(es) == 1 and len(dh.get(h, ())) == 1:
                add(es[0], dh[h][0])

    # 1b. pins: pairs someone has read and settled, which no measure of
    #     likeness may overrule.  A pin displaces whatever either function was
    #     paired with, and a pin with no partner says there is none.
    pinned = set()
    if args.pins:
        for line in open(args.pins, encoding="utf-8"):
            p = line.split("#")[0].split()
            if not p:
                continue
            a = int(p[0], 16)
            b = None if p[1] in ("-", "none") else int(p[1], 16)
            if a in pair:
                del back[pair.pop(a)]
            if b is not None and b in back:
                del pair[back.pop(b)]
            if b is not None:
                pair[a] = b
                back[b] = a
            pinned.add(a)
        # a function pinned to nothing must not be picked up again below
        nopair.update(a for a in pinned if a not in pair)

    # 2. grow: a matched pair's calls out are made in step, so their targets pair
    #    off too.  Votes, because one wrong seed must not poison the map.
    def aligned(a, b):
        """Instruction index pairs the two functions have in common."""
        if level(a, b) != "DIFF":
            return None          # every index lines up
        m = {}
        sm = difflib.SequenceMatcher(None, S[a].t2, D[b].t2, autojunk=False)
        for i, j, n in sm.get_matching_blocks():
            for k in range(n):
                m[i + k] = j + k
        return m

    def in_step(a, b, what):
        """(src value, dst value) for the operands the pair has in step."""
        m = aligned(a, b)
        if m is None:
            for (i, x), (j, y) in zip(getattr(S[a], what), getattr(D[b], what)):
                if i == j:
                    yield x, y
            return
        dv = defaultdict(list)
        for j, y in getattr(D[b], what):
            dv[j].append(y)
        sv = defaultdict(list)
        for i, x in getattr(S[a], what):
            sv[i].append(x)
        for i, xs in sv.items():
            ys = dv.get(m.get(i, -1), ())
            if len(xs) == len(ys):
                for x, y in zip(xs, ys):
                    yield x, y

    def grow():
        votes = defaultdict(Counter)
        for a, b in pair.items():
            for what in ("ext", "addrs"):
                for x, y in in_step(a, b, what):
                    if x in S and y in D:
                        votes[x][y] += 1
        n = 0
        for x, c in votes.items():
            y, _ = c.most_common(1)[0]
            if x not in pair and y not in back:
                if level(x, y) != "DIFF" or ratio(x, y) >= args.min:
                    n += add(x, y)
        return n

    # 3. fill: between two neighbouring pairs the functions are in the same
    #    order, so what is left unpaired in a gap is matched within the gap.
    def fill():
        n = 0
        anchors = sorted(pair.items())
        bounds = [(0, 0)] + anchors + [(1 << 32, 1 << 32)]
        se, de = sorted(S), sorted(D)
        for (a0, b0), (a1, b1) in zip(bounds, bounds[1:]):
            if b1 < b0:
                continue
            sg = [e for e in se if a0 < e < a1 and e not in pair]
            dg = [e for e in de if b0 < e < b1 and e not in back]
            if not sg or not dg:
                continue
            cands = []
            for x in sg:
                for y in dg:
                    lv = level(x, y)
                    r = 1.0 if lv != "DIFF" else ratio(x, y)
                    if r >= args.min:
                        cands.append((r, lv != "DIFF", x, y))
            for r, _, x, y in sorted(cands, reverse=True):
                n += add(x, y)
        return n

    # 4. anywhere: the modules are not in the same order in every engine, so
    #    what is still unpaired is matched against everything unpaired, and
    #    kept only where each is the other's best.
    def anywhere():
        su = [e for e in S if e not in pair and len(S[e].t1) >= 6]
        du = [e for e in D if e not in back and len(D[e].t1) >= 6]
        best_s, best_d = {}, {}
        for x in su:
            for y in du:
                lx, ly = len(S[x].t1), len(D[y].t1)
                if not 0.5 <= lx / float(ly) <= 2.0:
                    continue
                r = 1.0 if level(x, y) != "DIFF" else ratio(x, y)
                if r >= max(args.min, 0.6):
                    if r > best_s.get(x, (0, 0))[0]:
                        best_s[x] = (r, y)
                    if r > best_d.get(y, (0, 0))[0]:
                        best_d[y] = (r, x)
        n = 0
        for x, (r, y) in best_s.items():
            if best_d.get(y, (0, 0))[1] == x:
                n += add(x, y)
        return n

    while grow() + fill():
        pass
    while anywhere():
        while grow() + fill():
            pass

    # 5. roles: where two functions that are the same code call out in step,
    #    what they call does the same job in each engine whether or not it is
    #    the same code.  That is how a stage each language wrote for itself
    #    still gets its address, with a ratio that says it needs reading.
    def roles():
        votes = defaultdict(Counter)
        for a, b in pair.items():
            if level(a, b) == "DIFF":
                continue
            for x, y in in_step(a, b, "ext"):
                if x in S and y in D:
                    votes[x][y] += 1
        n = 0
        for x, c in votes.items():
            if len(c) == 1:
                n += add(x, next(iter(c)))
        return n

    while roles():
        while grow() + fill():
            pass

    # The data map: addresses named in step.  Where the pair is the same code
    # every instruction lines up and the answer is sure.  Where it is not, the
    # two are lined up by what they have in common, and a run of look-alike
    # stretches -- the cases of a switch, each storing a different table --
    # can line up one out; those answers are kept, and marked "aligned".
    dvotes = defaultdict(Counter)
    dsure = defaultdict(Counter)
    fsure = Counter()                # a pairing vouched for by a call in step
    lay = defaultdict(Counter)       # (kind, src value) -> dst values, LAYOUT pairs
    for a, b in pair.items():
        lv = level(a, b)
        for x, y in in_step(a, b, "addrs"):
            dvotes[x][y] += 1
            if lv != "DIFF":
                dsure[x][y] += 1
        if lv != "DIFF":
            for what in ("ext", "addrs"):
                for x, y in in_step(a, b, what):
                    if pair.get(x) == y:
                        fsure[x] += 1
        if lv == "LAYOUT":
            for (i, k, base, x), (j, k2, base2, y) in zip(S[a].vals, D[b].vals):
                if x != y and base not in ("esp", "ebp"):
                    lay[(k, x)][y] += 1

    rows = []
    for a in sorted(S):
        b = pair.get(a)
        if b is None:
            rows.append((a, None, "NONE", 0.0))
        else:
            lv = level(a, b)
            rows.append((a, b, lv, 1.0 if lv != "DIFF" else ratio(a, b)))

    def summarise(title, sel):
        c, by = Counter(), Counter()
        for a, b, lv, r in rows:
            if sel(a):
                c[lv] += 1
                by[lv] += S[a].size
        tot, totb = sum(c.values()), sum(by.values())
        print(title)
        for lv in ("SAME", "LAYOUT", "REGS", "DIFF", "NONE"):
            print("  %-7s %4d functions  %7d bytes  (%4.1f%% of bytes)" %
                  (lv, c[lv], by[lv], 100.0 * by[lv] / max(totb, 1)))
        print("  %-7s %4d functions  %7d bytes" % ("total", tot, totb))

    summarise("all source functions", lambda a: True)
    if names:
        summarise("source functions already decompiled", lambda a: a in names)
    print("destination functions with no partner: %d of %d" %
          (sum(1 for e in D if e not in back), len(D)))
    conflicts = sum(1 for c in dvotes.values() if len(c) > 1)
    print("addresses mapped: %d (%d with more than one answer)" % (len(dvotes), conflicts))

    if args.out:
        with open(args.out + ".funcs.txt", "w", newline="\n") as fp:
            for a, b, lv, r in rows:
                # sure: the same code, or reached by a call or an address that
                # two identical functions use in step.  Otherwise a likeness.
                how = "-" if b is None else \
                    "sure" if lv != "DIFF" or fsure[a] or a in pinned else "likely"
                fp.write("%08x %s %-6s %.2f %5d %-6s %s\n" % (
                    a, "%08x" % b if b else "--------", lv, r, S[a].size, how,
                    names.get(a, "")))
            for e in sorted(D):
                if e not in back:
                    fp.write("-------- %08x %-6s %.2f %5d\n" % (e, "NEW", 0.0, D[e].size))
        with open(args.out + ".data.txt", "w", newline="\n") as fp:
            for x in sorted(dvotes):
                c = dvotes[x].most_common()
                fp.write("%08x %08x %3d %-7s %s%s\n" % (
                    x, c[0][0], c[0][1],
                    "sure" if dsure[x][c[0][0]] else "aligned", names.get(x, ""),
                    "  CONFLICT " + ",".join("%08x:%d" % p for p in c[1:]) if len(c) > 1 else ""))
        with open(args.out + ".layout.txt", "w", newline="\n") as fp:
            for (k, x) in sorted(lay):
                c = lay[(k, x)].most_common()
                fp.write("%s %08x -> %s\n" % (k, x, ", ".join("%08x:%d" % p for p in c)))
        print("wrote %s.funcs.txt, .data.txt and .layout.txt" % args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
