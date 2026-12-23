#!/bin/sh
# *******************************************************************************************
#
#       Run aquarius on the PC, with source/runtime/storage as its storage (SD card).
#
#       It is run in that directory, so file names are in it, and can have directories in
#       them ; a full path on the PC also works. Options are passed on, e.g.
#
#           run/aquarius.sh -type 'cd "games"\n'
#           run/aquarius.sh --help
#
#       The emulator itself is build/aquarius (make emulator in source/aquarius, or make
#       emulators at the top) ; it can be run in any directory, which is then its storage,
#       or given one : build/aquarius -storage <dir> ...
#
# *******************************************************************************************

ROOT=$(cd "$(dirname "$0")/.." && pwd)
[ -x "$ROOT/build/aquarius" ] || make -C "$ROOT/source/aquarius" emulator || exit 1
mkdir -p "$ROOT/source/runtime/storage"
cd "$ROOT/source/runtime/storage" || exit 1
exec "$ROOT/build/aquarius" "$@"
