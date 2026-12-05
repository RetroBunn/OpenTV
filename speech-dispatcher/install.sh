#!/bin/sh
# Install the Speech Dispatcher module that harness/build_linux.sh builds.
#
#   speech-dispatcher/install.sh            for you alone, in ~/.local/libexec
#   sudo speech-dispatcher/install.sh --system   for everyone on the machine
#   speech-dispatcher/install.sh --uninstall     (with --system, as root, likewise)
#
# Speech Dispatcher finds a module by its name, sd_<name>, in its own directory and in
# $XDG_DATA_HOME/../libexec/speech-dispatcher-modules, which is ~/.local/libexec/... for
# most people.  It looks when it starts, so one that is running is stopped here and
# starts again with the next thing that speaks.
set -e
cd "$(dirname "$0")/.."

system=0
remove=0
for a in "$@"; do
  case "$a" in
    --system) system=1 ;;
    --uninstall) remove=1 ;;
    *) echo "usage: $0 [--system] [--uninstall]" >&2; exit 2 ;;
  esac
done

if [ $system = 1 ]; then
  dir=$(pkg-config --variable=modulebindir speech-dispatcher 2>/dev/null || true)
  if [ -z "$dir" ]; then
    for d in /usr/lib/*/speech-dispatcher-modules /usr/libexec/speech-dispatcher-modules \
             /usr/lib/speech-dispatcher-modules; do
      if [ -d "$d" ]; then dir=$d; break; fi
    done
  fi
  if [ -z "$dir" ]; then
    echo "cannot tell where Speech Dispatcher keeps its modules" >&2
    exit 1
  fi
else
  data=${XDG_DATA_HOME:-$HOME/.local/share}
  dir=$data/../libexec/speech-dispatcher-modules
fi

if [ $remove = 1 ]; then
  rm -f "$dir/sd_opentv"
  echo "removed $dir/sd_opentv"
else
  if [ ! -x build/linux/sd_opentv ]; then
    echo "no build/linux/sd_opentv: run harness/build_linux.sh first" >&2
    exit 1
  fi
  mkdir -p "$dir"
  dir=$(cd "$dir" && pwd)
  install -m 755 build/linux/sd_opentv "$dir/sd_opentv"
  echo "installed $dir/sd_opentv"
fi

# A server that is running has its list of modules already.
if [ $system = 0 ] && pgrep -u "$(id -u)" -x speech-dispatcher >/dev/null 2>&1; then
  pkill -u "$(id -u)" -x speech-dispatcher || true
  echo "stopped Speech Dispatcher; it starts again when something speaks"
elif [ $system = 1 ]; then
  echo "Speech Dispatchers that are running see it when they start again"
fi
[ $remove = 1 ] || echo "try: spd-say -o opentv \"Hello\""
