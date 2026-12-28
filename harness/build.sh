#!/bin/sh
# Build everything, into three directories:
#
#   build/bin     the two libraries and the speak window -- what you use
#   build/check   the verification binaries, among them tvh.exe (the
#                 oracle, which drives the original DLL) and tvh_hook.exe
#                 (the same with the decompiled C patched in over it)
#   build/obj     intermediates; safe to delete at any time
#
# Those two need a copy of the original to *run*, though not to build; they
# are what the byte-exact comparison is made against.  The standalone build
# below needs nothing but this repository.
#
# Uses two mingw-w64 compilers, one that makes 32-bit programs and one that
# makes 64-bit ones.  In MSYS2 those are the packages mingw-w64-i686-gcc and
# mingw-w64-x86_64-gcc, and they are found where it puts them.  CC32 and CC64
# name others.
set -e
cd "$(dirname "$0")/.."
# Three directories, so that what came out of a build is not mixed up
# with how it got there:
#   bin    what you would use
#   check  the verification binaries; tools/difftest.py drives these
#   obj    intermediates, one directory per way the sources compile
OUT=build/bin
CHECK=build/check
OBJ=build/obj
GEN=$OBJ/gen
HOOK=$OBJ/hook
TOOL=$OBJ/tool
mkdir -p "$OUT" "$CHECK" "$GEN" "$HOOK/obj" "$TOOL"

# A compiler by its name, or where MSYS2 has it: find_cc <name> <folder> <package>
find_cc() {
  if command -v "$1" 2>/dev/null; then return; fi
  for d in "/$2/bin" "/c/msys64/$2/bin"; do
    if [ -x "$d/$1.exe" ]; then echo "$d/$1.exe"; return; fi
  done
  echo "no $1: in MSYS2, pacman -S $3" >&2
  return 1
}
CC32=${CC32:-$(find_cc i686-w64-mingw32-gcc mingw32 mingw-w64-i686-gcc)}
CC64=${CC64:-$(find_cc x86_64-w64-mingw32-gcc mingw64 mingw-w64-x86_64-gcc)}
# Each runs with its own directory first on the path: the two have DLLs of the same
# names, and one that finds the other's does not start.
BIN32=$(dirname "$(command -v "$CC32")")
BIN64=$(dirname "$(command -v "$CC64")")
cc32() { PATH="$BIN32:$PATH" "$CC32" "$@"; }
cc64() { PATH="$BIN64:$PATH" "$CC64" "$@"; }
# The Python reads object files with nm, and either compiler's reads both kinds.
PATH="$PATH:$BIN64"; export PATH

# Windows locks a DLL while anything has it loaded, and an executable
# while it is running, so a build with the speak window open dies in the
# linker with "cannot open output file".  Say what actually happened.
for f in "$OUT/tvtts.dll" "$OUT/tvtts64.dll" "$OUT/speakwin.exe" \
         "$OUT/tvsapi.dll" "$OUT/tvsapi64.dll" "$OUT/OpenTVSettings.exe"; do
  # opening for append writes nothing, but still fails on a locked file
  if [ -e "$f" ] && ! ( true >> "$f" ) 2>/dev/null; then
    echo "Cannot write $f: it is in use, or not writable." >&2
    echo "Close the speak window, OpenTV Settings, or whatever else has it open, and" >&2
    echo "build again.  Nothing has been changed." >&2
    exit 1
  fi
done
CFLAGS="-std=gnu11 -O2 -g -Wall -Wno-unused-function -D__USE_MINGW_ANSI_STDIO=0 \
  -fno-asynchronous-unwind-tables -fno-stack-protector -fno-builtin-printf -fwrapv -fno-strict-aliasing \
  -Iharness"

# How a 32-bit program or DLL is put together.  Fixed base: hook code calls and jumps
# straight to absolute addresses inside the DLL, which must not shift.  Nothing is
# needed beside what comes out but the C library that is part of Windows.
LD32="-static-libgcc -Wl,--disable-dynamicbase,--disable-reloc-section"

# A program made by mingw starts the 387 at 64 bits of precision, and Windows starts it at
# 53, which is what the engine was made for and what a host has it at.  This object, which
# comes with the compiler, leaves it at 53.
FP53=$(cc32 -print-file-name=CRT_fp8.o)

# What the harness tools have over their own source: the PE loader and its sandbox.
TOOL_OBJS=""
for src in harness/peload.c harness/sandbox.c harness/coverage.c; do
  obj="$TOOL/$(basename "$src" .c).o"
  cc32 $CFLAGS -c "$src" -o "$obj"
  TOOL_OBJS="$TOOL_OBJS $obj"
done

link() { # link <exe> <objects and libraries...>
  exe=$1; shift
  cc32 $LD32 -Wl,--stack,0x800000 -o "$exe" "$@" "$FP53"
}

# --- oracle -----------------------------------------------------------------
cc32 $CFLAGS -c harness/tvh.c -o "$OBJ/tvh.o"
link "$CHECK/tvh.exe" "$OBJ/tvh.o" $TOOL_OBJS
echo "built $CHECK/tvh.exe"

# --- hook build ---------------------------------------------------------------
for f in src/*.fields; do
  python tools/gen_struct.py "$f" "$GEN/$(basename "$f" .fields)_struct.h"
done
HOOK_OBJS=""
for src in $(find src -name '*.c' -not -path 'src/port/*' | sort); do
  obj="$HOOK/obj/$(echo "$src" | sed 's|^src/||; s|/|_|g; s|\.c$|.o|')"
  cc32 $CFLAGS -DTV_HOOK_BUILD -Isrc -Ilang/eng/data -I"$GEN" -c "$src" -o "$obj"
  HOOK_OBJS="$HOOK_OBJS $obj"
done
python tools/gen_hookmap.py src "$HOOK/hooks_gen.c" "$HOOK/defsyms.txt" $HOOK_OBJS
cc32 $CFLAGS -c "$HOOK/hooks_gen.c" -o "$HOOK/hooks_gen.o"
cc32 $CFLAGS -c harness/hooks.c -o "$HOOK/hooks.o"
cc32 $CFLAGS -DTV_HOOK_BUILD -Isrc -Ilang/eng/data -I"$GEN" -c harness/unit.c -o "$HOOK/unit.o"
cc32 $CFLAGS -DTV_WITH_HOOKS -c harness/tvh.c -o "$HOOK/tvh_hook.o"
link "$CHECK/tvh_hook.exe" -Wl,@"$HOOK/defsyms.txt" $TOOL_OBJS "$HOOK/tvh_hook.o" "$HOOK/hooks.o" \
  "$HOOK/unit.o" "$HOOK/hooks_gen.o" $HOOK_OBJS
echo "built $CHECK/tvh_hook.exe"

# --- Spanish hook build -------------------------------------------------------
# The same trick against CGRM_ES.DLL: every function written in
# lang/spa/engine/ is patched
# over the original and the audio has to come out identical.  Spanish is a
# separate decompilation with its own struct layout, so it gets its own struct
# header, its own hook map and its own executable; nothing is shared with src/
# but tv_common.h.  Skipped when there is no Spanish C yet.
if [ -n "$(find lang/spa/engine -name '*.c' 2>/dev/null)" ]; then
  HOOKES=$OBJ/hook_es
  mkdir -p "$HOOKES/obj"
  python tools/gen_struct.py lang/spa/engine/engine.fields "$GEN/es_engine_struct.h"
  ES_OBJS=""
  for src in $(find lang/spa/engine -name '*.c' | sort); do
    obj="$HOOKES/obj/$(echo "$src" | sed 's|^lang/spa/engine/||; s|/|_|g; s|\.c$|.o|')"
    cc32 $CFLAGS -DTV_HOOK_BUILD -Ilang/spa/engine -Isrc -I"$GEN" -c "$src" -o "$obj"
    ES_OBJS="$ES_OBJS $obj"
  done
  python tools/gen_hookmap.py lang/spa/engine "$HOOKES/hooks_gen.c" "$HOOKES/defsyms.txt" $ES_OBJS
  cc32 $CFLAGS -c "$HOOKES/hooks_gen.c" -o "$HOOKES/hooks_gen.o"
  cc32 $CFLAGS -DTV_WITH_HOOKS -c harness/tvh.c -o "$HOOKES/tvh_hook.o"
  cc32 $CFLAGS -DTV_HOOK_BUILD -Ilang/spa/engine -Isrc -I"$GEN" -c harness/unit_es.c -o "$HOOKES/unit_es.o"
  link "$CHECK/tvh_hook_es.exe" -Wl,@"$HOOKES/defsyms.txt" $TOOL_OBJS "$HOOKES/tvh_hook.o" \
    "$HOOK/hooks.o" "$HOOKES/unit_es.o" "$HOOKES/hooks_gen.o" $ES_OBJS
  echo "built $CHECK/tvh_hook_es.exe"
fi

# --- Italian hook build -------------------------------------------------------
# And again against CGRM_IT.DLL.  Italian is the third decompilation and the
# second of the 1995 family: its tree began as the Spanish functions that
# tools/xport.py shows came out of the compiler as the same code, and grows
# from there (docs/ITALIAN.md).  harness/unit_it.c is its unit suite, which so
# far is the synthesiser's.
if [ -n "$(find lang/ita/engine -name '*.c' 2>/dev/null)" ]; then
  HOOKIT=$OBJ/hook_it
  mkdir -p "$HOOKIT/obj"
  python tools/gen_struct.py lang/ita/engine/engine.fields "$GEN/it_engine_struct.h"
  IT_OBJS=""
  for src in $(find lang/ita/engine -name '*.c' | sort); do
    obj="$HOOKIT/obj/$(echo "$src" | sed 's|^lang/ita/engine/||; s|/|_|g; s|\.c$|.o|')"
    cc32 $CFLAGS -DTV_HOOK_BUILD -Ilang/ita/engine -Isrc -I"$GEN" -c "$src" -o "$obj"
    IT_OBJS="$IT_OBJS $obj"
  done
  python tools/gen_hookmap.py lang/ita/engine "$HOOKIT/hooks_gen.c" "$HOOKIT/defsyms.txt" $IT_OBJS
  cc32 $CFLAGS -c "$HOOKIT/hooks_gen.c" -o "$HOOKIT/hooks_gen.o"
  cc32 $CFLAGS -DTV_WITH_HOOKS -c harness/tvh.c -o "$HOOKIT/tvh_hook.o"
  cc32 $CFLAGS -DTV_HOOK_BUILD -Ilang/ita/engine -Isrc -I"$GEN" -c harness/unit_it.c -o "$HOOKIT/unit_it.o"
  link "$CHECK/tvh_hook_it.exe" -Wl,@"$HOOKIT/defsyms.txt" $TOOL_OBJS "$HOOKIT/tvh_hook.o" "$HOOK/hooks.o" \
    "$HOOKIT/unit_it.o" "$HOOKIT/hooks_gen.o" $IT_OBJS
  echo "built $CHECK/tvh_hook_it.exe"
fi

# --- German hook build --------------------------------------------------------
# And against CGRM_DE.DLL, the oldest of the family.  Its tree began as the
# Italian functions tools/xport.py shows came out of the compiler as the same
# code (docs/GERMAN.md).  harness/unit_de.c is its unit suite.
if [ -n "$(find lang/deu/engine -name '*.c' 2>/dev/null)" ]; then
  HOOKDE=$OBJ/hook_de
  mkdir -p "$HOOKDE/obj"
  python tools/gen_struct.py lang/deu/engine/engine.fields "$GEN/de_engine_struct.h"
  DE_OBJS=""
  for src in $(find lang/deu/engine -name '*.c' | sort); do
    obj="$HOOKDE/obj/$(echo "$src" | sed 's|^lang/deu/engine/||; s|/|_|g; s|\.c$|.o|')"
    cc32 $CFLAGS -DTV_HOOK_BUILD -Ilang/deu/engine -Isrc -I"$GEN" -c "$src" -o "$obj"
    DE_OBJS="$DE_OBJS $obj"
  done
  python tools/gen_hookmap.py lang/deu/engine "$HOOKDE/hooks_gen.c" "$HOOKDE/defsyms.txt" $DE_OBJS
  cc32 $CFLAGS -c "$HOOKDE/hooks_gen.c" -o "$HOOKDE/hooks_gen.o"
  cc32 $CFLAGS -DTV_WITH_HOOKS -c harness/tvh.c -o "$HOOKDE/tvh_hook.o"
  cc32 $CFLAGS -DTV_HOOK_BUILD -Ilang/deu/engine -Isrc -I"$GEN" -c harness/unit_de.c -o "$HOOKDE/unit_de.o"
  link "$CHECK/tvh_hook_de.exe" -Wl,@"$HOOKDE/defsyms.txt" $TOOL_OBJS "$HOOKDE/tvh_hook.o" "$HOOK/hooks.o" \
    "$HOOKDE/unit_de.o" "$HOOKDE/hooks_gen.o" $DE_OBJS
  echo "built $CHECK/tvh_hook_de.exe"
fi

# --- French hook build --------------------------------------------------------
# And against CGRM_FR.DLL, of the same month as the other three and another
# line: its tree began as theirs did, but its stage 1 is the 1997 English engine's
# and its stages 2 and 3 are its own (docs/FRENCH.md).  harness/unit_fr.c is its
# unit suite.
if [ -n "$(find lang/fra/engine -name '*.c' 2>/dev/null)" ]; then
  HOOKFR=$OBJ/hook_fr
  mkdir -p "$HOOKFR/obj"
  python tools/gen_struct.py lang/fra/engine/engine.fields "$GEN/fr_engine_struct.h"
  FR_OBJS=""
  for src in $(find lang/fra/engine -name '*.c' | sort); do
    obj="$HOOKFR/obj/$(echo "$src" | sed 's|^lang/fra/engine/||; s|/|_|g; s|\.c$|.o|')"
    cc32 $CFLAGS -DTV_HOOK_BUILD -Ilang/fra/engine -Isrc -I"$GEN" -c "$src" -o "$obj"
    FR_OBJS="$FR_OBJS $obj"
  done
  python tools/gen_hookmap.py lang/fra/engine "$HOOKFR/hooks_gen.c" "$HOOKFR/defsyms.txt" $FR_OBJS
  cc32 $CFLAGS -c "$HOOKFR/hooks_gen.c" -o "$HOOKFR/hooks_gen.o"
  cc32 $CFLAGS -DTV_WITH_HOOKS -c harness/tvh.c -o "$HOOKFR/tvh_hook.o"
  cc32 $CFLAGS -DTV_HOOK_BUILD -Ilang/fra/engine -Isrc -I"$GEN" -c harness/unit_fr.c -o "$HOOKFR/unit_fr.o"
  link "$CHECK/tvh_hook_fr.exe" -Wl,@"$HOOKFR/defsyms.txt" $TOOL_OBJS "$HOOKFR/tvh_hook.o" "$HOOK/hooks.o" \
    "$HOOKFR/unit_fr.o" "$HOOKFR/hooks_gen.o" $FR_OBJS
  echo "built $CHECK/tvh_hook_fr.exe"
fi

# --- standalone build ---------------------------------------------------------
# No Centigram binary anywhere in here.  The engine is the C in src/, and the
# constant tables it reads are committed as lang/enu/data/engine.tvdata -- see
# NOTICE for whose work those are.  Set TV_DLL to build from your own copy of the original
# instead; tools/extract_data.py says why the two are interchangeable.
DATA=${TV_DLL:-${TV_DATA:-lang/enu/data/engine.tvdata}}
if [ ! -f "$DATA" ]; then
  echo "no $DATA: set TV_DATA or TV_DLL, or run tools/extract_data.py" >&2
  exit 1
fi
PORT=$OBJ/port
mkdir -p "$PORT/obj"
PORT_OBJS=""
for src in $(find src -name '*.c' | sort); do
  obj="$PORT/obj/$(echo "$src" | sed 's|^src/||; s|/|_|g; s|\.c$|.o|')"
  cc32 $CFLAGS -Isrc -Iinclude -Ilang/eng/data -I"$GEN" -c "$src" -o "$obj"
  PORT_OBJS="$PORT_OBJS $obj"
done
python tools/gen_data.py "$DATA" src "$GEN/tvdata.s" $PORT_OBJS
cc32 $CFLAGS -c "$GEN/tvdata.s" -o "$PORT/obj/tvdata.o"
PORT_OBJS="$PORT_OBJS $PORT/obj/tvdata.o"

# British English: no front end of its own, just the American one with stage
# 3's vowel targets re-aimed, so this is a handful of wrappers.
GB_OBJS=""
for src in $(find lang/eng/port -name '*.c' | sort); do
  obj="$PORT/obj/$(echo "$src" | sed 's|/|_|g; s|\.c$|.o|')"
  cc32 $CFLAGS -Isrc -Iinclude -I"$GEN" -c "$src" -o "$obj"
  GB_OBJS="$GB_OBJS $obj"
done
PORT_OBJS="$PORT_OBJS $GB_OBJS"

# --- Mandarin, in the same library --------------------------------------------
# No engine and no decompilation: lang/cmn/port makes the frames that the 1997
# synthesiser reads.  Its dictionary is one file, compiled by tools/gen_cmn_dict.py and
# taken in as it is.
#
# -msse2 -mfpmath=sse, which nothing else here needs: the engine is whole numbers
# throughout, and this is doubles that have to come to the same bytes at both widths.  The
# 387 keeps more of them than a double has.
cat > "$GEN/cmn_lexicon.s" <<'ASM'
    .section .rdata,"dr"
    .balign 4
    .globl cmn_lexicon
    .globl _cmn_lexicon
cmn_lexicon:
_cmn_lexicon:
    .incbin "lang/cmn/data/lexicon.bin"
ASM
cc32 $CFLAGS -c "$GEN/cmn_lexicon.s" -o "$PORT/obj/cmn_lexicon.o"
CMN_OBJS="$PORT/obj/cmn_lexicon.o"
for src in $(find lang/cmn/port -name '*.c' | sort); do
  obj="$PORT/obj/$(echo "$src" | sed 's|/|_|g; s|\.c$|.o|')"
  cc32 $CFLAGS -msse2 -mfpmath=sse -Isrc -Iinclude -Ilang/cmn/port -I"$GEN" -c "$src" -o "$obj"
  CMN_OBJS="$CMN_OBJS $obj"
done
PORT_OBJS="$PORT_OBJS $CMN_OBJS"

cc32 $CFLAGS -msse2 -mfpmath=sse -Ilang/cmn/port -c tests/cmn_check.c -o "$PORT/obj/cmn_check.o"
link "$CHECK/cmn_check32.exe" "$PORT/obj/cmn_check.o"   $(echo "$CMN_OBJS" | tr ' ' '
' | grep -v 'tvtts_cmn' | tr '
' ' ')

# --- the Spanish engine, in the same library ----------------------------------
# One library carries every language, and the two decompilations give the same
# names to the same jobs -- both engines have an Engine_Feed, and they are
# different functions on different objects.  So Spanish is compiled with every
# name of its own prefixed es_, from a header tools/gen_rename.py writes out of
# the annotations, and its data is laid out under the same prefix.  src/port/api.c
# is the only file that knows there is more than one engine.
ES_DATA=${TV_DLL_ES:-${TV_DATA_ES:-lang/spa/data/engine.tvdata}}
if [ -n "$(find lang/spa/engine -name '*.c' 2>/dev/null)" ] && [ -f "$ES_DATA" ]; then
  ESPORT=$OBJ/esport
  mkdir -p "$ESPORT/obj"
  python tools/gen_rename.py lang/spa/engine,lang/spa/port es_ "$GEN/es_rename.h"
  ES_LIB_OBJS=""
  for src in $(find lang/spa/engine lang/spa/port -name '*.c' | sort); do
    obj="$ESPORT/obj/$(echo "$src" | sed 's|/|_|g; s|\.c$|.o|')"
    cc32 $CFLAGS -Ilang/spa/engine -Isrc -Iinclude -I"$GEN" -include "$GEN/es_rename.h" \
      -c "$src" -o "$obj"
    ES_LIB_OBJS="$ES_LIB_OBJS $obj"
  done
  python tools/gen_data.py --prefix es_ "$ES_DATA" lang/spa/engine,lang/spa/port \
    "$GEN/tvdata_es.s" $ES_LIB_OBJS
  cc32 $CFLAGS -c "$GEN/tvdata_es.s" -o "$ESPORT/obj/tvdata_es.o"
  PORT_OBJS="$PORT_OBJS $ES_LIB_OBJS $ESPORT/obj/tvdata_es.o"
else
  echo "no Spanish data at $ES_DATA: the library will go without it" >&2
fi

# --- the Italian engine, likewise ---------------------------------------------
IT_DATA=${TV_DLL_IT:-${TV_DATA_IT:-lang/ita/data/engine.tvdata}}
if [ -n "$(find lang/ita/engine -name '*.c' 2>/dev/null)" ] && [ -f "$IT_DATA" ]; then
  ITPORT=$OBJ/itport
  mkdir -p "$ITPORT/obj"
  python tools/gen_rename.py lang/ita/engine,lang/ita/port it_ "$GEN/it_rename.h"
  IT_LIB_OBJS=""
  for src in $(find lang/ita/engine lang/ita/port -name '*.c' | sort); do
    obj="$ITPORT/obj/$(echo "$src" | sed 's|/|_|g; s|\.c$|.o|')"
    cc32 $CFLAGS -Ilang/ita/engine -Isrc -Iinclude -I"$GEN" -include "$GEN/it_rename.h" \
      -c "$src" -o "$obj"
    IT_LIB_OBJS="$IT_LIB_OBJS $obj"
  done
  python tools/gen_data.py --prefix it_ "$IT_DATA" lang/ita/engine,lang/ita/port \
    "$GEN/tvdata_it.s" $IT_LIB_OBJS
  cc32 $CFLAGS -c "$GEN/tvdata_it.s" -o "$ITPORT/obj/tvdata_it.o"
  PORT_OBJS="$PORT_OBJS $IT_LIB_OBJS $ITPORT/obj/tvdata_it.o"
else
  echo "no Italian data at $IT_DATA: the library will go without it" >&2
fi

# --- the German engine, likewise ---------------------------------------------
DE_DATA=${TV_DLL_DE:-${TV_DATA_DE:-lang/deu/data/engine.tvdata}}
if [ -n "$(find lang/deu/engine -name '*.c' 2>/dev/null)" ] && [ -f "$DE_DATA" ]; then
  DEPORT=$OBJ/deport
  mkdir -p "$DEPORT/obj"
  python tools/gen_rename.py lang/deu/engine,lang/deu/port de_ "$GEN/de_rename.h"
  DE_LIB_OBJS=""
  for src in $(find lang/deu/engine lang/deu/port -name '*.c' | sort); do
    obj="$DEPORT/obj/$(echo "$src" | sed 's|/|_|g; s|\.c$|.o|')"
    cc32 $CFLAGS -Ilang/deu/engine -Isrc -Iinclude -I"$GEN" -include "$GEN/de_rename.h" \
      -c "$src" -o "$obj"
    DE_LIB_OBJS="$DE_LIB_OBJS $obj"
  done
  python tools/gen_data.py --prefix de_ "$DE_DATA" lang/deu/engine,lang/deu/port \
    "$GEN/tvdata_de.s" $DE_LIB_OBJS
  cc32 $CFLAGS -c "$GEN/tvdata_de.s" -o "$DEPORT/obj/tvdata_de.o"
  PORT_OBJS="$PORT_OBJS $DE_LIB_OBJS $DEPORT/obj/tvdata_de.o"
else
  echo "no German data at $DE_DATA: the library will go without it" >&2
fi

# --- the French engine, likewise ---------------------------------------------
FR_DATA=${TV_DLL_FR:-${TV_DATA_FR:-lang/fra/data/engine.tvdata}}
if [ -n "$(find lang/fra/engine -name '*.c' 2>/dev/null)" ] && [ -f "$FR_DATA" ]; then
  FRPORT=$OBJ/frport
  mkdir -p "$FRPORT/obj"
  python tools/gen_rename.py lang/fra/engine,lang/fra/port fr_ "$GEN/fr_rename.h"
  FR_LIB_OBJS=""
  for src in $(find lang/fra/engine lang/fra/port -name '*.c' | sort); do
    obj="$FRPORT/obj/$(echo "$src" | sed 's|/|_|g; s|\.c$|.o|')"
    cc32 $CFLAGS -Ilang/fra/engine -Isrc -Iinclude -I"$GEN" -include "$GEN/fr_rename.h" \
      -c "$src" -o "$obj"
    FR_LIB_OBJS="$FR_LIB_OBJS $obj"
  done
  python tools/gen_data.py --prefix fr_ "$FR_DATA" lang/fra/engine,lang/fra/port \
    "$GEN/tvdata_fr.s" $FR_LIB_OBJS
  cc32 $CFLAGS -c "$GEN/tvdata_fr.s" -o "$FRPORT/obj/tvdata_fr.o"
  PORT_OBJS="$PORT_OBJS $FR_LIB_OBJS $FRPORT/obj/tvdata_fr.o"
else
  echo "no French data at $FR_DATA: the library will go without it" >&2
fi

link "$CHECK/tv.exe" $PORT_OBJS
echo "built $CHECK/tv.exe"

# --- library tests ------------------------------------------------------------
# Everything but the CLI front end, plus the test program in its place.
LIB_OBJS=$(echo "$PORT_OBJS" | tr ' ' '
' | grep -v '/port_main\.o$' | tr '
' ' ')
cc32 $CFLAGS -Isrc -Iinclude -I"$GEN" -c tests/api_test.c -o "$PORT/obj/api_test.o"
link "$CHECK/api_test.exe" "$PORT/obj/api_test.o" $LIB_OBJS
echo "built $CHECK/api_test.exe"

# --- the shared library -------------------------------------------------------
# Everything the CLI links, minus the CLI.  Only the names in
# platform/windows/tvtts.def are exported, so the engine's own symbols stay
# private; they are plain cdecl names, which is what ctypes and P/Invoke want.
cc32 $LD32 -shared -o "$OUT/tvtts.dll" $LIB_OBJS \
  -Wl,--out-implib,"$OUT/libtvtts.a" platform/windows/tvtts.def
echo "built $OUT/tvtts.dll"

# The same tests again, this time across the DLL boundary, so the exports and
# the calling convention are exercised rather than assumed.
link "$CHECK/api_test_dll.exe" "$PORT/obj/api_test.o" "$OUT/libtvtts.a"
echo "built $CHECK/api_test_dll.exe"

# --- the SAPI 5 voice, 32-bit ------------------------------------------------
# A COM in-process server with the engine linked into it rather than beside it:
# a COM DLL is loaded by full path and its own directory is not searched for
# dependents, so one that needed tvtts.dll next to it would load in some hosts
# and not others.  The four COM entry points are exported, and what OpenTV
# Settings has of the library, so that it needs no engine of its own.
SAPI=platform/windows/sapi5
mkdir -p "$OBJ/sapi"
for f in tvsapi settings voicelist; do
  cc32 $CFLAGS -Wextra -I$SAPI -Iinclude -c $SAPI/$f.c -o "$OBJ/sapi/${f}32.o"
done
SAPI32="$OBJ/sapi/tvsapi32.o $OBJ/sapi/settings32.o $OBJ/sapi/voicelist32.o"
cc32 $LD32 -shared -Wl,--enable-stdcall-fixup -Wl,--out-implib,"$OBJ/sapi/libtvsapi.a" \
  -o "$OUT/tvsapi.dll" $SAPI32 $LIB_OBJS $SAPI/tvsapi.def -lole32 -ladvapi32
echo "built $OUT/tvsapi.dll"

# The same server test as at 64 bits.  32 bits is where a COM vtable can go wrong on its own --
# __stdcall decoration, and the export names regsvr32 looks for -- so it is
# worth running here rather than assuming the 64-bit pass covers it.
cc32 $CFLAGS -Iplatform/windows/sapi5 -c platform/windows/sapi5/sapi_test.c -o "$PORT/obj/sapi_test.o"
link "$CHECK/sapi_test32.exe" "$PORT/obj/sapi_test.o" -lole32 -ladvapi32
echo "built $CHECK/sapi_test32.exe"

# --- OpenTV Settings -----------------------------------------------------------
# The sample rate, the custom voices and the dictionary of the SAPI voices.  It
# is a 32-bit program so that there is one for every Windows, and what it keeps
# in the registry is read by the voices of both widths.
( PATH="$BIN32:$PATH"; windres -F pe-i386 -I$SAPI -Iinclude $SAPI/config.rc -o "$OBJ/sapi/config.res.o" )
SETTINGS="$SAPI/settings.c $SAPI/voicefile.c $OBJ/sapi/config.res.o $OBJ/sapi/libtvsapi.a $FP53"
SETTINGS_LIBS="-lcomctl32 -lcomdlg32 -lwinmm -lgdi32 -ladvapi32"
cc32 -std=gnu11 -O2 -Wall -Wextra -municode -mwindows -static-libgcc -I$SAPI -Iinclude \
  -o "$OUT/OpenTVSettings.exe" $SAPI/config.c $SETTINGS $SETTINGS_LIBS
echo "built $OUT/OpenTVSettings.exe"

# Two tests that need Windows' own parts, and keep out of the computer's
# registry with one of their own: the settings program pressed and typed into on
# a desktop that is not shown, and the voices spoken with through SAPI itself.
cc32 -std=gnu11 -O2 -Wall -Wextra -municode -static-libgcc -I$SAPI -Iinclude \
  -o "$CHECK/config_test.exe" $SAPI/config_test.c $SETTINGS $SETTINGS_LIBS \
  -lole32 -loleacc -loleaut32 -luuid
echo "built $CHECK/config_test.exe"
cc32 -std=gnu11 -O2 -Wall -Wextra -static-libgcc -I$SAPI -Iinclude \
  -o "$CHECK/sapi_real_test32.exe" $SAPI/sapi_real_test.c $SAPI/settings.c \
  "$OBJ/sapi/libtvsapi.a" $FP53 -lole32 -luuid -ladvapi32
echo "built $CHECK/sapi_real_test32.exe"

# --- 64-bit ---------------------------------------------------------------
# The first 64-bit TruVoice.  The data comes out of the image with eight-byte pointers
# (tools/gen_data.py --bits 64).
P64=$OBJ/port64
mkdir -p "$P64/obj"
CF64="-std=gnu11 -O2 -g -Wall -Wno-unused-function -fwrapv \
  -fno-strict-aliasing -Isrc -Iinclude -Ilang/eng/data -I$GEN"
OBJ64=""
for src in $(find src -name '*.c' | sort); do
  obj="$P64/obj/$(echo "$src" | sed 's|^src/||; s|/|_|g; s|\.c$|.o|')"
  cc64 $CF64 -c "$src" -o "$obj"
  OBJ64="$OBJ64 $obj"
done
python tools/gen_data.py "$DATA" src "$GEN/tvdata64.s" $OBJ64
cc64 -c "$GEN/tvdata64.s" -o "$P64/obj/tvdata.o"
OBJ64="$OBJ64 $P64/obj/tvdata.o"

# British English at 64 bits, on the same terms.
GB64=""
for src in $(find lang/eng/port -name '*.c' | sort); do
  obj="$P64/obj/$(echo "$src" | sed 's|/|_|g; s|\.c$|.o|')"
  cc64 $CF64 -c "$src" -o "$obj"
  GB64="$GB64 $obj"
done
OBJ64="$OBJ64 $GB64"

# Mandarin at 64 bits, on the same terms.
cc64 -c "$GEN/cmn_lexicon.s" -o "$P64/obj/cmn_lexicon.o"
CMN64="$P64/obj/cmn_lexicon.o"
for src in $(find lang/cmn/port -name '*.c' | sort); do
  obj="$P64/obj/$(echo "$src" | sed 's|/|_|g; s|\.c$|.o|')"
  cc64 $CF64 -Ilang/cmn/port -c "$src" -o "$obj"
  CMN64="$CMN64 $obj"
done
OBJ64="$OBJ64 $CMN64"

# Its front end alone, for tests/cmn_check.py to hold to the Python.
cc64 $CF64 -Ilang/cmn/port -c tests/cmn_check.c -o "$P64/obj/cmn_check.o"
cc64 -o "$CHECK/cmn_check.exe" "$P64/obj/cmn_check.o"   $(echo "$CMN64" | tr ' ' '
' | grep -v 'tvtts_cmn' | tr '
' ' ') -lm


# Spanish, the same way as at 32 bits: every name of its own prefixed, and its
# data laid out under the prefix.  A stored address is four bytes at either word
# width -- that is what tv_ref is for -- so nothing about the data changes here.
if [ -n "$(find lang/spa/engine -name '*.c' 2>/dev/null)" ] && [ -f "$ES_DATA" ]; then
  ES64=""
  for src in $(find lang/spa/engine lang/spa/port -name '*.c' | sort); do
    obj="$P64/obj/$(echo "$src" | sed 's|/|_|g; s|\.c$|.o|')"
    cc64 $CF64 -Ilang/spa/engine -include "$GEN/es_rename.h" -c "$src" -o "$obj"
    ES64="$ES64 $obj"
  done
  python tools/gen_data.py --prefix es_ "$ES_DATA" lang/spa/engine,lang/spa/port \
    "$GEN/tvdata64_es.s" $ES64
  cc64 -c "$GEN/tvdata64_es.s" -o "$P64/obj/tvdata_es.o"
  OBJ64="$OBJ64 $ES64 $P64/obj/tvdata_es.o"
fi

# ...and Italian.
if [ -n "$(find lang/ita/engine -name '*.c' 2>/dev/null)" ] && [ -f "$IT_DATA" ]; then
  IT64=""
  for src in $(find lang/ita/engine lang/ita/port -name '*.c' | sort); do
    obj="$P64/obj/$(echo "$src" | sed 's|/|_|g; s|\.c$|.o|')"
    cc64 $CF64 -Ilang/ita/engine -include "$GEN/it_rename.h" -c "$src" -o "$obj"
    IT64="$IT64 $obj"
  done
  python tools/gen_data.py --prefix it_ "$IT_DATA" lang/ita/engine,lang/ita/port \
    "$GEN/tvdata64_it.s" $IT64
  cc64 -c "$GEN/tvdata64_it.s" -o "$P64/obj/tvdata_it.o"
  OBJ64="$OBJ64 $IT64 $P64/obj/tvdata_it.o"
fi

# ...and German.
if [ -n "$(find lang/deu/engine -name '*.c' 2>/dev/null)" ] && [ -f "$DE_DATA" ]; then
  DE64=""
  for src in $(find lang/deu/engine lang/deu/port -name '*.c' | sort); do
    obj="$P64/obj/$(echo "$src" | sed 's|/|_|g; s|\.c$|.o|')"
    cc64 $CF64 -Ilang/deu/engine -include "$GEN/de_rename.h" -c "$src" -o "$obj"
    DE64="$DE64 $obj"
  done
  python tools/gen_data.py --prefix de_ "$DE_DATA" lang/deu/engine,lang/deu/port \
    "$GEN/tvdata64_de.s" $DE64
  cc64 -c "$GEN/tvdata64_de.s" -o "$P64/obj/tvdata_de.o"
  OBJ64="$OBJ64 $DE64 $P64/obj/tvdata_de.o"
fi

# ...and French.
if [ -n "$(find lang/fra/engine -name '*.c' 2>/dev/null)" ] && [ -f "$FR_DATA" ]; then
  FR64=""
  for src in $(find lang/fra/engine lang/fra/port -name '*.c' | sort); do
    obj="$P64/obj/$(echo "$src" | sed 's|/|_|g; s|\.c$|.o|')"
    cc64 $CF64 -Ilang/fra/engine -include "$GEN/fr_rename.h" -c "$src" -o "$obj"
    FR64="$FR64 $obj"
  done
  python tools/gen_data.py --prefix fr_ "$FR_DATA" lang/fra/engine,lang/fra/port \
    "$GEN/tvdata64_fr.s" $FR64
  cc64 -c "$GEN/tvdata64_fr.s" -o "$P64/obj/tvdata_fr.o"
  OBJ64="$OBJ64 $FR64 $P64/obj/tvdata_fr.o"
fi

cc64 -o "$CHECK/tv64.exe" $OBJ64
echo "built $CHECK/tv64.exe"

LIB64=$(echo "$OBJ64" | tr ' ' '\n' | grep -v '/port_main\.o$' | tr '\n' ' ')
cc64 $CF64 -c tests/api_test.c -o "$P64/obj/api_test.o"
cc64 -o "$CHECK/api_test64.exe" "$P64/obj/api_test.o" $LIB64
echo "built $CHECK/api_test64.exe"

# British English: that the accent reaches the audio, and that American is
# untouched by it.  Linked against the library rather than the DLL, so a
# failure is in the engine and not in an export table.
cc64 $CF64 -c tests/gb_check.c -o "$P64/obj/gb_check.o"
cc64 -o "$CHECK/gb_check.exe" "$P64/obj/gb_check.o" $LIB64
echo "built $CHECK/gb_check.exe"

# ...and the oracle the British substitution patterns are generated against:
# what stage 1 actually hands the swap, which is not what the phoneme printer
# shows.  See tools/gb_spans.c.
cc64 $CF64 -c tools/gb_spans.c -o "$P64/obj/gb_spans.o"
cc64 -o "$CHECK/gb_spans.exe" "$P64/obj/gb_spans.o" $LIB64
echo "built $CHECK/gb_spans.exe"

# ...and the one that says whether the accent reached the audio at all.  It
# wraps Synth_Frame, so it reports the exact formants the filter bank is
# handed, after every rule and every table.  Shifting stage 3's targets looked
# right and moved nothing; this is what showed it.
GBF=$OBJ/gbformants
mkdir -p "$GBF"
GBF_REST=$(echo "$LIB64" | tr ' ' '
' |   grep -vE '/gb_check\.o$|/gb_spans\.o$' | tr '
' ' ')
cc64 $CF64 -c tools/gb_formants.c -o "$GBF/gb_formants.o"
cc64 -o "$CHECK/gb_formants.exe" "$GBF/gb_formants.o" $GBF_REST   -Wl,--wrap=Synth_Frame
echo "built $CHECK/gb_formants.exe"

# ...and the oracle for the /r/ rules, which are a question about the phoneme
# string rather than the audio: the same phrase in both accents, side by side,
# so a linking /r/ that fired (or did not) is visible.  See tools/gb_links.c.
# Its object goes in its own directory so it never joins OBJ64 and so never
# turns up as a second main() in another tool's link.
GBL=$OBJ/gblinks
mkdir -p "$GBL"
cc64 $CF64 -c tools/gb_links.c -o "$GBL/gb_links.o"
cc64 -o "$CHECK/gb_links.exe" "$GBL/gb_links.o" $GBF_REST
echo "built $CHECK/gb_links.exe"

# --- the filter-state diagnostic ---------------------------------------------
# Built with TV_DIAG, which is the only thing that compiles the counters in, so
# nothing above is affected.  It says how hard a voice drives the filter bank
# and whether any state leaves 16 bits -- which is how a custom voice is told
# apart from a broken one.  See docs/VOICES.md.
VD=$OBJ/voicediag
mkdir -p "$VD"
VD_OBJS=""
for src in src/engine/generate.c src/engine/frame.c tools/voicediag.c; do
  obj="$VD/$(basename "$src" .c).o"
  cc64 $CF64 -DTV_DIAG -c "$src" -o "$obj"
  VD_OBJS="$VD_OBJS $obj"
done
# Anchored on the separator: objects are named by flattening the source path,
# so lang/spa/engine/generate.c becomes lang_spa_engine_generate.o, which ends
# in engine_generate.o.  An unanchored pattern drops the Spanish object too and
# es_Synth_Generate goes undefined.
VD_REST=$(echo "$LIB64" | tr ' ' '
' |   grep -vE '/engine_generate\.o$|/engine_frame\.o$' | tr '
' ' ')
cc64 -o "$CHECK/voicediag.exe" $VD_OBJS $VD_REST
echo "built $CHECK/voicediag.exe"

cc64 -shared -o "$OUT/tvtts64.dll" $LIB64 \
  -Wl,--out-implib,"$OUT/libtvtts64.a" platform/windows/tvtts.def
echo "built $OUT/tvtts64.dll"

# --- the SAPI 5 voice, 64-bit, and the test that drives it ------------------
# 64-bit SAPI applications need a 64-bit voice and 32-bit ones a 32-bit voice,
# so both are built; each registers tokens naming a server of its own width.
for f in tvsapi settings voicelist; do
  cc64 $CF64 -Wextra -I$SAPI -c $SAPI/$f.c -o "$OBJ/sapi/${f}64.o"
done
SAPI64="$OBJ/sapi/tvsapi64.o $OBJ/sapi/settings64.o $OBJ/sapi/voicelist64.o"
cc64 -shared -Wl,--out-implib,"$OBJ/sapi/libtvsapi64.a" -o "$OUT/tvsapi64.dll" \
  $SAPI64 $LIB64 $SAPI/tvsapi.def -lole32 -ladvapi32
echo "built $OUT/tvsapi64.dll"

# The server driven through its own DllGetClassObject, with a site and a token
# of the test's own -- so it needs no registry entries and no administrator.
cc64 -std=gnu11 -O2 -Wall -Wextra -Iplatform/windows/sapi5 -o "$CHECK/sapi_test.exe"   platform/windows/sapi5/sapi_test.c -lole32 -luuid -ladvapi32
echo "built $CHECK/sapi_test.exe"
cc64 -std=gnu11 -O2 -Wall -Wextra -I$SAPI -Iinclude \
  -o "$CHECK/sapi_real_test64.exe" $SAPI/sapi_real_test.c $SAPI/settings.c \
  "$OBJ/sapi/libtvsapi64.a" -lole32 -luuid -ladvapi32
echo "built $CHECK/sapi_real_test64.exe"

# --- the speak window ---------------------------------------------------------
# A Win32 GUI over the library: type text, pick a voice, hear it, save a WAV.
# Built 64-bit against tvtts64.dll.  The import library is
# named by path rather than with -L, which is shorter than telling the
# linker a directory and then a name that is only in it.
cc64 -O2 -Wall -Wextra -municode -mwindows -o "$OUT/speakwin.exe" \
  platform/windows/speakwin/speakwin.c -Iinclude "$OUT/libtvtts64.a" \
  -lcomctl32 -lwinmm -lcomdlg32 -lgdi32
echo "built $OUT/speakwin.exe"

# --- packages, if any have already been built --------------------------------
# The engine reaches people through packages -- the NVDA add-on, the SAPI 5
# installer -- and each takes a *copy* of it at packaging time.  A package
# sitting next to a freshly built DLL and carrying the previous one is worse
# than no package at all: it looks current, installs cleanly, and quietly
# speaks with the old engine.  That is exactly how the Spanish contour fix
# came to be untestable on 2026-09-29.
#
# Packaging itself stays opt-in -- someone who has never built one sees nothing
# here -- but anything already built is rebuilt with everything else, so it can
# never fall behind the engine.  A new platform target belongs in this block
# too, on the same terms.
if ls "$OUT"/*.nvda-addon >/dev/null 2>&1; then
  rm -f "$OUT"/*.nvda-addon
  python tools/make_addon.py >/dev/null && echo "repackaged the NVDA add-on"
fi

# The SAPI 5 installer carries both tvsapi DLLs, and those have the engine
# linked into them, so it goes stale the same way.  NSIS is not part of the
# toolchain this project otherwise needs, so it is looked for rather than
# assumed; without it the stale installer is removed instead, because leaving
# one that looks current is the failure being prevented.
SETUP="$OUT/OpenTV-SAPI5-Setup.exe"
if [ -e "$SETUP" ]; then
  NSIS=""
  if command -v makensis >/dev/null 2>&1; then
    NSIS=makensis
  else
    for c in "/c/Program Files (x86)/NSIS/makensis.exe" \
             "/c/Program Files/NSIS/makensis.exe"; do
      if [ -x "$c" ]; then NSIS=$c; break; fi
    done
  fi
  if [ -n "$NSIS" ]; then
    if "$NSIS" platform/windows/sapi5/installer.nsi >/dev/null 2>&1; then
      echo "rebuilt $SETUP"
    else
      rm -f "$SETUP"
      echo "warning: makensis failed; removed the stale SAPI 5 installer" >&2
    fi
  else
    rm -f "$SETUP"
    echo "warning: NSIS not found, so the SAPI 5 installer was stale and has" >&2
    echo "         been removed.  Rebuild it with:" >&2
    echo "           makensis platform/windows/sapi5/installer.nsi" >&2
  fi
fi

# The build prints a line per target as it goes, which is a lot to read
# back.  This is the part worth reading: what exists now and where.
echo
echo "Ready to use, in $OUT:"
for f in tvtts.dll tvtts64.dll tvsapi.dll tvsapi64.dll OpenTVSettings.exe speakwin.exe; do
  [ -f "$OUT/$f" ] && echo "    $f"
done
echo "  link against it with $OUT/libtvtts.a or $OUT/libtvtts64.a"
echo "  the NVDA add-on is a separate step: python tools/make_addon.py"
echo "    (one already packaged is rebuilt here, so it cannot go stale)"
echo "  the SAPI 5 installer likewise: makensis platform/windows/sapi5/installer.nsi"
echo "  the SAPI voices are registered by the installer, or by hand:"
echo "    regsvr32 $OUT/tvsapi64.dll   (64-bit applications)"
echo "    regsvr32 $OUT/tvsapi.dll     (32-bit, needs the 32-bit regsvr32)"
echo
echo "Verification binaries, in $CHECK: $(ls "$CHECK" | tr '\n' ' ')"
echo "  run them with python tools/difftest.py"
echo
echo "Intermediates are under $OBJ and can be deleted at any time."
