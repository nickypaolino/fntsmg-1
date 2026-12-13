#!/bin/sh
# Compila Felucca (firmware + emulador web). Portable: override paths with env vars.
#   ./build.sh          firmware -> vendor/Felucca/build/felucca.fwsc
#   ./build.sh emu      + emulador -> vendor/Felucca/build/emu/
set -e
export JIELI_TOOLCHAIN="${JIELI_TOOLCHAIN:-$HOME/.jieli/toolchain}"
export AC79_SDK="${AC79_SDK:-$HOME/fw-AC79_AIoT_SDK}"
[ -n "$PYTHON" ] && export PYTHON
# Docker/colima is only needed off Linux x86-64
if [ "$(uname -s)" != Linux ] || [ "$(uname -m)" != x86_64 ]; then
    command -v colima >/dev/null 2>&1 && { colima status >/dev/null 2>&1 || colima start; }
fi
cd "$(dirname "$0")/vendor/Felucca"
./build.sh
if [ "$1" = emu ]; then
    docker run --rm -v "$PWD":/src -w /src emscripten/emsdk:4.0.10 sh web/emu/build.sh
fi
