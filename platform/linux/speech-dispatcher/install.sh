#!/bin/sh
# Install the Speech Dispatcher module that harness/build_linux.sh builds.
#
#   sh platform/linux/speech-dispatcher/install.sh                for you alone, in ~/.local/libexec
#   sudo sh platform/linux/speech-dispatcher/install.sh           for everyone on the machine
#   sh platform/linux/speech-dispatcher/install.sh --uninstall    and with sudo, likewise
#
# Speech Dispatcher finds a module by its name, sd_<name>, in its own directory and in
# $XDG_DATA_HOME/../libexec/speech-dispatcher-modules, which is ~/.local/libexec/... for
# most people.  Run as root, this puts it in the first, and otherwise in the second.
# Speech Dispatcher looks when it starts, so the one that is running for whoever ran
# this is stopped, and starts again with the next thing that speaks.
set -e
cd "$(dirname "$0")/../../.."

remove=0
for a in "$@"; do
  case "$a" in
    --uninstall) remove=1 ;;
    *) echo "usage: $0 [--uninstall]   (with sudo, for everyone)" >&2; exit 2 ;;
  esac
done

if [ "$(id -u)" = 0 ]; then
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
  # the server of whoever ran sudo, if anybody did
  owner=${SUDO_USER:-}
else
  data=${XDG_DATA_HOME:-$HOME/.local/share}
  dir=$data/../libexec/speech-dispatcher-modules
  owner=$(id -un)
fi

if [ -d "$dir" ]; then
  dir=$(cd "$dir" && pwd)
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
if [ -n "$owner" ] && pgrep -u "$owner" -x speech-dispatcher >/dev/null 2>&1; then
  pkill -u "$owner" -x speech-dispatcher || true
  echo "stopped Speech Dispatcher for $owner; it starts again when something speaks"
fi
if [ "$(id -u)" = 0 ]; then
  echo "other users' Speech Dispatchers see the change when they start again"
fi
[ $remove = 1 ] || echo "try: spd-say -o opentv \"Hello\""
