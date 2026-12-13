#!/bin/sh
# The box's tests on the Mac (with ASan and UBSan): ./pruebas.sh [name ...]  (no names: the default list below)
set -e
cd "$(dirname "$0")"
M=../../motores/src
S="$M/fg_box.c $M/fg_box_draw.c $M/fg_font.c $M/fg_tables.c $M/fg_smp.c $M/fg_samp.c $M/fg_usr.c $M/fg_lang.c $M/fg_samples.c $M/fg_kick.c $M/fg_snare.c $M/fg_metal.c $M/fg_perc.c $M/fg_synth.c $M/fg_cand.c $M/fg_mix.c $M/fg_seq.c $M/fg_vis.c"
mkdir -p out
T=${*:-"fase1_test hold_test notas_test samp_test proto_test usr_test lang_test names_test v9_test"}
CF="-O1 -g -fsanitize=address,undefined -std=gnu99 -Wall -Wno-unused-parameter -I$M"
mkdir -p out/obj
# the engines and the box are the same for every test: compiled once (in parallel), then each test only links
for f in $S; do echo "$f"; done | xargs -P 8 -I{} sh -c 'cc '"$CF"' -c "{}" -o "out/obj/$(basename "{}" .c).o"'
O=$(for f in $S; do echo "out/obj/$(basename "$f" .c).o"; done)
for t in $T; do
    cc $CF -o "out/$t" "$t.c" $O -lm
    echo "== $t"
    if [ "$t" = v9_test ]; then "./out/$t" $(ls out/v7.bin out/v6.bin 2>/dev/null); else "./out/$t"; fi   # (v7/v6: mig8_test with -DVIEJO)
done
