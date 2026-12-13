#!/bin/sh
# BobOS (FNTSMG-1), the box firmware for the FM-1: Felucca (boot, USB, update, flash, display, keys) + fg_box.
#   ./build.sh          -> out/fntsmg-1.fwsc and the installer site in out/sitio
#   ./build.sh host     -> the box on the Mac (host/build.sh): captures and WAV
#   ./build.sh mt       -> out/fntsmg-1-8pistas.fwsc: USB audio with 8 channels (the 8 tracks before the mix), 44.1 kHz only
set -e
cd "$(dirname "$0")"
# Without the USB serial console: with it, macOS 13–15 doesn't pick up the audio input (Felucca #67; fntsmg-1 issue #2).
# To develop with firmware/tools/fm1.py: FELUCCA_CDC_DEFAULT=1 ./build.sh mt
: "${FELUCCA_CDC_DEFAULT:=0}"; export FELUCCA_CDC_DEFAULT
# Its own identity («FNTSMG» on a phone keypad), free on thefirmwarehub.com (2026-11-20).
# Up to 0.10.2 it was FM-1_900, Felucca's; since 0.10.3, this one.
FELUCCA_PRODUCT=FM-1_368764; export FELUCCA_PRODUCT
if [ "$1" = host ]; then exec host/build.sh; fi
HERE=$PWD
MOT=$HERE/../motores/src
FEL=$HERE/../vendor/Felucca
SRCS="fg_cand.c fg_cand_tab.c fg_tables.c fg_smp.c fg_samp.c fg_usr.c fg_lang.c fg_samples.c fg_kick.c fg_snare.c fg_metal.c fg_perc.c fg_synth.c fg_mix.c fg_seq.c fg_vis.c fg_font.c fg_box.c fg_box_draw.c"
mkdir -p out
rm -rf "$FEL/build/fg"; mkdir -p "$FEL/build/fg"
for f in $SRCS; do cp "$MOT/$f" "$FEL/build/fg/"; done
cp "$MOT"/fg_*.h "$FEL/build/fg/"
# 16 patterns (the project format saves them all)
echo "-DFG_DEVICE -DFG_SEQ_NP=16 ${FGX_CFLAGS}" > "$FEL/build/fg/cflags.txt"
if [ "$1" = mt ]; then
    FELUCCA_FG=1 FELUCCA_SLICE=0 FELUCCA_UAC_MT=1 ../build.sh
    cp "$FEL/build/felucca.fwsc" out/fntsmg-1-8pistas.fwsc
    shasum -a 256 out/fntsmg-1-8pistas.fwsc | tee out/fntsmg-1-8pistas.fwsc.sha256
    exit 0
fi
FELUCCA_FG=1 FELUCCA_SLICE=0 ../build.sh
cp "$FEL/build/felucca.fwsc" out/fntsmg-1.fwsc
shasum -a 256 out/fntsmg-1.fwsc | tee out/fntsmg-1.fwsc.sha256
rm -rf out/sitio
python3 "$FEL/web/make_site.py" out/fntsmg-1.fwsc FNTSMG-1-0.6 out/sitio >/dev/null
