"""Start one 1995 engine's source tree from another's.

The four 1995 engines were built from one source tree, and tools/xport.py says
exactly which functions came out as the same code.  For those, the C already
written for one engine is the C for the other with its addresses swapped, and
this does the swapping:

  * a function definition is kept when its pair is at one of --levels, and its
    /* @0x... */ annotation becomes the other engine's address;
  * any other definition is taken out, comment and all -- it is still that
    engine's own code, and the hook build goes on calling the original for it;
  * an annotated declaration (a prototype, an extern table) is given the other
    engine's address when the map has one, and otherwise loses its annotation
    in favour of a note, so that a reference to it fails at link time instead
    of quietly binding to an address in the wrong DLL;
  * addresses mentioned in comments are carried across the same way.

What comes out is a starting point to read, not a finished tree: the comments
still describe the engine they were written about.

A tree that has been started is never regenerated -- that would write over
everything done to it by hand since.  --add brings single definitions across
instead, whatever their level, and puts each where it stood among its
neighbours: that is how a function goes in once tools/xsame.py has shown what
has to change in it, to be edited where it lands.

Usage:
    python tools/port_sibling.py <map-prefix> <src-dir> <dst-dir>
                                 --from es --to it [--levels SAME,LAYOUT,REGS]
    python tools/port_sibling.py <map-prefix> <src-dir> <dst-dir>
                                 --from es --to it --add Name[,Name...]
    python tools/port_sibling.py <map-prefix> <src-dir> <dst-dir>
                                 --from es --to it --rebind
"""
import argparse
import os
import re
import sys

ANNOT = re.compile(r"/\*\s*@(0x[0-9a-fA-F]+)\s*\*/")
ADDR = re.compile(r"\b(sub_|loc_|g_|0x)(1[0-9a-fA-F]{7})\b")
#: What this tool has just written and must not then rewrite: an annotation,
#: or the note left in place of one -- which names the *source* address, and
#: would be useless with that carried across like any other.
WRITTEN = re.compile(r"(/\*\s*@0x[0-9a-fA-F]+\s*\*/|"
                     r"/\* [A-Z]+ 0x[0-9a-fA-F]{8}: not (?:located|confirmed)[^*]*\*/)")
FUNC = re.compile(r"([A-Za-z_]\w*)\s*\(")
IDENT = re.compile(r"[A-Za-z_]\w*")
BOUND = re.compile(r"\[[^\]]*\]")
COMMENT = re.compile(r"/\*.*?\*/", re.S)
FNPTR = re.compile(r"\(\s*\*")
CUT = re.compile(r"[;{=]")


def load_maps(prefix, trusted=None):
    """The two maps tools/xport.py writes: function -> (partner, level, ratio)
    and address -> address.  Given a set as `trusted`, it is filled with every
    source address whose answer is "sure" or "checked" rather than a likeness."""
    funcs, data = {}, {}
    for line in open(prefix + ".funcs.txt"):
        p = line.split()
        if p[0] != "--------" and p[1] != "--------":
            funcs[int(p[0], 16)] = (int(p[1], 16), p[2], float(p[3]))
            if trusted is not None and p[5] in ("sure", "checked"):
                trusted.add(int(p[0], 16))
    for line in open(prefix + ".data.txt"):
        p = line.split()
        if "CONFLICT" not in line:
            data[int(p[0], 16)] = int(p[1], 16)
            if trusted is not None and p[3] in ("sure", "checked"):
                trusted.add(int(p[0], 16))
    return funcs, data


def skip_to_close(text, i):
    """Index just past the brace that closes the one at text[i]."""
    depth = 0
    n = len(text)
    while i < n:
        c = text[i]
        if text.startswith("/*", i):
            i = text.index("*/", i) + 2
            continue
        if text.startswith("//", i):
            i = text.index("\n", i)
            continue
        if c in "\"'":
            j = i + 1
            while text[j] != c:
                j += 2 if text[j] == "\\" else 1
            i = j + 1
            continue
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    raise ValueError("unbalanced braces")


def comment_start(text, i):
    """Where the comment lines directly above text[i] begin."""
    while True:
        j = i
        while j > 0 and text[j - 1] in " \t":
            j -= 1
        if j < 2 or text[j - 1] != "\n":
            return i
        k = j - 1
        if text[max(0, k - 2):k] != "*/":
            return i
        s = text.rfind("/*", 0, k)
        ls = text.rfind("\n", 0, s) + 1
        if text[ls:s].strip():
            return i
        i = ls


PP = re.compile(r"#\s*(\w+)\s*(\w+)?")
STRING = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'')


def pieces(text):
    """A C file as its top-level pieces, in order and covering it exactly.

    Each piece is one declaration, definition or preprocessor line together
    with the comments and blank lines standing before it, as a dict: `start`
    and `end` span the piece, `code` is where its code begins, `kind` is one
    of include, pp, macro, func, static_func, proto, extern, var, static_var,
    type, keep or tail, `name` is what it defines, and `addr` is its
    annotation if it has one."""
    out, i, n = [], 0, len(text)
    while True:
        j = i
        while j < n:
            if text[j] in " \t\r\n":
                j += 1
            elif text.startswith("/*", j):
                j = text.index("*/", j) + 2
            elif text.startswith("//", j):
                j = text.find("\n", j)
                j = n if j < 0 else j
            else:
                break
        if j >= n:
            if i < n:
                out.append({"kind": "tail", "name": None, "start": i, "code": n, "end": n})
            return out
        p = {"start": i, "code": j, "name": None}
        m = None
        for m in ANNOT.finditer(text, i, j):
            pass
        p["addr"] = int(m.group(1), 16) if m else None
        if text[j] == "#":
            k = j
            while True:
                e = text.find("\n", k)
                e = n if e < 0 else e
                if text[e - 1:e] == "\\":
                    k = e + 1
                    continue
                break
            m = PP.match(text, j)
            word = m.group(1)
            p["kind"] = "include" if word == "include" else "macro" if word == "define" else "pp"
            if word == "define":
                p["name"] = m.group(2)
            end = e
        else:
            k, depth, is_func, assigned = j, 0, False, False
            while k < n:
                c = text[k]
                if text.startswith("/*", k):
                    k = text.index("*/", k) + 2
                    continue
                if text.startswith("//", k):
                    k = text.index("\n", k)
                    continue
                if c in "\"'":
                    k = STRING.match(text, k).end()
                    continue
                if c in "({[":
                    if c == "{" and depth == 0 and not assigned and \
                            COMMENT.sub("", text[j:k]).rstrip().endswith(")"):
                        is_func = True
                    depth += 1
                elif c in ")}]":
                    depth -= 1
                    if c == "}" and depth == 0 and is_func:
                        k += 1
                        break
                elif c == ";" and depth == 0:
                    k += 1
                    break
                elif c == "=" and depth == 0:
                    assigned = True
                k += 1
            end = k
            s = COMMENT.sub(" ", text[j:end])
            head = s.split("{", 1)[0] if is_func else s.split("=", 1)[0]
            static = re.match(r"\s*static\b", s) is not None
            fm = FUNC.search(head)
            if is_func:
                p["kind"] = "static_func" if static else "func"
                p["name"] = fm.group(1)
            elif re.match(r"\s*typedef\b", s):
                ids = IDENT.findall(BOUND.sub("", s.rsplit("}", 1)[-1]))
                p["kind"], p["name"] = "type", ids[-1] if ids else None
            elif re.match(r"\s*(struct|union|enum)\b[^;=(]*\{", s):
                p["kind"] = "keep"
            elif fm and not FNPTR.search(head[:fm.end() + 2]):
                p["kind"], p["name"] = "proto", fm.group(1)
            else:
                ids = IDENT.findall(BOUND.sub("", head))
                p["kind"] = "extern" if re.match(r"\s*extern\b", s) else \
                    "static_var" if static else "var"
                p["name"] = ids[-1] if ids else None
        p["end"] = end
        out.append(p)
        i = end


def uses(text, p):
    """The identifiers a piece's code mentions."""
    return set(IDENT.findall(STRING.sub(" ", COMMENT.sub(" ", text[p["code"]:p["end"]]))))


#: Pieces that are there for some other piece's sake, and go when nothing
#: wants them.
ITEMS = ("static_func", "extern", "var", "static_var", "macro", "type", "proto")


def prune_tree(files):
    """{name: text} with every file-level item nothing needs taken out.

    What is needed is whatever a function carrying an address annotation
    mentions, and whatever that mentions in turn: in its own file first, and
    otherwise a function or variable another file defines for everyone."""
    cut = {fn: pieces(text) for fn, text in files.items()}
    shared = {}
    for fn, ps in cut.items():
        for p in ps:
            if p["kind"] in ("func", "var") and p["name"]:
                shared.setdefault(p["name"], []).append((fn, p))
    need = set()
    work = [(fn, p) for fn, ps in cut.items() for p in ps
            if p["kind"] == "func" and p["addr"] is not None]
    while work:
        fn, p = work.pop()
        key = (fn, p["start"])
        if key in need:
            continue
        need.add(key)
        for name in uses(files[fn], p):
            local = [q for q in cut[fn] if q["name"] == name and q is not p]
            for q in local:
                work.append((fn, q))
            if not local:
                work.extend(shared.get(name, ()))
    out, gone = {}, []
    for fn, text in files.items():
        res = []
        for p in cut[fn]:
            if p["kind"] in ITEMS + ("func",) and (fn, p["start"]) not in need:
                gone.append((fn, p["kind"], p["name"]))
                continue
            res.append(text[p["start"]:p["end"]])
        out[fn] = "".join(res).rstrip("\n") + "\n"
    return out, gone


def annotated(text):
    """Every annotation in a file, in order, as a dict: its address and span,
    the name it is on, and for a function definition where the definition
    ends and where the comment above it begins."""
    out, pos = [], 0
    for m in ANNOT.finditer(text):
        if m.start() < pos:
            continue
        rest = text[m.end():m.end() + 800]
        cut = CUT.search(rest)
        head = rest[:cut.start()] if cut else rest
        d = {"addr": int(m.group(1), 16), "a0": m.start(), "a1": m.end(), "def": False}
        if cut and cut.group(0) == "{" and "(" in head:
            d["def"] = True
            d["name"] = FUNC.search(head).group(1)
            d["end"] = skip_to_close(text, m.end() + cut.start())
            d["start"] = comment_start(text, m.start())
            pos = d["end"]
        else:
            # a prototype is named by what stands before its parenthesis, a
            # variable (a pointer to function among them) by its last word
            decl = BOUND.sub("", COMMENT.sub(" ", head))
            fm = FUNC.search(decl)
            if fm and not FNPTR.search(decl[:fm.end() + 2]):
                d["name"] = fm.group(1)
            else:
                ids = IDENT.findall(decl)
                d["name"] = ids[-1] if ids else "?"
        out.append(d)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("prefix")
    ap.add_argument("src")
    ap.add_argument("dst")
    ap.add_argument("--from", dest="src_tag", required=True)
    ap.add_argument("--to", dest="dst_tag", required=True)
    ap.add_argument("--levels", default="SAME,LAYOUT,REGS")
    ap.add_argument("--add", help="bring these definitions into a tree that exists")
    ap.add_argument("--prune", action="store_true",
                    help="take out of the tree every file-level helper, table "
                         "and macro that no annotated function reaches")
    ap.add_argument("--rebind", action="store_true",
                    help="annotate the declarations the map has become sure of "
                         "since their note was written")
    args = ap.parse_args()
    levels = set(args.levels.split(","))
    trusted = set()
    funcs, data = load_maps(args.prefix, trusted)
    st, dt = args.src_tag, args.dst_tag
    os.makedirs(args.dst, exist_ok=True)

    def carry(m):
        a = int(m.group(2), 16)
        if a in funcs:
            return m.group(1) + "%08x" % funcs[a][0]
        if a in data:
            return m.group(1) + "%08x" % data[a]
        return m.group(0)

    def finish(res):
        # addresses in prose and code alike, but never the annotations just written
        parts = WRITTEN.split(res)
        res = "".join(p if i % 2 else ADDR.sub(carry, p) for i, p in enumerate(parts))
        for a, b in ((st + "_engine", dt + "_engine"),
                     ("TV_%s_" % st.upper(), "TV_%s_" % dt.upper()),
                     ("tv_%s_" % st, "tv_%s_" % dt)):
            res = res.replace(a, b)
        # the names a tree gives what is its own: voices and extension tables
        res = re.sub(r"\b%s_(?=v_|extra_)" % st, dt + "_", res)
        res = re.sub(r"\b%s_(?=STOCK_|RATE_)" % st.upper(), dt.upper() + "_", res)
        res = re.sub(r"\b%s(?=VoiceDef\b)" % st.capitalize(), dt.capitalize(), res)
        return res

    def convert(text, keep):
        """The file with only the definitions `keep` accepts, addresses carried."""
        out, pos, kept, dropped, unmapped = [], 0, [], [], []
        for d in annotated(text):
            hit = funcs.get(d["addr"])
            if d["def"]:
                if hit and keep(d["name"], hit):
                    out.append(text[pos:d["a0"]])
                    out.append("/* @0x%08x */" % hit[0])
                    out.append(text[d["a1"]:d["end"]])
                    kept.append(d["name"])
                    pos = d["end"]
                else:
                    out.append(text[pos:d["start"]])
                    pos = d["end"]
                    while pos < len(text) and text[pos] == "\n":
                        pos += 1
                    dropped.append((d["name"], d["addr"], hit))
                continue
            new = hit[0] if hit else data.get(d["addr"])
            out.append(text[pos:d["a0"]])
            if new is None:
                out.append("/* %s 0x%08x: not located in the %s image yet */"
                           % (st.upper(), d["addr"], dt.upper()))
                unmapped.append((d["name"], d["addr"]))
            elif d["addr"] not in trusted:
                # a likeness is not an address: say what it is likely to be,
                # and leave binding it to whoever has read the code that uses it
                out.append("/* %s 0x%08x: not confirmed in the %s image yet "
                           "(0x%08x is likely) */"
                           % (st.upper(), d["addr"], dt.upper(), new))
                unmapped.append((d["name"], d["addr"]))
            else:
                out.append("/* @0x%08x */" % new)
            pos = d["a1"]
        out.append(text[pos:])
        return finish("".join(out)), kept, dropped, unmapped

    def dst_name(fn):
        return os.path.join(args.dst, fn.replace(st + "_engine", dt + "_engine"))

    sources = {fn: open(os.path.join(args.src, fn), encoding="utf-8").read()
               for fn in sorted(os.listdir(args.src)) if fn.endswith((".c", ".h"))}

    if args.rebind:
        # The map grows as the work does: a pairing that was a likeness becomes
        # checked once tools/xsame.py has read a function that uses it.  Notes
        # left for such declarations are turned into annotations here.
        note = re.compile(r"/\* %s 0x([0-9a-fA-F]{8}): not (?:located|confirmed) in the "
                          r"%s image yet(?: \(0x[0-9a-fA-F]{8} is likely\))? \*/"
                          % (st.upper(), dt.upper()))
        n = 0
        for fn in sorted(os.listdir(args.dst)):
            if not fn.endswith((".c", ".h")):
                continue
            path = os.path.join(args.dst, fn)
            text = open(path, encoding="utf-8").read()

            def bind(m):
                a = int(m.group(1), 16)
                new = funcs[a][0] if a in funcs else data.get(a)
                if new is None or a not in trusted:
                    return m.group(0)
                bound.append((a, new))
                return "/* @0x%08x */" % new

            bound = []
            res = note.sub(bind, text)
            if bound:
                with open(path, "w", encoding="utf-8", newline="\n") as fp:
                    fp.write(res)
                for a, new in bound:
                    print("%-14s %08x -> %08x" % (fn, a, new))
                n += len(bound)
        print("%d declarations bound" % n)
        return 0

    if args.prune:
        # A file started from another engine's arrives with everything that
        # file kept at top level: helpers, tables and switches for functions
        # that are not here.  Whatever no annotated function reaches goes.
        names = [fn for fn in sorted(os.listdir(args.dst)) if fn.endswith(".c")]
        files = {fn: open(os.path.join(args.dst, fn), encoding="utf-8").read()
                 for fn in names}
        res, gone = prune_tree(files)
        for fn in names:
            if res[fn] != files[fn]:
                with open(os.path.join(args.dst, fn), "w", encoding="utf-8",
                          newline="\n") as fp:
                    fp.write(res[fn])
        for fn, kind, name in gone:
            print("  %-12s %-11s %s" % (fn, kind, name))
        print("%d pieces nothing needs taken out" % len(gone))
        return 0

    if args.add:
        where = {}
        for fn, text in sources.items():
            if fn.endswith(".c"):
                for d in annotated(text):
                    if d["def"]:
                        where[d["name"]] = (fn, d)
        for nm in args.add.split(","):
            if nm not in where:
                sys.exit("no definition of %s under %s" % (nm, args.src))
            fn, d = where[nm]
            if d["addr"] not in funcs:
                sys.exit("%s has no partner in the map" % nm)
            hit = funcs[d["addr"]]
            if d["addr"] not in trusted:
                print("note: %s is paired with %08x by likeness only -- read it "
                      "before trusting the address" % (nm, hit[0]))
            path = dst_name(fn)
            if not os.path.exists(path):
                # the file's own preamble, this function, and only as much of
                # what stood around it at top level as the function needs
                res = convert(sources[fn], lambda n, h: n == nm)[0]
                res = prune_tree({fn: res})[0][fn]
                with open(path, "w", encoding="utf-8", newline="\n") as fp:
                    fp.write(res)
                print("%-26s -> %s (new file)  %08x, %s %.2f" % ((nm, path) + hit))
                continue
            dest = open(path, encoding="utf-8").read()
            have = {x["name"]: x for x in annotated(dest) if x["def"]}
            if nm in have:
                print("%-26s already in %s" % (nm, path))
                continue
            text = sources[fn]
            chunk = finish(text[d["start"]:d["a0"]] + "/* @0x%08x */" % hit[0]
                           + text[d["a1"]:d["end"]])
            # What the function leans on at the top level of its own file --
            # a helper, a table, a macro -- comes with it unless it is here
            # already; an earlier prune may have taken it out as unwanted.
            src_ps = pieces(text)
            item = {}
            for p in src_ps:
                if p["name"] and (p["kind"] in ITEMS or
                                  (p["kind"] == "func" and p["addr"] is None)):
                    item.setdefault(p["name"], p)
            me = [p for p in src_ps if p["kind"] == "func" and p["name"] == nm][0]
            wanted, work = set(), [me]
            while work:
                for name in uses(text, work.pop()):
                    q = item.get(name)
                    if q is not None and q["start"] not in wanted:
                        wanted.add(q["start"])
                        work.append(q)
            here = {p["name"] for p in pieces(dest)}
            for hn in os.listdir(args.dst):
                if hn.endswith(".h"):
                    here |= set(IDENT.findall(
                        open(os.path.join(args.dst, hn), encoding="utf-8").read()))
            # a name made from an address is carried across with the address,
            # so it is the carried name that has to be looked for
            extra = [p for p in src_ps if p["start"] in wanted and
                     ADDR.sub(carry, p["name"]) not in here]
            if extra:
                lead = "".join(convert(text[p["start"]:p["end"]], lambda n, h: False)[0]
                               for p in extra).strip("\n")
                chunk = lead + "\n\n" + chunk
                print("%-26s    with %s" % ("", ", ".join(p["name"] for p in extra)))
            order = [x["name"] for x in annotated(text) if x["def"]]
            k = order.index(nm)
            after = [n for n in order[k + 1:] if n in have]
            # Before the next definition that is there, not after the last one:
            # the declarations a function needs stand above it in the source,
            # and they have to stay above it here.
            if after:
                at = have[after[0]]["start"]
                dest = dest[:at] + chunk + "\n\n" + dest[at:]
            else:
                dest = dest.rstrip("\n") + "\n\n" + chunk + "\n"
            with open(path, "w", encoding="utf-8", newline="\n") as fp:
                fp.write(dest)
            print("%-26s -> %s  %08x, %s %.2f" % ((nm, path) + hit))
        return 0

    started = [fn for fn in sources if os.path.exists(dst_name(fn))]
    if started:
        sys.exit("%s is already started (it has %s): regenerating it would write "
                 "over the work done there.  Use --add." % (args.dst, started[0]))

    nk = nd = 0
    missing = []
    for fn, text in sources.items():
        res, kept, dropped, unmapped = convert(text, lambda n, h: h[1] in levels)
        nd += len(dropped)
        for nm, a, hit in dropped:
            print("  left   %-12s %-26s %08x %s" % (
                fn, nm, a, "-> %08x %s %.2f" % hit if hit else "no partner"))
        if fn.endswith(".c") and not kept:
            continue
        nk += len(kept)
        missing.extend((fn,) + u for u in unmapped)
        with open(dst_name(fn), "w", encoding="utf-8", newline="\n") as fp:
            fp.write(res)
    print("kept %d definitions, left %d to the original" % (nk, nd))
    print("%d annotated declarations have no address yet:" % len(missing))
    for fn, nm, a in missing:
        print("  ?      %-12s %-26s %08x" % (fn, nm, a))
    return 0


if __name__ == "__main__":
    sys.exit(main())
