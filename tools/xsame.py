"""Read two paired functions side by side, and say what is really different.

tools/xport.py scores a pair with the register choice taken out, which is what
finds the pairs: Spanish and Italian were compiled the same night from trees a
few revisions apart, and the allocator rarely chose the same way twice.  A
score is not a reading, though, and taking the registers out also takes out
the one thing that tells `a - b` from `b - a`.  This puts it back.

The two instruction streams are aligned, and over every aligned stretch four
things are followed through:

  registers   which register of one engine holds what which register of the
              other does.  A register that is written starts a new pairing;
              one that is read has to be read through the pairing it was
              given.  So a renaming passes and a swapped operand does not.
  the frame   every [esp+n] as an offset from the stack pointer on entry, so
              the same argument is the same argument however many registers
              were pushed first, and locals have to pair off one to one.
  constants   anything of 0x100 or more that differs, less what the layout
              rule explains (--shift: fields in a range sit a fixed distance
              higher).  Smaller constants are never hidden from the alignment.
  where it    calls, addresses and branches have to go to each other's
  goes        partner.

What does not align is printed as it is, with a line of context: those are the
places to read, and everything else has been checked.

--confirm reads every differing pair in the map this way and writes back what
it found: an address or a pairing that xport could only call a likeness
becomes "checked" when a pair that lines up with no register or frame slot
out of place uses it in step.  tools/port_sibling.py binds only what is sure
or checked.

Usage:
    python tools/xsame.py <src.dll> <src-work> <dst.dll> <dst-work> <map-prefix>
                          [--names srcdir] [--shift lo:hi:delta] name|addr ...
    python tools/xsame.py <src.dll> <src-work> <dst.dll> <dst-work> <map-prefix>
                          --confirm
"""
import argparse
import difflib
import os
import sys
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xport  # noqa: E402
from xport import REGS, s32  # noqa: E402
from port_sibling import load_maps  # noqa: E402
from gen_hookmap import scan_annotations  # noqa: E402
from capstone import CS_AC_READ, CS_AC_WRITE  # noqa: E402
from capstone import x86_const as X  # noqa: E402

CALLEE_SAVED = ("b", "si", "di", "bp")


def fam(ci, rid):
    return REGS.get(ci.reg_name(rid), (None, None)) if rid else (None, None)


def effects(ci):
    """Explicit register uses in operand order, and the implicit ones.

    Each explicit use is (family, role, width); role is "r", "w" or "rw", and
    a use that is not a general register keeps its place as (None, ...)."""
    ops = ci.operands
    zero = (ci.mnemonic in ("xor", "sub") and len(ops) == 2 and
            ops[0].type == X.X86_OP_REG and ops[1].type == X.X86_OP_REG and
            ops[0].reg == ops[1].reg)
    expl, seen = [], set()
    for k, o in enumerate(ops):
        if o.type == X.X86_OP_REG:
            f, w = fam(ci, o.reg)
            if zero:
                role = "w" if k == 0 else ""
            else:
                role = (("r" if o.access & CS_AC_READ else "") +
                        ("w" if o.access & CS_AC_WRITE else ""))
            expl.append((f, role, w))
            seen.add(f)
        elif o.type == X.X86_OP_MEM:
            # base + index with no scale is the same address either way round,
            # and the two compilers did not always write it the same way
            either = bool(o.mem.base and o.mem.index and o.mem.scale == 1)
            for rid in (o.mem.base, o.mem.index):
                f, _ = fam(ci, rid)
                expl.append((f, "r?" if either else "r", "32"))
                seen.add(f)
    rr, ww = ci.regs_access()
    ir = {fam(ci, r)[0] for r in rr} - {None} - seen
    iw = {fam(ci, r)[0] for r in ww} - {None} - seen
    return expl, ir, iw


class Side:
    def __init__(self, an, fn):
        self.an = an
        self.fn = fn
        self.f = an.funcs[fn.entry]
        self.addrs = self.f.insn_addrs
        self.idx = {a: i for i, a in enumerate(self.addrs)}
        self.ci = [next(an.md.disasm(an.insns[a].bytes, a)) for a in self.addrs]
        self.fx = [effects(c) for c in self.ci]
        self.rw = [self.reads_writes(i) for i in range(len(self.ci))]
        n = len(self.addrs)
        self.succ_jump = defaultdict(list)   # source index -> target indexes
        self.preds = defaultdict(list)       # target index -> source indexes
        self.falls = [True] * n
        for i, c in enumerate(self.ci):
            m = c.mnemonic
            if m in ("ret", "retf") or m == "jmp":
                self.falls[i] = False
            tg = []
            if (m.startswith("j") or m.startswith("loop")) and \
                    c.operands and c.operands[0].type == X.X86_OP_IMM:
                t = c.operands[0].imm & 0xffffffff
                if t in self.idx:
                    tg.append(self.idx[t])
            if c.address in self.f.jumptables:
                tg.extend(self.idx[t] for t in self.f.jumptables[c.address][1]
                          if t in self.idx)
            for t in tg:
                self.succ_jump[i].append(t)
                self.preds[t].append(i)
        self.depth = self.depths()

    def reads_writes(self, i):
        """(registers read, registers written, reads memory, writes memory,
        reads flags, is a call or a branch)."""
        c = self.ci[i]
        expl, ir, iw = self.fx[i]
        r = {f for f, role, w in expl if f and "r" in role} | set(ir)
        w = {f for f, role, w in expl if f and "w" in role} | set(iw)
        rm = wm = False
        for o in c.operands:
            if o.type == X.X86_OP_MEM and c.mnemonic != "lea":
                rm |= bool(o.access & CS_AC_READ)
                wm |= bool(o.access & CS_AC_WRITE)
        if c.mnemonic in ("push", "pop") or c.mnemonic.startswith("rep"):
            rm = wm = True
        rr, ww = c.regs_access()
        flow = c.mnemonic == "call" or c.mnemonic.startswith(("j", "ret", "loop"))
        return r, w, rm, wm, X.X86_REG_EFLAGS in rr, flow

    def commutes(self, p, q):
        """True if instructions p and q could run in either order."""
        rp, wp, rmp, wmp, _, fp = self.rw[p]
        rq, wq, rmq, wmq, _, fq = self.rw[q]
        if fp or fq:
            return False
        if wp & (rq | wq) or wq & rp:
            return False
        return not ((wmp and (rmq or wmq)) or (wmq and rmp))

    def may_cross(self, a, b):
        """True if instructions a < b could have been emitted the other way
        round: one of them commutes with everything between and the other,
        and nothing afterwards is waiting on the flags either left."""
        down = all(self.commutes(a, k) for k in range(a + 1, b + 1))
        up = all(self.commutes(k, b) for k in range(a, b))
        if not (down or up):
            return False
        return b + 1 >= len(self.ci) or not self.rw[b + 1][4]

    def table_end(self, va):
        """Where a table standing in the code at va stops: at the next
        instruction or jump table, less the padding in front of it."""
        img = self.an.img
        if not hasattr(self.an, "_starts"):
            self.an._starts = sorted(set(self.an.insns) |
                                     {s for s, e in self.an.jumptable_ranges})
        starts = self.an._starts
        lo, hi = 0, len(starts)
        while lo < hi:
            mid = (lo + hi) // 2
            if starts[mid] <= va:
                lo = mid + 1
            else:
                hi = mid
        end = starts[lo] if lo < len(starts) else va
        while end > va and img.u8(end - 1) == 0xcc:
            end -= 1
        return end

    def callee_pop(self, target):
        f = self.an.funcs.get(target)
        if f is None:
            return 0
        for a in f.insn_addrs:
            ins = self.an.insns[a]
            if ins.mnem == "ret":
                return ins.operands[0][1] if ins.operands else 0
        return 0

    def depths(self):
        """Bytes pushed since entry, before each instruction; None if lost."""
        n = len(self.addrs)
        dep, out = [None] * n, [None] * n
        for _ in range(3):
            for i in range(n):
                if i == 0:
                    d = 0
                else:
                    d = out[i - 1] if self.falls[i - 1] else None
                    if d is None:
                        for p in self.preds.get(i, ()):
                            if out[p] is not None:
                                d = out[p]
                                break
                dep[i] = d
                if d is None:
                    out[i] = None
                    continue
                c = self.ci[i]
                m, ops = c.mnemonic, c.operands
                if m == "push":
                    d += 4
                elif m == "pop":
                    d -= 4
                elif m in ("pushfd", "pushal"):
                    d += 4 if m == "pushfd" else 32
                elif m in ("popfd", "popal"):
                    d -= 4 if m == "popfd" else 32
                elif m in ("sub", "add") and ops[0].type == X.X86_OP_REG and \
                        c.reg_name(ops[0].reg) == "esp":
                    if ops[1].type != X.X86_OP_IMM:
                        d = None
                    else:
                        d += ops[1].imm if m == "sub" else -ops[1].imm
                elif m == "call":
                    if ops and ops[0].type == X.X86_OP_IMM:
                        d -= self.callee_pop(ops[0].imm & 0xffffffff)
                elif any(o.type == X.X86_OP_REG and c.reg_name(o.reg) == "esp" and
                         o.access & CS_AC_WRITE for o in ops):
                    d = None
                out[i] = d
        return dep

    def text(self, i):
        c = self.ci[i]
        return "%08x  %-6s %s" % (c.address, c.mnemonic, c.op_str)


def merge(states):
    first = states[0]
    return {k: v for k, v in first.items() if all(s.get(k) == v for s in states[1:])}


def fine_keys(side, funcs, data, shift, is_src):
    """Per instruction, what the alignment cannot see: frame offsets, the
    larger constants, the addresses -- the source side's put through the maps,
    so that equal keys mean the two instructions touch the same things."""
    lo, hi, delta = shift
    keys = [[] for _ in side.addrs]
    for i, c in enumerate(side.ci):
        for o in c.operands:
            if o.type == X.X86_OP_MEM and c.reg_name(o.mem.base) == "esp" and                     side.depth[i] is not None:
                keys[i].append(("f", o.mem.disp - side.depth[i]))
    for i, k, base, v in side.fn.vals:
        if base in ("esp", "ebp"):
            continue
        if is_src and k == "disp" and lo <= v < hi:
            v += delta
        keys[i].append((k, v))
    for i, v in side.fn.addrs:
        if is_src:
            v = funcs[v][0] if v in funcs else data.get(v, v)
        keys[i].append(("a", v))
    return [tuple(k) for k in keys]


def uncross(S, D, pairs, funcs, data, shift):
    """Re-pair instructions that look alike and were emitted in the other
    order: two loads of two arguments, say.  Only where the straight pairing
    disagrees on what is touched and the crossed one agrees on everything."""
    ks = fine_keys(S, funcs, data, shift, True)
    kd = fine_keys(D, funcs, data, shift, False)
    pairs = list(pairs)
    odd = [n for n, (i, j) in enumerate(pairs) if ks[i] != kd[j]]
    used = set()
    for a in odd:
        if a in used:
            continue
        i, j = pairs[a]
        for b in odd:
            if b <= a or b in used or b - a > 6:
                continue
            i2, j2 = pairs[b]
            if S.fn.t2[i] == S.fn.t2[i2] and ks[i] == kd[j2] and ks[i2] == kd[j]:
                pairs[a], pairs[b] = (i, j2), (i2, j)
                used.update((a, b))
                break
    return pairs


def check(S, D, pairs, funcs, data, shift):
    """Issues over the aligned instructions, as (src index, dst index, text).

    Two instructions that look alike and do not depend on each other may have
    been emitted in either order -- `add esi, 4` and `add ecx, 4` stepping two
    pointers -- and paired straight they read as a swap of the two pointers.
    Where a register disagrees, a neighbour that looks the same is tried in
    its place, and kept if the two may legitimately cross and fewer things
    disagree afterwards."""
    pairs = uncross(S, D, pairs, funcs, data, shift)
    issues = check_pairs(S, D, pairs, funcs, data, shift)
    for _ in range(64):
        better = None
        pos = {i: n for n, (i, j) in enumerate(pairs)}
        for i, j, t in issues:
            if not t.startswith("reads") or i not in pos:
                continue
            a = pos[i]
            for b in range(max(0, a - 3), min(len(pairs), a + 4)):
                if b == a or S.fn.t2[pairs[a][0]] != S.fn.t2[pairs[b][0]]:
                    continue
                lo, hi = min(a, b), max(a, b)
                (i1, j1), (i2, j2) = pairs[lo], pairs[hi]
                if not S.may_cross(i1, i2) or not D.may_cross(min(j1, j2), max(j1, j2)):
                    continue
                trial = list(pairs)
                trial[lo], trial[hi] = (i1, j2), (i2, j1)
                got = check_pairs(S, D, trial, funcs, data, shift)
                if len(got) < len(issues):
                    better = (trial, got)
                    break
            if better:
                break
        if not better:
            break
        pairs, issues = better
    return issues, pairs


#: A finding that says the two functions may not be lined up correctly at all,
#: rather than lined up and different.
MISALIGNED = ("reads", "writes part", "the operands", "a register", "frame")


def confirm(prefix, san, SF, dan, DF, funcs, data, shift):
    """Promote map entries from a likeness to "checked".

    tools/xport.py is sure of a pairing only where two functions are the same
    code.  Where they merely resemble each other it lines them up by what they
    share, and that can be one case of a switch out.  Here every such pair is
    read through: if no register and no frame slot disagrees anywhere, the
    alignment is right, and the addresses and calls the two make in step are
    each other's partners."""
    ok_data, ok_func, clean, total = set(), set(), 0, 0
    role = defaultdict(Counter)      # an unpaired function, by who is called in its place
    taken = {v[0] for v in funcs.values()}
    for a, (b, lv, r) in sorted(funcs.items()):
        if lv != "DIFF" or a not in SF or b not in DF:
            continue
        total += 1
        S, D = Side(san, SF[a]), Side(dan, DF[b])
        sm = difflib.SequenceMatcher(None, S.fn.t2, D.fn.t2, autojunk=False)
        pairs = [(i + k, j + k) for i, j, n in sm.get_matching_blocks() for k in range(n)]
        issues, pairs = check(S, D, pairs, funcs, data, shift)
        if any(t.startswith(MISALIGNED) for _, _, t in issues):
            continue
        clean += 1
        # The pair itself: nearly the same code, and not one constant, address
        # or call out of place in what lines up.  A twin -- the same code over
        # another ring or another table -- would differ in exactly those.
        if r >= 0.9 and not issues:
            ok_func.add(a)
        sa, da = defaultdict(list), defaultdict(list)
        for i, v in S.fn.addrs:
            sa[i].append(v)
        for j, v in D.fn.addrs:
            da[j].append(v)
        se, de = dict(S.fn.ext), dict(D.fn.ext)
        for i, j in pairs:
            for x, y in zip(sa.get(i, ()), da.get(j, ())):
                if data.get(x) == y:
                    ok_data.add(x)
                if x in funcs and funcs[x][0] == y:
                    ok_func.add(x)
            if i in se and j in de:
                x, y = se[i], de[j]
                if x in funcs:
                    if funcs[x][0] == y:
                        ok_func.add(x)
                elif x in SF and y in DF and y not in taken:
                    role[x][y] += 1
    # A function with no partner, called in step with one function and only
    # one that has none either: the two do the same job, however differently.
    # This is how a routine a language wrote for itself gets its name.
    new = {x: next(iter(c)) for x, c in role.items() if len(c) == 1}
    once = Counter(new.values())
    new = {x: y for x, y in new.items() if once[y] == 1}
    nf = nd = 0
    out = []
    for line in open(prefix + ".funcs.txt").read().splitlines():
        p = line.split(None, 6)
        if p[0] == "--------":
            if int(p[1], 16) in new.values():
                continue
        elif p[1] == "--------":
            x = int(p[0], 16)
            if x in new:
                r = difflib.SequenceMatcher(None, SF[x].t2, DF[new[x]].t2,
                                            autojunk=False).ratio()
                p[1:6] = ["%08x" % new[x], "DIFF", "%.2f" % r, p[4], "checked"]
                line = "%s %s %-6s %s %5s %-7s %s" % tuple(p + [""] * (7 - len(p)))
        elif len(p) > 5 and p[5] == "likely" and int(p[0], 16) in ok_func:
            p[5] = "checked"
            nf += 1
            line = "%s %s %-6s %s %5s %-7s %s" % tuple(p + [""] * (7 - len(p)))
        out.append(line.rstrip())
    with open(prefix + ".funcs.txt", "w", newline="\n") as fp:
        fp.write("\n".join(out) + "\n")
    # And a table that is the same table: sixty-four bytes alike at the two
    # addresses, and not a run of one value.  The synthesiser's tables are
    # byte for byte the same in every engine, wherever each engine put them.
    for line in open(prefix + ".data.txt").read().splitlines():
        p = line.split(None, 4)
        if p[3] == "aligned":
            x, y = int(p[0], 16), int(p[1], 16)
            try:
                bx, by = san.img.bytes(x, 64), dan.img.bytes(y, 64)
            except Exception:
                continue
            if len(bx) == 64 and bx == by and len(set(bx)) > 4:
                ok_data.add(x)
    out = []
    for line in open(prefix + ".data.txt").read().splitlines():
        p = line.split(None, 4)
        if p[3] == "aligned" and int(p[0], 16) in ok_data:
            p[3] = "checked"
            nd += 1
            line = "%s %s %3s %-7s %s" % tuple(p + [""] * (5 - len(p)))
        out.append(line.rstrip())
    with open(prefix + ".data.txt", "w", newline="\n") as fp:
        fp.write("\n".join(out) + "\n")
    print("%d of %d differing pairs line up with nothing out of place; %d addresses "
          "and %d pairings checked through them, and %d functions paired by the "
          "call that reaches them" % (clean, total, nd, nf, len(new)))


def check_pairs(S, D, pairs, funcs, data, shift):
    j_of = dict(pairs)
    i_of = {j: i for i, j in pairs}
    n = len(S.addrs)
    # the unaligned destination instructions standing before each aligned one
    gap, last, paired = {}, -1, {j for _, j in pairs}
    for i, j in pairs:
        gap[i] = [g for g in range(last + 1, j) if g not in paired]
        last = max(last, j)

    def clobber_call(cur, src_side, dst_side):
        for k in list(cur):
            if (src_side and k in ("a", "c", "d")) or (dst_side and cur[k] in ("a", "c", "d")):
                del cur[k]

    issues, out_state = None, {}
    for _ in range(5):
        new, new_out, cur = [], {}, {}
        for i in range(n):
            ins = []
            if i > 0 and S.falls[i - 1]:
                ins.append(cur)
            for p in S.preds.get(i, ()):
                st = new_out.get(p) if p < i else out_state.get(p)
                if st is not None:
                    ins.append(st)
            cur = dict(merge(ins)) if ins else {}

            if i not in j_of:                     # only in the source
                expl, ir, iw = S.fx[i]
                for f, role, w in expl:
                    if f and "w" in role:
                        cur.pop(f, None)
                for f in iw:
                    cur.pop(f, None)
                if S.ci[i].mnemonic == "call":
                    clobber_call(cur, True, False)
                new_out[i] = dict(cur)
                continue

            j = j_of[i]
            for g in gap.get(i, ()):              # only in the destination
                expl, ir, iw = D.fx[g]
                dead = {f for f, role, w in expl if f and "w" in role} | set(iw)
                if D.ci[g].mnemonic == "call":
                    dead |= {"a", "c", "d"}
                for k in [k for k, v in cur.items() if v in dead]:
                    del cur[k]

            x, y = S.ci[i], D.ci[j]
            ex, irx, iwx = S.fx[i]
            ey, iry, iwy = D.fx[j]

            def say(t):
                new.append((i, j, t))

            def read(fx, fy, push=False):
                if fx in cur:
                    if cur[fx] != fy:
                        say("reads %s where %s was expected" % (fy, cur[fx]))
                    return
                if push and fx in CALLEE_SAVED and fy in CALLEE_SAVED:
                    return                        # saving a register for the caller
                holder = [k for k, v in cur.items() if v == fy]
                if holder:
                    say("reads %s, which is holding the other side's %s" % (fy, holder[0]))
                    return
                cur[fx] = fy
                if fx != fy:
                    say("reads %s against %s, neither set anywhere above" % (fx, fy))

            def write(fx, fy):
                for k in [k for k, v in cur.items() if v == fy]:
                    del cur[k]
                cur[fx] = fy

            if len(ex) != len(ey) or irx != iry or iwx != iwy:
                say("the operands are not the same shape")
            else:
                # an unscaled base and index: take whichever way round agrees
                # with what is already known
                ey = list(ey)
                for k in range(len(ex) - 1):
                    if ex[k][1] == "r?" and ex[k + 1][1] == "r?":
                        (a0, a1), (b0, b1) = (ex[k][0], ex[k + 1][0]), (ey[k][0], ey[k + 1][0])
                        straight = cur.get(a0, b0) == b0 and cur.get(a1, b1) == b1
                        crossed = cur.get(a0, b1) == b1 and cur.get(a1, b0) == b0
                        if crossed and not straight:
                            ey[k], ey[k + 1] = ey[k + 1], ey[k]
                for (fx, rx, wx), (fy, ry, wy) in zip(ex, ey):
                    if (fx is None) != (fy is None):
                        say("a register against something that is not one")
                    elif fx is None:
                        continue
                    elif "r" in rx:
                        read(fx, fy, x.mnemonic == "push")
                    elif rx == "w" and wx != "32" and fx in cur and cur[fx] != fy:
                        say("writes part of %s where %s was expected" % (fy, cur[fx]))
                for f in irx:
                    read(f, f)
                for (fx, rx, wx), (fy, ry, wy) in zip(ex, ey):
                    if fx is not None and fy is not None and "w" in rx:
                        write(fx, fy)
                for f in iwx:
                    write(f, f)
            if x.mnemonic == "call":
                clobber_call(cur, True, True)
                cur["a"] = "a"

            # the frame
            for ox, oy in zip(x.operands, y.operands):
                if ox.type != X.X86_OP_MEM or oy.type != X.X86_OP_MEM:
                    continue
                bx, by = x.reg_name(ox.mem.base), y.reg_name(oy.mem.base)
                if bx != "esp" or by != "esp":
                    continue
                if S.depth[i] is None or D.depth[j] is None:
                    continue
                new.append((i, j, ("frame", ox.mem.disp - S.depth[i],
                                   oy.mem.disp - D.depth[j])))
            new_out[i] = dict(cur)
        if new == issues:
            break
        issues, out_state = new, new_out

    # frame slots: arguments must be the same argument, locals pair one to one
    out, fwd, rev = [], {}, {}
    for i, j, t in issues:
        if not isinstance(t, tuple):
            out.append((i, j, t))
            continue
        _, a, b = t
        if a >= 0 or b >= 0:
            if a != b:
                out.append((i, j, "frame: entry esp%+d against entry esp%+d" % (a, b)))
        elif fwd.setdefault(a, b) != b or rev.setdefault(b, a) != a:
            out.append((i, j, "frame: local %d against local %d, paired otherwise "
                              "above" % (a, b)))

    # constants, addresses, calls and branches
    lo, hi, delta = shift
    sv, dv = defaultdict(list), defaultdict(list)
    for i, k, base, v in S.fn.vals:
        sv[i].append((k, base, v))
    for j, k, base, v in D.fn.vals:
        dv[j].append((k, base, v))
    sa, da = defaultdict(list), defaultdict(list)
    for i, v in S.fn.addrs:
        sa[i].append(v)
    for j, v in D.fn.addrs:
        da[j].append(v)
    se, de = dict(S.fn.ext), dict(D.fn.ext)
    for i, j in pairs:
        for (k, base, a), (k2, base2, b) in zip(sv.get(i, ()), dv.get(j, ())):
            if a == b or base in ("esp", "ebp"):
                continue
            if lo <= a < hi and b - a == delta:
                continue
            out.append((i, j, "%s 0x%x against 0x%x" % (k, a, b)))
        for a, b in zip(sa.get(i, ()), da.get(j, ())):
            want = funcs[a][0] if a in funcs else data.get(a)
            if want != b:
                out.append((i, j, "address %08x against %08x, which the map does "
                                  "not pair" % (a, b)))
            # A switch through a byte table: the jump tables are compared by
            # where their entries land, but which case a value selects is in
            # the bytes, and a renumbered enumeration shows up nowhere else.
            ea = dict(S.an.indextable_ranges).get(a)
            eb = dict(D.an.indextable_ranges).get(b)
            if not (ea or eb) and S.an.img.is_code(a) and D.an.img.is_code(b) and \
                    a not in S.an.insns and b not in D.an.insns and \
                    any(o.type == X.X86_OP_MEM and o.size == 1 for o in S.ci[i].operands):
                # a byte table the disassembler found no bound for: it runs to
                # the padding before whatever comes next
                ea, eb = S.table_end(a), D.table_end(b)
            if ea or eb:
                ta = S.an.img.bytes(a, ea - a) if ea else b""
                tb = D.an.img.bytes(b, eb - b) if eb else b""
                if ta != tb:
                    out.append((i, j, "the switch's byte table differs: %d entries "
                                      "%s against %d entries %s"
                                % (len(ta), ta.hex(), len(tb), tb.hex())))
        if i in se and j in de:
            a, b = se[i], de[j]
            if a in funcs and funcs[a][0] != b:
                out.append((i, j, "goes to %08x, whose partner is %08x not %08x"
                            % (a, funcs[a][0], b)))
            elif a not in funcs and a in S.an.funcs:
                out.append((i, j, "goes to %08x, which has no partner; the other "
                                  "side goes to %08x" % (a, b)))
        ts, td = S.succ_jump.get(i), D.succ_jump.get(j)
        if ts and td and [j_of.get(t) for t in ts] != td:
            out.append((i, j, "the branch does not land on the partner instruction"))
    out.sort()
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src_dll")
    ap.add_argument("src_work")
    ap.add_argument("dst_dll")
    ap.add_argument("dst_work")
    ap.add_argument("prefix")
    ap.add_argument("--names")
    ap.add_argument("--shift", default="0x448:0x8788:0xc",
                    help="lo:hi:delta -- a displacement in [lo, hi) may be delta "
                         "higher in the destination.  The default is Spanish to "
                         "Italian.")
    ap.add_argument("--context", type=int, default=1)
    ap.add_argument("--quiet", action="store_true", help="one line per function")
    ap.add_argument("--confirm", action="store_true",
                    help="read every differing pair in the map through, and mark "
                         "what the clean ones vouch for as checked")
    ap.add_argument("what", nargs="*")
    args = ap.parse_args()

    san, SF = xport.load(args.src_dll, args.src_work)
    dan, DF = xport.load(args.dst_dll, args.dst_work)
    funcs, data = load_maps(args.prefix)
    shift = tuple(int(v, 0) for v in args.shift.split(":"))
    names = {}
    if args.names:
        for d in args.names.split(","):
            names.update(scan_annotations(d))
    back = {v: k for k, v in names.items()}

    if args.confirm:
        confirm(args.prefix, san, SF, dan, DF, funcs, data, shift)
        return 0

    bad = 0
    for w in args.what:
        a = names[w] if w in names else int(w, 16)
        if a not in funcs:
            print("== %s has no partner" % w)
            continue
        b = funcs[a][0]
        S, D = Side(san, SF[a]), Side(dan, DF[b])
        sm = difflib.SequenceMatcher(None, S.fn.t2, D.fn.t2, autojunk=False)
        pairs = [(i + k, j + k) for i, j, n in sm.get_matching_blocks() for k in range(n)]
        hunks = [o for o in sm.get_opcodes() if o[0] != "equal"]
        issues, _ = check(S, D, pairs, funcs, data, shift)
        print("== %s  %08x -> %08x  %d and %d instructions, %d aligned; %d places "
              "differ, %d findings in what aligns"
              % (back.get(a, w), a, b, len(S.addrs), len(D.addrs), len(pairs),
                 len(hunks), len(issues)))
        bad += bool(hunks or issues)
        if args.quiet:
            continue
        c = args.context
        for tag, i1, i2, j1, j2 in hunks:
            print("  --- %s" % tag)
            for i in range(max(0, i1 - c), min(len(S.addrs), i2 + c)):
                print("   %s S %s" % ("-" if i1 <= i < i2 else " ", S.text(i)))
            for j in range(max(0, j1 - c), min(len(D.addrs), j2 + c)):
                print("   %s D %s" % ("+" if j1 <= j < j2 else " ", D.text(j)))
        for i, j, t in issues:
            print("  ! %s" % t)
            print("      S %s" % S.text(i))
            print("      D %s" % D.text(j))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
