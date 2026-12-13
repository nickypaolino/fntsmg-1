#!/bin/sh
# The FM-1 engines -> lab/motores.wasm (Emscripten in Docker) and, with "pi32", a test build
# with the FM-1 toolchain to check the C fits on the device.
set -e
cd "$(dirname "$0")"
python3 tools/gen_tables.py
# Docker through colima only outside Linux x86-64 (on Linux, plain docker)
if [ "$(uname -s)" != Linux ] || [ "$(uname -m)" != x86_64 ]; then colima status >/dev/null 2>&1 || colima start; fi
docker run --rm -v "$PWD":/src -w /src emscripten/emsdk:4.0.10 \
    emcc -O2 -std=gnu99 -Wall -Isrc --no-entry -sSTANDALONE_WASM -sFILESYSTEM=0 -sINITIAL_MEMORY=8388608 \
    -o lab/motores.wasm src/lab_wasm.c src/fg_kick.c src/fg_snare.c src/fg_metal.c src/fg_perc.c src/fg_synth.c src/fg_mix.c src/fg_tables.c \
    src/fg_smp.c src/fg_samp.c src/fg_samples.c   # (the engines already play samples: without these it doesn't link)
cp lab/motores.wasm ../caja/motores.wasm
echo "wasm: lab/motores.wasm ($(wc -c < lab/motores.wasm | tr -d ' ') B)"
# sequencer and visuals: their own test wasm (test/seq_compare.mjs) and the screen bridge for the web
docker run --rm -v "$PWD":/src -w /src emscripten/emsdk:4.0.10 sh -c '
    emcc -O2 -std=gnu99 -Wall -Isrc --no-entry -sSTANDALONE_WASM -sFILESYSTEM=0 -o test/seq.wasm test/seq_wasm.c src/fg_seq.c src/fg_tables.c &&
    emcc -O2 -std=gnu99 -Wall -Isrc --no-entry -sSTANDALONE_WASM -sFILESYSTEM=0 -o test/vis.wasm test/vis_wasm.c src/fg_vis.c src/fg_tables.c'
echo "wasm: test/seq.wasm ($(wc -c < test/seq.wasm | tr -d ' ') B), test/vis.wasm ($(wc -c < test/vis.wasm | tr -d ' ') B)"
node test/seq_compare.mjs
if [ "$1" = pi32 ]; then
    TC=/Volumes/SSD-HUB/tools/_sdk/jieli/jieli-linux-toolchains-20260730.1
    docker run --rm --platform linux/amd64 -v "$PWD":/w -v "$TC":/opt/jieli:ro -w /w debian:bookworm-slim \
        sh tools/pi32.sh
fi
