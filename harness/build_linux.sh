#!/bin/sh
# Build the library on Linux, and the Speech Dispatcher module over it.
#
#   build/linux/libtvtts.so     the library, exporting tvtts_* and nothing else
#   build/linux/libtvtts.a      the same, to link into a program
#   build/linux/tv              the command line speaker, for checking
#   build/linux/api_test        tests/api_test.c against the library
#   build/linux/sd_opentv       the Speech Dispatcher output module, if the
#                               module headers are installed (libspeechd-dev)
#   build/linux/obj             intermediates; safe to delete at any time
#
# It is the 64-bit library of harness/build.sh, built the same way from the same
# sources, with the steps that only a Windows build needs left out: no hook build,
# no original DLL and no PE linker.  The data is laid out by the same generators
# from the same committed tables, so a Linux build needs nothing that is not in
# the repository.
#
# Needs a C compiler, binutils (nm, ar) and Python 3.  For the module, Speech
# Dispatcher's headers and module library:
#
#   sudo apt install build-essential python3 libspeechd-dev
#
# CC and PYTHON can be set to use others.
set -e
cd "$(dirname "$0")/.."

CC=${CC:-cc}
PYTHON=${PYTHON:-python3}
OUT=build/linux
OBJ=$OUT/obj
GEN=$OBJ/gen
mkdir -p "$OBJ/core" "$GEN"

# -fPIC, because the same objects make the shared library.  -ffp-contract=off is for
# Mandarin, whose doubles have to come to the same bytes as they do on Windows: a
# compiler may otherwise fuse a multiply and an add into one rounding, which x86-64
# does not do by default and other machines do.  The generated assembly marks no
# stack as executable.
CF="-std=gnu11 -O2 -g -Wall -Wno-unused-function -fwrapv -fno-strict-aliasing -fPIC \
  -ffp-contract=off"
AS="-Wa,--noexecstack"

objname() { # objname <dir> <source>
  echo "$1/$(echo "$2" | sed 's|/|_|g; s|\.c$|.o|')"
}

# --- the struct layouts -------------------------------------------------------
for f in src/*.fields; do
  $PYTHON tools/gen_struct.py "$f" "$GEN/$(basename "$f" .fields)_struct.h"
done
for l in spa:es ita:it deu:de fra:fr; do
  d=${l%%:*}; p=${l##*:}
  if [ -f "lang/$d/engine/engine.fields" ]; then
    $PYTHON tools/gen_struct.py "lang/$d/engine/engine.fields" "$GEN/${p}_engine_struct.h"
  fi
done

# --- the American engine, and the library's front --------------------------------
DATA=${TV_DLL:-${TV_DATA:-lang/enu/data/engine.tvdata}}
CORE=""
for src in $(find src -name '*.c' | sort); do
  obj=$(objname "$OBJ/core" "$src")
  $CC $CF -Isrc -Iinclude -Ilang/eng/data -I"$GEN" -c "$src" -o "$obj"
  CORE="$CORE $obj"
done
$PYTHON tools/gen_data.py "$DATA" src "$GEN/tvdata.s" $CORE
$CC $AS -c "$GEN/tvdata.s" -o "$OBJ/core/tvdata.o"
ALL="$CORE $OBJ/core/tvdata.o"

# British English: the American engine with its vowels moved.
for src in $(find lang/eng/port -name '*.c' | sort); do
  obj=$(objname "$OBJ/core" "$src")
  $CC $CF -Isrc -Iinclude -I"$GEN" -c "$src" -o "$obj"
  ALL="$ALL $obj"
done

# Mandarin: OpenTV's own, with its dictionary taken in as it is.  The Windows
# build's .rdata is .rodata here.
cat > "$GEN/cmn_lexicon.s" <<'ASM'
    .section .rodata
    .balign 4
    .globl cmn_lexicon
cmn_lexicon:
    .incbin "lang/cmn/data/lexicon.bin"
ASM
$CC $AS -c "$GEN/cmn_lexicon.s" -o "$OBJ/core/cmn_lexicon.o"
ALL="$ALL $OBJ/core/cmn_lexicon.o"
for src in $(find lang/cmn/port -name '*.c' | sort); do
  obj=$(objname "$OBJ/core" "$src")
  $CC $CF -Isrc -Iinclude -Ilang/cmn/port -I"$GEN" -c "$src" -o "$obj"
  ALL="$ALL $obj"
done

# --- the engines of 1995 --------------------------------------------------------
# Each with every name of its own prefixed, and its data laid out under the prefix,
# exactly as harness/build.sh does it: they give the same names to the same jobs.
for l in spa:es:ES ita:it:IT deu:de:DE fra:fr:FR; do
  d=$(echo "$l" | cut -d: -f1); p=$(echo "$l" | cut -d: -f2); u=$(echo "$l" | cut -d: -f3)
  data=$(eval echo "\${TV_DLL_$u:-\${TV_DATA_$u:-lang/$d/data/engine.tvdata}}")
  if [ -z "$(find "lang/$d/engine" -name '*.c' 2>/dev/null)" ] || [ ! -f "$data" ]; then
    echo "no $d engine or no data at $data: the library will go without it" >&2
    continue
  fi
  mkdir -p "$OBJ/$p"
  $PYTHON tools/gen_rename.py "lang/$d/engine,lang/$d/port" "${p}_" "$GEN/${p}_rename.h"
  OBJS=""
  for src in $(find "lang/$d/engine" "lang/$d/port" -name '*.c' | sort); do
    obj=$(objname "$OBJ/$p" "$src")
    $CC $CF -I"lang/$d/engine" -Isrc -Iinclude -I"$GEN" -include "$GEN/${p}_rename.h" \
      -c "$src" -o "$obj"
    OBJS="$OBJS $obj"
  done
  $PYTHON tools/gen_data.py --prefix "${p}_" "$data" "lang/$d/engine,lang/$d/port" \
    "$GEN/tvdata_$p.s" $OBJS
  $CC $AS -c "$GEN/tvdata_$p.s" -o "$OBJ/$p/tvdata_$p.o"
  ALL="$ALL $OBJS $OBJ/$p/tvdata_$p.o"
done

# --- the library ------------------------------------------------------------------
# Everything but the command line's main.  The shared one exports the API and keeps
# the engines' own names, of which there are thousands, to itself.
LIB=$(echo "$ALL" | tr ' ' '\n' | grep -v '/src_port_main\.o$' | tr '\n' ' ')
rm -f "$OUT/libtvtts.a"
ar rcs "$OUT/libtvtts.a" $LIB
cat > "$GEN/tvtts.map" <<'MAP'
{ global: tvtts_*; local: *; };
MAP
$CC -shared -o "$OUT/libtvtts.so" -Wl,-soname,libtvtts.so \
  -Wl,--version-script,"$GEN/tvtts.map" -Wl,-z,noexecstack $LIB -lm
echo "built $OUT/libtvtts.so and $OUT/libtvtts.a"

$CC -o "$OUT/tv" "$OBJ/core/src_port_main.o" "$OUT/libtvtts.a" -lm
echo "built $OUT/tv"

$CC $CF -Iinclude -c tests/api_test.c -o "$OBJ/api_test.o"
$CC -o "$OUT/api_test" "$OBJ/api_test.o" "$OUT/libtvtts.a" -lm
echo "built $OUT/api_test"

# --- the Speech Dispatcher module ---------------------------------------------------
# Built against libspeechd_module, which is Speech Dispatcher's own module main loop
# and protocol, and linked with the library itself so that it is one file to install.
# platform/linux/speech-dispatcher/compat stands in for a header Speech Dispatcher does not install.
SPD_INC=${SPD_INC:-/usr/include/speech-dispatcher}
if [ -f "$SPD_INC/spd_module_main.h" ]; then
  $CC $CF -Wextra -Iinclude -I"$SPD_INC" -Iplatform/linux/speech-dispatcher/compat \
    -c platform/linux/speech-dispatcher/sd_opentv.c -o "$OBJ/sd_opentv.o"
  $CC -o "$OUT/sd_opentv" "$OBJ/sd_opentv.o" "$OUT/libtvtts.a" -lspeechd_module \
    -lpthread -lm
  echo "built $OUT/sd_opentv"
else
  echo "no $SPD_INC/spd_module_main.h: the Speech Dispatcher module is not built" >&2
  echo "  (sudo apt install libspeechd-dev, or set SPD_INC)" >&2
fi
