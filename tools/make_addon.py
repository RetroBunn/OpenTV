"""Package the NVDA add-on.

Usage: python tools/make_addon.py

An add-on is a zip with manifest.ini at the root, so this copies the tree in
platform/windows/nvda/ and drops the built libraries in beside the driver.  Both of them: NVDA
is a 64-bit process from 2026.1 and a 32-bit one before that, and the driver loads
whichever is of the width it finds itself in.
"""
import os
import re
import shutil
import struct
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "platform", "windows", "nvda")
OUT = os.path.join(ROOT, "build", "bin")     # the finished add-on
OBJ = os.path.join(ROOT, "build", "obj")     # the folder it is zipped from

#: The folder the driver looks in, the library that goes there as tvtts.dll, and the
#: processor its PE header has to say it is for.
LIBRARIES = (("x64", "tvtts64.dll", 0x8664), ("x86", "tvtts.dll", 0x014C))


def machine(path):
    """The processor a DLL is for, out of its header."""
    with open(path, "rb") as f:
        head = f.read(4096)
    pe = struct.unpack_from("<I", head, 0x3C)[0]
    if head[pe:pe + 4] != b"PE\0\0":
        return None
    return struct.unpack_from("<H", head, pe + 4)[0]


def main():
    for _folder, name, want in LIBRARIES:
        dll = os.path.join(OUT, name)
        if not os.path.isfile(dll):
            sys.exit("%s is not built; run sh harness/build.sh first" % dll)
        if machine(dll) != want:
            sys.exit("%s is not for the processor it should be" % dll)

    manifest = open(os.path.join(SRC, "manifest.ini"), encoding="utf-8").read()
    m = re.search(r"^version\s*=\s*(\S+)", manifest, re.M)
    version = m.group(1) if m else "0.0"

    stage = os.path.join(OBJ, "addon")
    shutil.rmtree(stage, ignore_errors=True)
    # Running the test leaves bytecode behind, and it is both useless to
    # NVDA and built by whichever Python happened to be to hand.
    shutil.copytree(SRC, stage, ignore=shutil.ignore_patterns("__pycache__"))
    for folder, name, _want in LIBRARIES:
        to = os.path.join(stage, "synthDrivers", folder)
        os.makedirs(to)
        shutil.copy2(os.path.join(OUT, name), os.path.join(to, "tvtts.dll"))

    # Whose work is in the libraries, and the licences that ask to be with it.
    for name in ("LICENSE", "NOTICE"):
        shutil.copy2(os.path.join(ROOT, name), os.path.join(stage, name + ".txt"))

    path = os.path.join(OUT, "opentv-%s.nvda-addon" % version)
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for dirpath, _, files in os.walk(stage):
            for f in sorted(files):
                full = os.path.join(dirpath, f)
                z.write(full, os.path.relpath(full, stage).replace(os.sep, "/"))
    print("built %s (%d bytes)" % (os.path.relpath(path, ROOT), os.path.getsize(path)))
    with zipfile.ZipFile(path) as z:
        for n in z.namelist():
            print("   ", n)


if __name__ == "__main__":
    main()
