#!/usr/bin/env python3
"""Los presets de fábrica de FNTSMG-1: 20 por motor. Aquí se escriben los 7 primeros valores de cada uno (las perillas);
el 8.o, el NIVEL, lo pone este script: toca cada preset en la Mac (tools/presets_oir.c), mide qué tan fuerte suena y lo
iguala a la sonoridad (ponderación K, como LUFS) de su pista: entre presets y entre motores de la misma pista, así
cambiar de preset o de motor no brinca de volumen. También mueve el NIVEL del INICIAL de cada motor (su DEF en src/;
con --sin-inicial no los toca). Avisa si alguno queda mudo, no se apaga o
suena casi igual a otro. Escribe src/fg_presets.h (lo incluye fg_box.c).
  python3 tools/presets.py            (desde motores/)
  python3 tools/presets.py --wav DIR  (deja el .wav de cada preset ahí; si no, en la carpeta del oído)"""
import pathlib, subprocess, sys, math

HERE = pathlib.Path(__file__).resolve().parent.parent
import os, tempfile
BIN = pathlib.Path(os.environ.get("FG_PRESETS_BIN") or pathlib.Path(tempfile.gettempdir()) / "fntsmg_presets" / "presets_oir")   # (el binario del oído: se compila solo)


def n(midi):          # NOTA de los sintes: nota = 24 + p * 61 / 128
    return next(p for p in range(128) if 24 + p * 61 // 128 >= midi)


def sel(k, total):    # el valor que elige la opción k de total (MUESTRA, TIPO, RAZÓN, TIEMPO)
    return min(127, (k * 128 + 64) // total)


KICK = lambda k: sel(k, 10)     # TECHNO 808-LARGO ROTO SUB-DUB CINTA SECO 808-PACK13 PACK13 PACK14 PACK22
TEX = lambda k: sel(k, 11)      # CORO CAMPANAS CINTA VIDRIO MAR-GRAVE METAL-ARCO HIELO TEXTURE-PAD PAD23 PAD25 PAD4
AC = lambda k: sel(k, 9)        # m7 m9 menor mayor sus4 quintas cuartas dim m11
DB = lambda k: sel(k, 8)        # m m7 5+m7 mayor 4+m7 5+9 m+10 sus4
TIEMPO = lambda k: sel(k, 4)    # 1/8 1/8. 1/4 3/8
CA = lambda k: sel(k, 3)        # CUATRO, ALGORITMO: dos pares, cadena, tres a uno
CR = lambda k: sel(k, 8)        # CUATRO, RAZÓN: .5 1 1.5 2 3 4 5 7
PR_ = lambda k: sel(k, 8)       # PLIEGUE, RAZÓN: .25 .5 1 1.5 2 3 4 7
TW = lambda k: (k * 127 + 14) // 15   # TABLA, POSICIÓN: la onda k (0 seno, 1 triángulo, 2 sierra, 3 cuadrada, 4-5 pulsos, 6-7 sync, 8 órgano,
                                      #   9 campana, 10-11 formantes, 12 metal, 13 ruidosa, 14 sierra-cuadrada, 15 digital)
FS = lambda k: sel(k, 3)        # FASE, FORMA: sierra, cuadrada, resonante
EV = lambda k: ((k - 1) * 127 + 4) // 5   # ENJAMBRE, VOCES: k voces

# (pista o motor, clave en el .h, tipo de motor para el oído, modelo, ¿acorde al oírlo?, [(nombre, [7 valores])])
MOTORES = [
    ("PR_BARRIDO", "K", 0, 0, [
        ("909", [62, 55, 40, 15, 0, 85, 70]), ("808", [51, 40, 100, 0, 10, 20, 30]), ("DRIVEN\3b", [55, 65, 50, 20, 95, 40, 60]),
        ("HARD", [66, 90, 30, 70, 20, 100, 100]), ("SUB", [43, 25, 85, 0, 0, 10, 25]), ("BOOM", [20, 30, 120, 0, 30, 10, 60]),
        ("DEEP", [8, 35, 95, 0, 15, 10, 25]), ("TECHNO", [50, 70, 45, 15, 60, 75, 70]), ("HOUSE", [56, 60, 50, 10, 30, 60, 60]),
        ("GABBER", [60, 95, 40, 90, 127, 110, 110]), ("DEMBOW", [50, 55, 55, 20, 50, 55, 80]), ("TRAP", [38, 30, 120, 5, 40, 20, 40]),
        ("RUMBLE", [45, 45, 110, 30, 80, 30, 50]), ("MINIMAL", [64, 70, 22, 0, 10, 40, 30]), ("CLICK", [75, 100, 15, 0, 0, 127, 20]),
        ("BREAKS", [58, 65, 35, 25, 45, 90, 70]), ("DISTORTION", [52, 60, 60, 60, 110, 70, 90]), ("LO-FI", [44, 30, 60, 60, 90, 0, 40]),
        ("FAR\3b", [40, 30, 70, 0, 5, 0, 10]), ("PUNCH\3b", [68, 90, 20, 5, 30, 100, 127])]),
    ("PR_MEMB", "K", 1, 0, [
        ("LOW TOM", [68, 60, 70, 40, 60, 0, 30]), ("TIMBALE", [97, 80, 55, 85, 90, 0, 40]), ("SKIN", [44, 40, 90, 20, 40, 30, 50]),
        ("TAMBORA", [56, 70, 45, 60, 100, 10, 80]), ("CONGA", [80, 50, 40, 60, 70, 0, 30]), ("LOW", [6, 40, 85, 30, 50, 40, 40]),
        ("HIGH TOM", [100, 60, 55, 40, 60, 10, 30]), ("MID TOM", [84, 60, 62, 40, 60, 10, 30]), ("SURDO", [20, 30, 100, 30, 40, 20, 40]),
        ("LEGUERO", [30, 45, 80, 50, 70, 30, 50]), ("CAJON", [50, 70, 35, 70, 90, 20, 60]), ("DJEMBE", [70, 50, 40, 80, 110, 10, 40]),
        ("BOMB", [60, 60, 50, 55, 90, 30, 60]), ("TOM TECHNO", [72, 90, 45, 20, 40, 50, 50]), ("ELECTRO", [64, 110, 40, 10, 30, 70, 40]),
        ("LOOSE SKIN", [40, 10, 90, 30, 30, 10, 20]), ("CUMBIA", [58, 55, 45, 60, 80, 20, 50]), ("HIT", [50, 80, 25, 90, 127, 40, 80]),
        ("BOOM BAP", [45, 50, 55, 40, 80, 60, 90]), ("DRIVEN\3b", [44, 60, 70, 40, 60, 100, 90])]),
    ("PR_KMUESTRA", "K", 2, 0, [
        ("TECHNO", [64, KICK(0), 127, 127, 20, 0, 40]), ("808 LONG", [64, KICK(1), 127, 127, 10, 0, 30]), ("BROKEN", [64, KICK(2), 127, 127, 30, 0, 50]),
        ("SUB DUB", [64, KICK(3), 127, 127, 10, 0, 30]), ("TAPE", [64, KICK(4), 127, 127, 30, 0, 40]), ("DRY\3b", [64, KICK(5), 127, 127, 20, 0, 40]),
        ("808 PACK", [64, KICK(6), 127, 127, 20, 0, 40]), ("PACK 13", [64, KICK(7), 127, 127, 20, 0, 40]), ("PACK 14", [64, KICK(8), 127, 127, 20, 0, 40]),
        ("PACK 22", [64, KICK(9), 127, 127, 20, 0, 40]), ("808 LOW", [52, KICK(1), 127, 110, 30, 0, 40]), ("HARD TECHNO", [66, KICK(0), 70, 127, 90, 0, 100]),
        ("SHORT SUB", [64, KICK(3), 50, 127, 40, 0, 60]), ("DRY HIGH", [76, KICK(5), 60, 127, 40, 0, 70]), ("DARK\3c", [60, KICK(7), 110, 40, 30, 0, 40]),
        ("NO HIT", [64, KICK(0), 127, 100, 10, 60, 20]), ("BROKEN DRIVE", [62, KICK(2), 100, 127, 120, 0, 90]), ("TRAP", [56, KICK(6), 127, 127, 60, 0, 60]),
        ("LO-FI", [58, KICK(9), 90, 50, 70, 0, 60]), ("PUNCH\3b", [64, KICK(8), 80, 127, 60, 0, 127])]),
    ("PR_CAJA", "S", 0, 0, [   # TONO (120..400 Hz) CUERPO RUIDO CAÍDA | BRILLO CHASQUIDO (>90 = aro) PEGADA
        ("909", [50, 80, 90, 50, 70, 60, 80]), ("808", [70, 100, 60, 40, 50, 30, 50]), ("ELECTRO", [30, 100, 110, 45, 110, 85, 110]),
        ("TECHNO", [40, 70, 110, 45, 100, 70, 90]), ("HOUSE", [55, 60, 90, 60, 80, 50, 60]), ("BREAK", [35, 100, 100, 65, 60, 80, 110]),
        ("TRAP", [60, 80, 80, 35, 85, 70, 90]), ("DEMBOW", [70, 70, 95, 30, 70, 85, 110]), ("FAT", [20, 127, 100, 70, 50, 60, 127]),
        ("PICCOLO", [110, 60, 90, 40, 110, 90, 70]), ("LO-FI", [35, 90, 70, 60, 20, 30, 80]), ("INDUSTRIAL", [30, 100, 127, 70, 110, 100, 127]),
        ("RIMSHOT", [80, 50, 30, 20, 90, 120, 60]), ("CROSS", [95, 20, 10, 15, 100, 127, 40]), ("LONG\3b", [40, 80, 100, 110, 80, 60, 70]),
        ("SHORT\3b", [50, 80, 90, 20, 80, 70, 80]), ("SOFT", [45, 60, 60, 50, 40, 20, 20]), ("DUB", [30, 90, 80, 90, 40, 40, 60]),
        ("NOISE", [50, 30, 127, 70, 127, 60, 60]), ("SNARE TOM", [25, 127, 30, 50, 40, 40, 90])]),
    ("PR_SMUESTRA", "S", 2, 0, None),   # se arma solo con las cajas del banco (firmware/samples/banco.json): ver cajas_muestra()
    ("PR_APLAUSO", "S", 1, 0, [
        ("808", [45, 80, 40, 55, 20, 40, 30]), ("909", [60, 60, 30, 40, 10, 70, 60]), ("DRY\3b", [70, 30, 20, 15, 0, 60, 50]),
        ("HALL", [50, 90, 60, 70, 100, 40, 30]), ("SNAP", [110, 0, 0, 10, 0, 100, 70]), ("FAR\3b", [40, 90, 70, 60, 120, 30, 20]),
        ("MANY HANDS", [50, 127, 90, 60, 50, 50, 40]), ("ONE HAND", [60, 0, 0, 30, 0, 60, 60]), ("REGGAETON", [52, 90, 50, 30, 20, 55, 90]),
        ("GARAGE", [70, 50, 30, 55, 60, 80, 50]), ("LENGTH", [50, 80, 60, 100, 60, 50, 40]), ("DARK\3c", [30, 70, 45, 50, 40, 20, 40]),
        ("BRIGHT\3b", [100, 40, 20, 25, 10, 127, 40]), ("BROKEN", [60, 90, 127, 40, 20, 60, 80]), ("CHURCH", [35, 100, 80, 90, 127, 20, 20]),
        ("TRAP", [62, 40, 15, 20, 5, 80, 110]), ("SPACE", [70, 40, 50, 20, 110, 90, 20]), ("PAPER", [100, 30, 20, 15, 0, 127, 30]),
        ("DUB", [40, 60, 50, 70, 90, 30, 40]), ("SOFT", [50, 50, 40, 40, 30, 40, 10])]),
    ("PR_GRANIZO", "M", 0, 0, [
        ("CLOSED", [90, 15, 90, 30, 0, 30, 30]), ("OPEN", [100, 80, 85, 40, 0, 30, 40]), ("SHAKER", [85, 35, 75, 25, 70, 25, 90]),
        ("RAIN", [45, 60, 50, 90, 40, 100, 20]), ("WHISTLE\3b", [110, 40, 100, 120, 10, 60, 50]), ("TICK", [120, 5, 110, 20, 0, 50, 10]),
        ("808", [95, 20, 95, 50, 0, 20, 40]), ("909 OPEN", [105, 90, 90, 30, 0, 30, 50]), ("VERY SHORT", [110, 5, 100, 30, 0, 40, 30]),
        ("MARACA", [70, 25, 55, 30, 110, 40, 90]), ("SAND", [60, 50, 60, 20, 60, 80, 20]), ("SPARKS", [30, 40, 90, 60, 30, 110, 20]),
        ("STEAM", [120, 110, 80, 20, 0, 10, 20]), ("METALLIC", [100, 30, 100, 110, 0, 40, 40]), ("SANDPAPER", [90, 40, 50, 60, 40, 70, 30]),
        ("FIRE", [40, 80, 60, 40, 20, 120, 20]), ("GUIRO", [75, 40, 60, 50, 100, 60, 90]), ("DARK\3c", [90, 30, 40, 40, 0, 30, 40]),
        ("LENGTH", [100, 127, 85, 40, 0, 30, 30]), ("RESO", [85, 40, 70, 127, 0, 30, 40])]),
    ("PR_PLACA", "M", 1, 0, [
        ("RIDE", [70, 90, 127, 100, 60, 30, 10]), ("BELL", [80, 85, 64, 70, 80, 10, 0]), ("GONG", [20, 120, 0, 60, 40, 60, 20]),
        ("COWBELL", [60, 35, 70, 50, 100, 20, 60]), ("CHINA", [50, 110, 20, 90, 90, 60, 40]), ("CRASH", [60, 110, 120, 110, 90, 50, 30]),
        ("SPLASH", [80, 60, 115, 110, 80, 40, 30]), ("TRIANGLE", [110, 90, 70, 120, 40, 0, 10]), ("AGOGO", [90, 40, 64, 80, 90, 10, 50]),
        ("SMALL BELL", [120, 70, 64, 110, 50, 0, 0]), ("SMALL GONG", [45, 90, 10, 60, 60, 40, 20]), ("TAM-TAM", [15, 127, 5, 50, 80, 80, 20]),
        ("IRON\3b", [40, 50, 40, 60, 110, 60, 60]), ("BIG BELL", [40, 110, 60, 50, 70, 20, 10]), ("DARK RIDE", [55, 95, 120, 60, 50, 30, 10]),
        ("808 CYMBAL", [75, 80, 127, 90, 40, 20, 20]), ("VIBRAPHONE", [70, 100, 50, 80, 30, 90, 0]), ("SHEET", [50, 60, 90, 90, 100, 70, 70]),
        ("DUB BELL", [65, 100, 64, 70, 60, 40, 0]), ("COWBELL", [70, 25, 75, 60, 110, 30, 70])]),
    ("PR_GOTA", "P", 0, 0, [
        ("WATER", [80, 110, 80, 50, 0, 40, 10]), ("CONGA", [45, 30, 50, 70, 0, 20, 50]), ("CLAVE", [110, 64, 90, 120, 0, 90, 40]),
        ("BALL\3b", [60, 20, 60, 60, 110, 50, 20]), ("TABLE", [55, 10, 100, 80, 30, 30, 60]), ("BUBBLE", [70, 120, 60, 40, 90, 30, 20]),
        ("BONGO", [85, 30, 50, 80, 0, 20, 50]), ("TIMBALE", [75, 25, 60, 90, 0, 70, 50]), ("WOOD", [90, 64, 40, 100, 0, 50, 40]),
        ("WOODBLOCK", [100, 64, 70, 120, 0, 55, 30]), ("RUBBER TOM", [50, 20, 60, 60, 0, 10, 60]), ("CRICKET", [120, 110, 90, 110, 60, 90, 20]),
        ("ZAP", [70, 127, 30, 90, 0, 30, 30]), ("MARBLES", [110, 80, 70, 100, 120, 100, 20]), ("KEY", [95, 64, 90, 110, 0, 110, 30]),
        ("BALL", [40, 30, 40, 50, 110, 10, 40]), ("LASER", [80, 127, 100, 127, 0, 80, 10]), ("WATER DRUM", [55, 100, 80, 40, 30, 20, 40]),
        ("SNAP", [127, 64, 20, 127, 0, 60, 40]), ("DRIP", [85, 115, 70, 60, 80, 30, 10])]),
    ("PR_CHATARRA", "P", 1, 0, [
        ("IRON", [30, 90, 80, 60, 80, 40, 40]), ("TUBE", [50, 30, 30, 70, 30, 10, 10]), ("NOISE", [60, 127, 100, 30, 127, 90, 100]),
        ("CAN", [80, 60, 110, 20, 60, 60, 30]), ("MACHINE", [40, 80, 90, 40, 100, 70, 80]), ("ENGINE", [20, 70, 60, 80, 80, 60, 60]),
        ("SHORT\3c", [60, 60, 60, 10, 60, 40, 40]), ("GLITCH", [80, 100, 40, 20, 60, 110, 30]), ("BITS", [50, 40, 40, 30, 40, 127, 20]),
        ("PIPE", [35, 20, 110, 60, 30, 10, 10]), ("SPRING", [45, 50, 127, 70, 20, 20, 20]), ("SAW", [70, 110, 80, 40, 100, 70, 80]),
        ("STATIC", [90, 80, 20, 30, 40, 60, 127]), ("PISTON", [25, 40, 50, 20, 90, 40, 50]), ("DIGITAL", [65, 90, 30, 40, 20, 100, 0]),
        ("CHAIN", [55, 70, 90, 50, 70, 50, 60]), ("THUNDER", [10, 90, 40, 120, 110, 30, 90]), ("CRUSH", [75, 50, 60, 15, 110, 80, 70]),
        ("ALARM", [100, 30, 100, 60, 50, 20, 10]), ("GEAR", [40, 60, 70, 25, 60, 70, 50])]),
    # ---- sintes: NOTA primero ----
    ("PR_SH", "Y", 0, 0, [   # NOTA ONDA SUB CORTE | RESO ENV FORMA  (ONDA 0 sierra · 42 cuadrada · 84 pulso 12 % · >84 PWM; SUB >95 = −2 oct; FORMA pluck/bajo/lead/pad cada 32)
        ("BASS 101", [n(36), 42, 80, 30, 45, 85, 36]), ("ELECTRO", [n(36), 5, 60, 25, 70, 95, 12]), ("ACID 101", [n(36), 0, 0, 20, 100, 100, 40]),
        ("SUB BASS\3b", [n(36), 42, 115, 20, 10, 30, 55]), ("PWM LEAD", [n(60), 110, 0, 70, 40, 40, 75]), ("BLEEP", [n(72), 42, 0, 95, 20, 0, 6]),
        ("ZAP", [n(48), 0, 0, 10, 110, 127, 14]), ("STAB", [n(48), 0, 30, 45, 60, 90, 18]), ("PLUCK IDM", [n(60), 75, 0, 40, 70, 80, 10]),
        ("BOC", [n(60), 25, 40, 40, 15, 20, 90]), ("PAD 101", [n(48), 100, 50, 50, 20, 30, 108]), ("SWEEP", [n(48), 0, 30, 15, 80, 110, 120]),
        ("RESO BASS", [n(36), 60, 70, 30, 90, 70, 40]), ("DETROIT", [n(60), 0, 0, 60, 50, 50, 70]), ("MIAMI", [n(36), 42, 127, 35, 30, 60, 28]),
        ("ARPEGGIO", [n(60), 20, 20, 55, 45, 75, 16]), ("WHISTLE", [n(72), 42, 0, 20, 127, 40, 70]), ("ORGAN", [n(48), 42, 90, 80, 0, 0, 95]),
        ("RUBBER", [n(41), 110, 50, 40, 35, 70, 58]), ("LASER", [n(84), 0, 0, 5, 120, 127, 24])]),
    ("PR_ACIDO", "Y", 1, 0, [
        ("303", [20, 30, 100, 90, 40, 0, 30]), ("SQUARE", [20, 40, 90, 80, 50, 40, 25]), ("SYNC", [25, 50, 80, 70, 60, 110, 10]),
        ("BASS", [12, 20, 40, 40, 70, 0, 0]), ("SCREECH", [30, 60, 127, 110, 30, 20, 50]), ("LIQUID", [22, 50, 110, 60, 90, 10, 90]),
        ("SQUELCH", [20, 25, 120, 110, 30, 10, 40]), ("SOFT", [20, 50, 60, 40, 60, 0, 30]), ("DEEP", [8, 20, 90, 60, 40, 0, 20]),
        ("BROKEN", [22, 40, 110, 100, 40, 100, 30]), ("RUBBER", [20, 30, 80, 70, 90, 20, 60]), ("PIU", [30, 10, 127, 127, 20, 0, 0]),
        ("SUB BASS", [6, 40, 30, 20, 80, 0, 10]), ("ACID HOUSE", [24, 35, 105, 95, 50, 30, 50]), ("DISTORTION", [18, 45, 100, 80, 50, 127, 30]),
        ("CLOSED", [20, 15, 90, 30, 30, 10, 40]), ("OPEN", [20, 90, 70, 30, 90, 10, 30]), ("LENGTH", [20, 30, 100, 90, 127, 20, 60]),
        ("ELECTRO", [26, 60, 60, 60, 40, 60, 0]), ("GLIDE", [26, 55, 110, 70, 60, 0, 120])]),
    ("PR_FM", "Y", 2, 0, [
        ("FM BASS", [20, 20, 50, 30, 80, 50, 40]), ("METAL", [45, 100, 90, 60, 60, 40, 50]), ("NOISE", [35, 85, 127, 127, 40, 30, 100]),
        ("BELL", [60, 35, 60, 10, 30, 90, 10]), ("KICK\3b", [10, 20, 70, 40, 127, 40, 80]), ("PIANO E", [50, 30, 40, 10, 30, 90, 0]),
        ("DX BASS", [18, sel(1, 9), 70, 20, 60, 50, 20]), ("FM HIT", [25, sel(3, 9), 90, 40, 100, 30, 60]), ("MARIMBA", [55, sel(6, 9), 50, 0, 40, 50, 0]),
        ("TUBULAR", [60, sel(5, 9), 60, 10, 20, 110, 0]), ("FM ORGAN", [45, sel(1, 9), 40, 10, 0, 127, 0]), ("DIRTY BASS", [15, sel(0, 9), 80, 60, 70, 60, 90]),
        ("LASER", [40, sel(7, 9), 127, 30, 127, 30, 30]), ("GONG FM", [30, sel(4, 9), 90, 40, 40, 120, 20]), ("PLUCK", [50, sel(3, 9), 60, 20, 40, 30, 0]),
        ("TECHNO STAB", [35, sel(2, 9), 90, 80, 70, 40, 60]), ("RESO", [30, sel(1, 9), 100, 100, 40, 60, 40]), ("SMALL BELL", [75, sel(8, 9), 40, 0, 20, 70, 0]),
        ("DIGITAL", [40, sel(7, 9), 110, 90, 60, 50, 100]), ("SUB HIT", [8, sel(1, 9), 40, 0, 127, 40, 30])]),
    ("PR_CUERDAS", "Y", 3, 1, [
        ("SOLINA", [40, 70, 60, 90, 60, 90, 20]), ("NIGHT", [35, 40, 40, 60, 90, 110, 60]), ("BRIGHT\3b", [52, 90, 100, 100, 30, 70, 0]),
        ("SUB PAD", [28, 30, 30, 40, 70, 100, 127]), ("SLOW", [45, 60, 70, 80, 127, 127, 30]), ("STAB", [45, 80, 90, 50, 0, 30, 40]),
        ("OMNI", [45, 80, 70, 110, 60, 90, 20]), ("TAPE", [40, 110, 40, 80, 70, 100, 30]), ("CRYSTAL", [55, 30, 110, 60, 80, 110, 0]),
        ("LOW", [25, 50, 40, 60, 70, 100, 100]), ("WIDTH", [45, 100, 80, 127, 60, 100, 40]), ("SOFT", [45, 40, 30, 50, 90, 110, 20]),
        ("ORGAN", [45, 10, 60, 30, 10, 40, 60]), ("PULSE", [52, 40, 110, 20, 0, 10, 0]), ("DETUNED", [35, 127, 45, 60, 40, 70, 50]),
        ("DAWN", [50, 60, 80, 90, 127, 127, 20]), ("EIGHTIES", [48, 70, 90, 100, 40, 80, 40]), ("DARK\3b", [35, 60, 20, 70, 80, 110, 60]),
        ("NO CHORUS", [45, 50, 60, 0, 60, 80, 30]), ("SLOW SHIMMER", [55, 80, 127, 110, 110, 127, 0])]),
    ("PR_TEXTURA", "Y", 4, 1, [
        ("CHORUS", [n(60), TEX(0), 0, 30, 90, 50, 90]), ("BELLS", [n(60), TEX(1), 0, 20, 100, 60, 100]), ("TAPE", [n(60), TEX(2), 0, 50, 70, 30, 80]),
        ("GLASS", [n(60), TEX(3), 0, 30, 110, 50, 90]), ("DEEP SEA", [n(60), TEX(4), 0, 60, 60, 40, 110]), ("BOWED METAL", [n(60), TEX(5), 0, 40, 90, 50, 90]),
        ("ICE", [n(60), TEX(6), 0, 30, 110, 70, 100]), ("WARM PAD", [n(60), TEX(7), 0, 30, 80, 40, 90]), ("AIR PAD", [n(60), TEX(8), 0, 30, 100, 50, 90]),
        ("MAJOR PAD", [n(60), TEX(9), 0, 30, 90, 50, 90]), ("LOW PAD", [n(60), TEX(10), 0, 30, 90, 40, 100]), ("FAR CHOIR", [n(60), TEX(0), 60, 60, 50, 110, 120]),
        ("LOW BELL", [n(48), TEX(1), 30, 30, 80, 80, 110]), ("BROKEN TAPE", [n(60), TEX(2), 90, 127, 60, 20, 60]), ("HIGH GLASS", [n(72), TEX(3), 40, 20, 127, 60, 90]),
        ("SWELL", [n(60), TEX(4), 50, 110, 80, 70, 127]), ("DARK ICE", [n(60), TEX(6), 70, 40, 55, 90, 110]), ("LOW METAL", [n(48), TEX(5), 40, 50, 70, 60, 110]),
        ("FOG", [n(60), TEX(8), 90, 80, 60, 127, 127]), ("SUBMARINE", [n(48), TEX(10), 60, 70, 40, 60, 120])]),
    ("PR_DRON", "Y", 5, 1, [
        ("DRONE", [40, 50, 30, 40, 60, 60, 30]), ("ORGAN", [45, 10, 20, 10, 70, 30, 20]), ("CHURCH", [45, 15, 15, 15, 70, 60, 0]),
        ("TAMBURA", [35, 30, 40, 60, 80, 40, 20]), ("SAWS", [30, 70, 0, 40, 110, 100, 60]), ("PULSE", [40, 40, 110, 40, 60, 40, 30]),
        ("SLOW PULSE", [35, 90, 30, 40, 50, 60, 20]), ("FAST PULSE", [35, 127, 40, 30, 60, 50, 30]), ("LOW", [20, 50, 30, 40, 40, 60, 40]),
        ("UNDERGROUND", [10, 40, 60, 60, 30, 40, 60]), ("DRIVEN\3b", [35, 60, 40, 40, 80, 60, 120]), ("FACTORY", [30, 80, 90, 90, 70, 30, 100]),
        ("FOG", [45, 40, 20, 110, 30, 90, 10]), ("DRIFT", [35, 20, 80, 127, 50, 70, 20]), ("GLASS", [60, 30, 100, 60, 110, 60, 10]),
        ("HARMONIUM", [45, 20, 50, 20, 80, 20, 30]), ("ENGINE", [25, 110, 80, 20, 60, 20, 90]), ("CHORUS", [50, 40, 20, 50, 70, 127, 10]),
        ("ROUGH", [35, 70, 64, 30, 127, 40, 80]), ("STILL\3b", [40, 0, 30, 0, 50, 50, 0])]),
    ("PR_DUB", "Y", 6, 0, [
        ("DUB", [45, DB(0), 60, 50, 70, TIEMPO(1), 40]), ("DUB CHORD", [48, DB(1), 75, 30, 80, TIEMPO(1), 50]), ("CHANNEL", [40, DB(2), 30, 60, 100, TIEMPO(2), 80]),
        ("DRY STAB", [45, DB(1), 70, 35, 0, TIEMPO(1), 0]), ("LONG ECHO", [45, DB(0), 55, 50, 120, TIEMPO(2), 50]), ("FIFTHS", [40, DB(2), 60, 40, 80, TIEMPO(0), 40]),
        ("MAJOR", [52, DB(3), 90, 25, 60, TIEMPO(0), 20]), ("FOURTHS", [45, DB(4), 50, 40, 80, TIEMPO(2), 40]), ("OPEN", [45, DB(5), 80, 50, 70, TIEMPO(1), 30]),
        ("DARK\3c", [40, DB(1), 25, 60, 90, TIEMPO(1), 70]), ("DIRTY TAPE", [45, DB(0), 50, 50, 90, TIEMPO(1), 127]), ("THREE EIGHTHS", [45, DB(1), 60, 40, 90, TIEMPO(3), 50]),
        ("SHORT\3c", [45, DB(0), 60, 10, 60, TIEMPO(0), 30]), ("LOW", [30, DB(1), 40, 60, 80, TIEMPO(2), 50]), ("BRIGHT\3b", [55, DB(2), 110, 40, 70, TIEMPO(1), 20]),
        ("PING", [60, DB(7), 90, 15, 100, TIEMPO(0), 30]), ("MINOR 10", [42, DB(6), 50, 55, 100, TIEMPO(3), 60]), ("NIGHT", [38, DB(1), 35, 80, 110, TIEMPO(2), 80]),
        ("CLEAN", [45, DB(1), 95, 25, 60, TIEMPO(0), 0]), ("SUS", [40, DB(7), 40, 70, 90, TIEMPO(2), 70])]),
    ("PR_RESON", "Y", 7, 0, [
        ("RESONATOR", [52, 40, 80, 30, 70, 20, 30]), ("STRING", [45, 0, 70, 0, 60, 10, 0]), ("BAR", [60, 43, 60, 0, 70, 0, 0]),
        ("BELL", [60, 85, 100, 0, 80, 10, 10]), ("GLASS", [70, 127, 90, 0, 110, 10, 0]), ("BOW", [45, 0, 90, 100, 60, 40, 20]),
        ("BOWED BAR", [50, 43, 90, 90, 70, 40, 20]), ("STRING DRONE", [40, 10, 110, 80, 50, 100, 30]), ("SYMPATHY", [50, 20, 100, 40, 60, 127, 20]),
        ("MARIMBA", [55, 40, 30, 0, 60, 0, 0]), ("GONG", [30, 100, 127, 20, 50, 30, 40]), ("KALIMBA", [65, 55, 40, 0, 90, 0, 0]),
        ("CARILLON", [75, 110, 90, 30, 120, 20, 60]), ("TUBE", [40, 64, 90, 40, 40, 30, 10]), ("BOWED METAL", [45, 100, 100, 110, 90, 50, 40]),
        ("CRYSTAL", [80, 120, 110, 10, 127, 40, 10]), ("LOW", [25, 20, 110, 40, 40, 60, 20]), ("DRUM", [35, 70, 20, 0, 30, 0, 0]),
        ("DRIFT", [50, 85, 110, 60, 70, 60, 127]), ("COPA", [70, 127, 127, 70, 100, 80, 30])]),
    # ---- los motores nuevos de la 0.10 (fg_cand.c; C = percusión, Z = sinte; el número es su FGC_*) ----
    ("PR_IMPACTO", "C", 0, 0, [
        ("909", [55, 60, 40, 60, 60, 40, 10]), ("808", [35, 40, 70, 20, 100, 20, 0]), ("TECHNO", [45, 75, 45, 70, 70, 70, 25]),
        ("HARD", [50, 90, 30, 100, 55, 100, 40]), ("SUB", [20, 30, 80, 10, 105, 10, 0]), ("RUMBLE", [30, 60, 60, 40, 110, 90, 60]),
        ("GABBER", [60, 110, 30, 110, 60, 127, 90]), ("HOUSE", [50, 55, 50, 50, 65, 40, 15]), ("MINIMAL", [62, 70, 25, 80, 35, 30, 0]),
        ("DEEP", [28, 45, 65, 30, 95, 25, 10]), ("ELECTRO", [52, 90, 35, 90, 50, 50, 30]), ("BREAKS", [56, 65, 35, 70, 45, 60, 20]),
        ("TRAP", [25, 35, 90, 30, 120, 40, 10]), ("LO-FI", [40, 50, 55, 40, 70, 90, 70]), ("CLICK", [72, 100, 20, 127, 30, 40, 0]),
        ("PUNCH\3b", [58, 85, 30, 90, 50, 80, 20]), ("INDUSTRIAL", [45, 100, 40, 110, 70, 120, 110]), ("HARDGROOVE", [55, 72, 35, 90, 45, 90, 40]),
        ("DUB", [35, 50, 60, 30, 90, 30, 20]), ("FAR\3b", [40, 40, 60, 20, 80, 10, 0])]),
    ("PR_CAJA909", "C", 1, 0, [
        ("909", [50, 50, 55, 60, 60, 60, 30]), ("808", [35, 80, 35, 70, 30, 30, 10]), ("TECHNO", [55, 40, 65, 55, 70, 70, 60]),
        ("HOUSE", [40, 75, 45, 80, 45, 40, 20]), ("BREAKS", [60, 45, 60, 50, 80, 90, 50]), ("ELECTRO", [45, 60, 50, 70, 50, 80, 40]),
        ("RIM", [90, 10, 20, 15, 90, 127, 30]), ("DRY", [55, 30, 50, 30, 70, 80, 40]), ("LONG\3b", [45, 70, 60, 100, 50, 40, 30]),
        ("LOW", [20, 80, 40, 60, 30, 40, 30]), ("HIGH\3b", [100, 30, 60, 45, 100, 70, 30]), ("NOISE ONLY", [50, 30, 110, 70, 90, 50, 40]),
        ("BODY ONLY", [45, 100, 15, 40, 40, 40, 40]), ("DRIVEN", [55, 50, 60, 60, 70, 70, 110]), ("LO-FI", [45, 50, 50, 55, 25, 40, 90]),
        ("DUB", [28, 85, 35, 110, 20, 25, 40]), ("JUNGLE", [70, 40, 60, 45, 85, 100, 50]), ("TRAP", [78, 25, 80, 35, 100, 115, 35]),
        ("INDUSTRIAL", [40, 60, 80, 70, 60, 110, 127]), ("FAR", [50, 40, 45, 70, 40, 20, 10])]),
    ("PR_PALMAS", "C", 3, 0, [
        ("909", [60, 80, 45, 60, 30, 60, 20]), ("808", [55, 100, 60, 70, 50, 40, 10]), ("HOUSE", [65, 80, 50, 60, 50, 55, 20]),
        ("DRY", [60, 60, 40, 30, 0, 60, 20]), ("ROOM", [55, 80, 55, 70, 110, 50, 20]), ("BIG", [45, 127, 70, 80, 80, 40, 30]),
        ("SMALL", [80, 30, 30, 35, 10, 70, 20]), ("TIGHT", [70, 64, 15, 45, 20, 80, 40]), ("LOOSE", [55, 90, 110, 60, 40, 50, 20]),
        ("DARK", [25, 80, 50, 70, 50, 40, 30]), ("BRIGHT\3b", [100, 80, 45, 55, 30, 80, 30]), ("DRIVEN", [60, 80, 50, 60, 40, 60, 110]),
        ("LO-FI", [50, 70, 50, 55, 30, 30, 90]), ("ELECTRO", [70, 64, 40, 50, 20, 90, 50]), ("TRAP", [65, 100, 45, 70, 40, 60, 30]),
        ("FAR", [50, 90, 60, 80, 127, 30, 10]), ("RESONANT", [60, 64, 50, 60, 30, 127, 40]), ("DUB", [45, 80, 60, 90, 90, 50, 20]),
        ("BURST", [70, 127, 20, 40, 10, 70, 30]), ("INDUSTRIAL", [40, 100, 30, 60, 30, 110, 127])]),
    ("PR_METALICO", "C", 4, 0, [
        ("CLOSED", [64, 30, 70, 20, 40, 40, 20]), ("OPEN", [64, 85, 70, 20, 40, 30, 20]), ("808 CLOSED", [64, 35, 60, 10, 30, 30, 10]),
        ("808 OPEN", [64, 90, 60, 10, 30, 20, 10]), ("909 CLOSED", [70, 30, 85, 60, 30, 60, 30]), ("909 OPEN", [70, 85, 85, 60, 30, 40, 30]),
        ("CYMBAL", [50, 110, 80, 40, 30, 40, 30]), ("RIDE", [80, 100, 95, 20, 60, 50, 20]), ("CRASH", [55, 120, 75, 70, 20, 60, 40]),
        ("TIC", [90, 10, 100, 30, 60, 70, 20]), ("SHAKER", [64, 25, 110, 100, 20, 10, 10]), ("COWBELL", [40, 70, 40, 0, 110, 40, 10]),
        ("METAL", [30, 70, 50, 0, 90, 60, 60]), ("DIRT", [64, 50, 70, 40, 40, 50, 110]), ("DARK\3c", [45, 60, 30, 20, 50, 30, 20]),
        ("BRIGHT\3b", [90, 50, 120, 30, 40, 50, 20]), ("GONG", [20, 115, 30, 0, 90, 30, 30]), ("ELECTRO", [75, 40, 80, 20, 70, 60, 40]),
        ("TECHNO", [64, 45, 75, 40, 50, 50, 50]), ("LO-FI", [55, 50, 60, 30, 30, 30, 90])]),
    ("PR_PARCHE", "C", 2, 0, [
        ("LOW TOM", [20, 40, 100, 20, 60, 60, 30]), ("MID TOM", [45, 40, 95, 20, 60, 60, 30]), ("HIGH TOM", [70, 40, 90, 20, 60, 60, 30]),
        ("TIMBALE", [95, 70, 85, 40, 50, 90, 40]), ("808 SNARE", [60, 64, 70, 70, 80, 80, 40]), ("CONGA", [65, 20, 80, 10, 30, 60, 30]),
        ("BONGO", [95, 20, 70, 10, 30, 70, 30]), ("SURDO", [5, 30, 120, 10, 60, 40, 30]), ("SKIN", [35, 90, 110, 30, 70, 80, 40]),
        ("TUBE", [50, 127, 120, 10, 40, 90, 40]), ("NOISY", [40, 64, 60, 120, 100, 120, 40]), ("DRY\3b", [40, 50, 40, 30, 30, 60, 40]),
        ("RESONANT", [30, 100, 127, 10, 40, 70, 30]), ("DRIVEN\3b", [35, 64, 110, 50, 90, 90, 120]), ("ELECTRO", [55, 80, 100, 30, 60, 90, 70]),
        ("TECHNO", [40, 64, 100, 40, 70, 80, 80]), ("LO-FI", [30, 64, 90, 40, 70, 30, 100]), ("DUB", [25, 50, 120, 30, 90, 60, 40]),
        ("HIT", [45, 64, 50, 80, 40, 100, 60]), ("TAMBORA", [15, 60, 110, 40, 80, 60, 60])]),
    ("PR_CUATRO", "Z", 5, 0, [
        ("FM BASS", [n(36), CA(0), CR(1), 70, 40, 20, 50]), ("SUB FM", [n(33), CA(0), CR(0), 35, 30, 0, 70]), ("LATELY", [n(36), CA(2), CR(1), 80, 30, 40, 45]),
        ("E PIANO", [n(55), CA(0), CR(1), 45, 50, 10, 85]), ("BELL", [n(60), CA(0), CR(5), 60, 70, 0, 95]), ("BLEEP", [n(72), CA(1), CR(3), 50, 20, 0, 20]),
        ("METAL", [n(48), CA(1), CR(7), 90, 50, 60, 60]), ("HIT", [n(40), CA(2), CR(4), 110, 10, 30, 30]), ("MARIMBA", [n(60), CA(0), CR(4), 50, 25, 0, 45]),
        ("TUBE", [n(48), CA(2), CR(2), 40, 80, 20, 100]), ("FM ACID", [n(36), CA(1), CR(1), 90, 35, 70, 40]), ("STAB", [n(55), CA(2), CR(3), 70, 30, 30, 35]),
        ("NOISE", [n(48), CA(1), CR(6), 127, 60, 127, 50]), ("CHAOS", [n(40), CA(2), CR(7), 110, 90, 110, 80]), ("CRYSTAL", [n(72), CA(0), CR(6), 40, 90, 0, 100]),
        ("PLUCK", [n(60), CA(0), CR(2), 60, 15, 10, 30]), ("HARD BASS", [n(33), CA(2), CR(1), 120, 25, 60, 40]), ("DIGITONE", [n(48), CA(1), CR(2), 75, 45, 25, 70]),
        ("GONG", [n(36), CA(2), CR(5), 85, 110, 30, 120]), ("LEAD", [n(67), CA(0), CR(1), 65, 60, 40, 115])]),
    ("PR_PLIEGUE", "Z", 7, 0, [
        ("BONGO", [n(55), 50, 64, 30, PR_(2), 58, 110]), ("BASS", [n(36), 70, 64, 30, PR_(1), 77, 80]), ("PLUCK", [n(60), 60, 64, 40, PR_(2), 68, 120]),
        ("WOOD", [n(64), 40, 70, 60, PR_(4), 55, 127]), ("METAL", [n(55), 90, 50, 90, PR_(7), 74, 100]), ("BLEEP", [n(76), 50, 64, 20, PR_(3), 52, 127]),
        ("DROP", [n(72), 30, 90, 70, PR_(5), 58, 127]), ("DRONE", [n(43), 80, 60, 60, PR_(2), 127, 40]), ("LEAD", [n(60), 100, 64, 50, PR_(2), 127, 70]),
        ("BROKEN", [n(48), 127, 20, 110, PR_(6), 77, 90]), ("BUCHLA", [n(52), 85, 64, 70, PR_(3), 71, 110]), ("FOLDED BASS", [n(33), 110, 50, 40, PR_(1), 84, 70]),
        ("SMALL BELL", [n(72), 40, 64, 80, PR_(5), 84, 120]), ("TOM", [n(43), 30, 64, 50, PR_(1), 62, 127]), ("ASYMMETRIC", [n(48), 90, 110, 40, PR_(2), 71, 90]),
        ("SOFT", [n(55), 20, 64, 10, PR_(2), 77, 60]), ("BLADE", [n(60), 127, 64, 30, PR_(4), 65, 100]), ("PULSE", [n(40), 75, 100, 20, PR_(0), 74, 90]),
        ("SPARK", [n(84), 70, 64, 100, PR_(7), 49, 127]), ("WAVE\3b", [n(45), 60, 30, 60, PR_(1), 127, 20])]),
    ("PR_TABLA", "Z", 8, 0, [
        ("PAD", [n(55), TW(2), 64, 40, 70, 20, 115]), ("STRINGS", [n(55), TW(2), 64, 70, 80, 10, 105]), ("BASS", [n(36), TW(3), 64, 0, 55, 50, 30]),
        ("STAB", [n(60), TW(14), 64, 10, 90, 40, 20]), ("PLUCK", [n(64), TW(6), 64, 20, 65, 60, 10]), ("SYNC", [n(55), TW(7), 80, 60, 100, 30, 60]),
        ("BELL", [n(67), TW(9), 64, 30, 120, 10, 50]), ("VOICE", [n(55), TW(10), 64, 60, 100, 50, 90]), ("DIGITAL", [n(60), TW(15), 90, 50, 110, 20, 40]),
        ("ORGAN", [n(55), TW(8), 64, 0, 100, 0, 80]), ("PULSE", [n(48), TW(5), 40, 30, 80, 40, 40]), ("METAL", [n(60), TW(12), 100, 80, 110, 30, 50]),
        ("TWISTED", [n(48), TW(2), 120, 40, 90, 50, 40]), ("FOG", [n(55), TW(13), 64, 90, 70, 20, 120]), ("MOVING", [n(52), TW(10), 64, 127, 85, 40, 90]),
        ("SYNC BASS", [n(33), TW(6), 64, 10, 60, 70, 25]), ("DETROIT", [n(60), TW(14), 64, 30, 75, 30, 100]), ("SINE", [n(60), TW(0), 64, 0, 127, 0, 60]),
        ("SQUARE", [n(55), TW(3), 64, 0, 85, 20, 45]), ("FORMANT", [n(48), TW(11), 30, 60, 95, 70, 70])]),
    ("PR_OXIDO", "Z", 9, 0, [
        ("BASS", [n(36), 0, 20, 30, 40, 70, 89]), ("LEAD", [n(60), 30, 30, 50, 70, 60, 120]), ("METAL", [n(48), 90, 60, 100, 80, 50, 85]),
        ("SIREN", [n(60), 50, 100, 60, 90, 90, 127]), ("SCRAPE", [n(43), 70, 80, 90, 60, 40, 89]), ("BELL", [n(67), 110, 20, 127, 100, 30, 92]),
        ("INDUSTRIAL", [n(36), 60, 110, 80, 50, 100, 89]), ("BLEEP", [n(72), 20, 10, 40, 80, 80, 77]), ("BUZZ", [n(40), 40, 50, 0, 30, 110, 127]),
        ("BROKEN", [n(48), 127, 127, 70, 60, 70, 85]), ("WEIRD ACID", [n(36), 10, 40, 20, 30, 127, 84]), ("SHORT\3c", [n(55), 80, 50, 60, 70, 40, 74]),
        ("DARK\3c", [n(36), 30, 20, 40, 15, 60, 92]), ("OPEN", [n(48), 40, 30, 50, 120, 30, 95]), ("RING", [n(55), 100, 0, 127, 90, 40, 89]),
        ("CROSSED", [n(43), 64, 127, 0, 70, 80, 89]), ("TECHNO", [n(36), 20, 50, 40, 45, 90, 85]), ("ELECTRO", [n(40), 50, 40, 70, 60, 100, 82]),
        ("SCREAM", [n(60), 70, 90, 80, 100, 127, 98]), ("SUB", [n(31), 0, 0, 0, 10, 40, 95])]),
    ("PR_ENJAMBRE", "Z", 10, 0, [
        ("REESE", [n(33), EV(2), 50, 60, 0, 0, 55]), ("HOOVER", [n(48), EV(6), 90, 40, 100, 90, 90]), ("SUPERSAW", [n(55), EV(6), 70, 40, 0, 0, 100]),
        ("DARK REESE", [n(31), EV(3), 40, 80, 0, 0, 35]), ("RAVE", [n(55), EV(5), 80, 30, 40, 60, 110]), ("PAD", [n(55), EV(6), 50, 70, 20, 0, 70]),
        ("BASS", [n(36), EV(2), 20, 20, 0, 0, 45]), ("PULSES", [n(48), EV(4), 60, 50, 127, 0, 80]), ("TRANCE", [n(60), EV(6), 100, 20, 10, 0, 120]),
        ("DRIFT", [n(43), EV(4), 30, 127, 30, 0, 60]), ("JUNGLE", [n(31), EV(2), 70, 90, 20, 0, 50]), ("SIREN", [n(60), EV(3), 60, 60, 80, 127, 100]),
        ("WIDTH", [n(48), EV(6), 127, 40, 50, 0, 90]), ("ONE", [n(48), EV(1), 0, 0, 0, 0, 80]), ("TWO", [n(48), EV(2), 75, 70, 0, 0, 80]),
        ("STAB", [n(60), EV(5), 60, 10, 30, 30, 100]), ("CLOUD", [n(55), EV(6), 110, 110, 60, 0, 60]), ("DUB", [n(36), EV(3), 40, 50, 60, 0, 40]),
        ("DECAY", [n(55), EV(5), 70, 30, 20, 127, 90]), ("HARDCORE", [n(43), EV(6), 90, 50, 90, 70, 120])]),
    ("PR_FASE", "Z", 11, 0, [
        ("CZ BASS", [n(36), FS(0), 40, 80, 40, 40, 40]), ("ELECTRO", [n(40), FS(0), 60, 100, 30, 60, 70]), ("SQUARE\3b", [n(48), FS(1), 50, 60, 50, 0, 30]),
        ("RESONANT", [n(48), FS(2), 30, 110, 45, 30, 40]), ("LEAD", [n(60), FS(0), 80, 40, 80, 0, 50]), ("PLUCK", [n(60), FS(1), 20, 110, 20, 0, 30]),
        ("SUB", [n(31), FS(0), 0, 30, 60, 127, 20]), ("ACID", [n(36), FS(2), 40, 120, 25, 50, 80]), ("ORGAN", [n(55), FS(1), 70, 0, 80, 60, 20]),
        ("BELL", [n(67), FS(2), 70, 60, 70, 0, 20]), ("STAB", [n(55), FS(0), 50, 90, 25, 30, 60]), ("ZAP", [n(60), FS(2), 0, 127, 15, 0, 50]),
        ("SOFT", [n(48), FS(0), 10, 30, 60, 20, 10]), ("DRIVEN\3b", [n(36), FS(1), 70, 70, 40, 60, 120]), ("BLEEP", [n(76), FS(1), 40, 80, 15, 0, 30]),
        ("DETROIT", [n(48), FS(0), 60, 70, 45, 30, 40]), ("FAT BASS", [n(33), FS(1), 30, 70, 50, 100, 60]), ("VOCAL", [n(55), FS(2), 50, 30, 70, 0, 30]),
        ("HIT", [n(43), FS(2), 20, 127, 10, 50, 70]), ("BRIGHT\3b", [n(60), FS(0), 127, 0, 60, 0, 40])]),
    ("PR_ORGANO", "Z", 13, 0, [
        ("M1", [n(48), 90, 70, 0, 50, 88, 20]), ("HOUSE", [n(48), 65, 105, 0, 115, 98, 25]), ("HAMMOND", [n(55), 100, 80, 0, 60, 127, 50]),
        ("JAZZ", [n(55), 70, 40, 0, 90, 127, 60]), ("ROCK", [n(48), 110, 110, 0, 40, 127, 80]), ("CHURCH", [n(48), 127, 90, 0, 0, 127, 20]),
        ("ORGAN BASS", [n(36), 110, 30, 0, 60, 84, 10]), ("STAB", [n(55), 80, 70, 0, 80, 76, 30]), ("LESLIE", [n(55), 90, 70, 0, 40, 127, 110]),
        ("GAMELAN", [n(60), 60, 70, 90, 70, 92, 20]), ("BROKEN", [n(55), 80, 80, 127, 50, 100, 60]), ("BELLS", [n(67), 40, 100, 60, 90, 96, 20]),
        ("RING", [n(55), 80, 70, 30, 40, 105, 127]), ("SOFT", [n(55), 70, 20, 0, 0, 127, 30]), ("BRIGHT\3b", [n(60), 50, 127, 0, 50, 127, 40]),
        ("PERCUSSIVE", [n(55), 70, 60, 0, 127, 127, 30]), ("STRETCHED", [n(48), 90, 60, 50, 50, 105, 40]), ("DETROIT", [n(48), 90, 60, 10, 60, 92, 40]),
        ("DUB", [n(43), 100, 40, 0, 50, 96, 70]), ("WEIRD", [n(52), 60, 90, 110, 80, 100, 90])]),
]
# el INICIAL de cada motor (DEF de su .c): el nivel al que se igualan sus presets
INICIAL = {"PR_BARRIDO": [58, 60, 55, 10, 25, 50, 45, 97], "PR_MEMB": [48, 55, 60, 50, 70, 25, 45, 110], "PR_KMUESTRA": [64, 0, 127, 127, 20, 0, 40, 110],
           "PR_CAJA": [40, 80, 90, 50, 70, 60, 70, 88], "PR_APLAUSO": [55, 70, 45, 50, 30, 55, 40, 93], "PR_SMUESTRA": [64, 0, 127, 127, 20, 0, 40, 105], "PR_GRANIZO": [80, 30, 80, 40, 0, 40, 30, 79],
           "PR_PLACA": [50, 70, 64, 95, 70, 40, 20, 95], "PR_GOTA": [60, 40, 60, 70, 0, 50, 30, 110], "PR_CHATARRA": [40, 60, 60, 40, 60, 30, 30, 91],
           "PR_SH": [26, 20, 60, 35, 60, 75, 40, 126], "PR_ACIDO": [20, 35, 95, 85, 45, 0, 25, 79], "PR_FM": [30, 49, 60, 50, 70, 50, 50, 83],
           "PR_CUERDAS": [40, 60, 70, 70, 50, 90, 30, 116], "PR_TEXTURA": [76, 0, 0, 30, 90, 50, 90, 95], "PR_DRON": [40, 50, 30, 40, 60, 60, 30, 80],
           "PR_DUB": [45, 0, 60, 50, 70, 40, 40, 90], "PR_RESON": [52, 40, 80, 30, 70, 20, 30, 100],
           # los nuevos (FGC_DEF de fg_cand.c)
           "PR_IMPACTO": [40, 70, 50, 50, 70, 50, 20, 106], "PR_CAJA909": [50, 50, 50, 60, 60, 60, 40, 112], "PR_PARCHE": [25, 64, 110, 60, 100, 100, 60, 100],
           "PR_PALMAS": [60, 64, 50, 60, 40, 60, 30, 126], "PR_METALICO": [64, 60, 70, 20, 40, 40, 20, 119], "PR_CUATRO": [40, 0, 40, 60, 50, 20, 60, 126],
           "PR_PLIEGUE": [40, 60, 64, 40, 40, 70, 90, 110], "PR_TABLA": [40, 40, 64, 30, 80, 30, 30, 126], "PR_OXIDO": [40, 60, 30, 50, 50, 80, 50, 126],
           "PR_ENJAMBRE": [30, 64, 40, 50, 20, 0, 70, 79], "PR_FASE": [36, 0, 40, 70, 50, 30, 30, 79], "PR_ORGANO": [40, 80, 40, 0, 60, 127, 40, 79]}
def cajas_muestra():
    """MUESTRA de la caja: cada caja del banco tal cual y, hasta llegar a 20, variaciones (TONO MUESTRA CAÍDA FILTRO | SATURA ARRANQUE PEGADA)."""
    import json
    banco = json.loads((HERE.parent / "firmware" / "samples" / "banco.json").read_text()).get("cajas", [])
    if not banco: return [("TAL CUAL", [64, 0, 127, 127, 20, 0, 40])]
    N = len(banco); corto = lambda nm: nm.replace("SNARE ", "")
    out = [(corto(e["nombre"])[:12], [64, sel(k, N), 127, 127, 20, 0, 40]) for k, e in enumerate(banco)]
    VAR = [("LOW", [52, None, 127, 110, 30, 0, 50]), ("SHORT\3b", [66, None, 55, 127, 40, 0, 70]), ("DARK", [60, None, 110, 45, 30, 0, 40]),
           ("SATURATE", [64, None, 127, 127, 110, 0, 90]), ("HIGH\3b", [76, None, 80, 127, 30, 0, 50]), ("DRY", [64, None, 40, 100, 60, 0, 100])]
    i = 0
    while len(out) < 20:
        k = (i * 3) % N; vn, vp = VAR[i % len(VAR)]          # (cada variación sobre otra caja)
        out.append((f"{corto(banco[k]['nombre']).split()[0]} {vn}"[:12], [vp[0], sel(k, N)] + vp[2:])); i += 1
    return out


PRUEBA = 100   # el NIVEL con que se oye cada preset para medirlo
# los motores de cada pista: se igualan ENTRE ellos (sonoridad con ponderación K), no solo dentro de cada motor
PISTAS = {"KICK": ["PR_BARRIDO", "PR_MEMB", "PR_KMUESTRA", "PR_IMPACTO"], "SNARE": ["PR_CAJA", "PR_SMUESTRA", "PR_APLAUSO", "PR_CAJA909", "PR_PALMAS"],
          "METAL": ["PR_GRANIZO", "PR_PLACA", "PR_METALICO"], "PERC": ["PR_GOTA", "PR_CHATARRA", "PR_PARCHE"],
          "SINTES": ["PR_SH", "PR_ACIDO", "PR_FM", "PR_CUERDAS", "PR_TEXTURA", "PR_DRON", "PR_DUB", "PR_RESON", "PR_CUATRO", "PR_PLIEGUE",
                     "PR_TABLA", "PR_OXIDO", "PR_ENJAMBRE", "PR_FASE", "PR_ORGANO"]}
def nivel_para(meta, lk):   # el NIVEL que lleva un sonido medido a lk (con PRUEBA) a la sonoridad meta (el NIVEL va al cuadrado)
    return round(PRUEBA * 10 ** ((meta - lk) / 40))
UMBRAL = 3.0   # dB de diferencia promedio en la huella: abajo de esto, dos presets suenan casi igual


def oir(lineas, wavdir=None):
    r = subprocess.run([str(BIN)] + ([str(wavdir)] if wavdir else []), input="".join(lineas), capture_output=True, text=True, check=True)
    return [tuple(float(x) for x in l.split()[1:]) for l in r.stdout.splitlines()]


def main():
    BIN.parent.mkdir(parents=True, exist_ok=True)
    if not BIN.exists() or BIN.stat().st_mtime < max(p.stat().st_mtime for p in [*(HERE / "src").glob("fg_*.c"), HERE / "tools" / "presets_oir.c"]):
        src = HERE / "src"
        subprocess.run(["cc", "-O2", "-I" + str(src), "-o", str(BIN), str(HERE / "tools" / "presets_oir.c")] +
                       [str(src / f"fg_{x}.c") for x in ("kick", "snare", "metal", "perc", "synth", "cand", "cand_tab", "smp", "samp", "usr", "samples", "tables")] + ["-lm"], check=True)
    wavdir = pathlib.Path(sys.argv[sys.argv.index("--wav") + 1]) if "--wav" in sys.argv else BIN.parent / "presets_wav"
    wavdir.mkdir(parents=True, exist_ok=True)
    lineas, quien = [], []
    for key, kind, model, chord, lista in MOTORES:
        if lista is None: lista = cajas_muestra()
        assert len(lista) == 20 or key == "PR_SMUESTRA", f"{key}: {len(lista)} presets"
        nombres = [nm for nm, _ in lista]
        assert len(set(nombres)) == len(nombres), f"{key}: nombres repetidos"
        for nm, p in lista:
            assert len(p) == 7 and all(0 <= v <= 127 for v in p) and len(nm) <= 12, (key, nm)
        for nm, p in [("INITIAL", INICIAL[key][:7])] + lista:
            lineas.append(f"{kind} {model} {' '.join(map(str, p))} {PRUEBA} {chord}\n"); quien.append((key, nm, p))
    res = oir(lineas, wavdir)
    avisos, salida, ref, nuevo_ini = [], {}, {}, {}
    import re                                       # lo que no se puede oír aquí (las muestras viven en el firmware, no en src/)
    previo, actual = {}, None                       # se queda con el NIVEL que ya tenía
    hp = HERE / "src" / "fg_presets.h"
    for ln in (hp.read_text().splitlines() if hp.exists() else []):
        m_ = re.match(r"static const preset_t (PR_\w+)\[\]", ln)
        if m_: actual = m_.group(1); continue
        m_ = re.match(r'\s*\{"([^"]*)", \{([\d, ]+)\}\}', ln)
        if m_ and actual: previo[(actual, m_.group(1))] = int(m_.group(2).split(",")[-1])
    MUDO = -70
    TOPE_DB = 4.0                                   # lo más que se mueve el INICIAL de un motor hacia la meta de su pista
    SIN_MUESTRAS = {"PR_KMUESTRA", "PR_SMUESTRA", "PR_TEXTURA"}   # (src/fg_samples.c es un esbozo vacío: estos no se pueden medir)
    propio = {}                                     # la sonoridad del INICIAL de cada motor con su NIVEL de verdad
    for (key, nm, p), (pico, rms, largo, brillo, lk) in zip(quien, res):
        if nm == "INITIAL" and lk > MUDO and key not in SIN_MUESTRAS: propio[key] = lk + 40 * math.log10(INICIAL[key][7] / PRUEBA)
    for pista, motores in PISTAS.items():           # la meta de la pista: la mediana de sus motores
        ms = sorted(propio[k] for k in motores if k in propio)
        meta = ms[len(ms) // 2] if len(ms) % 2 else (ms[len(ms) // 2 - 1] + ms[len(ms) // 2]) / 2
        for k in motores: ref[k] = meta
    for key in propio: ref.setdefault(key, propio[key])
    for (key, nm, p), (pico, rms, largo, brillo, lk) in zip(quien, res):
        kind = next(k for kk, k, *_ in MOTORES if kk == key)
        if nm == "INITIAL":                         # el INICIAL también se mueve a la meta de su pista
            if key not in propio: continue
            viejo_ni = INICIAL[key][7]                  # hacia la meta, pero a lo más TOPE_DB de golpe: el carácter de cada motor se respeta
            ni = max(round(viejo_ni * 10 ** (-TOPE_DB / 40)), min(round(viejo_ni * 10 ** (TOPE_DB / 40)), nivel_para(ref[key], lk)))
            ni = max(40, min(127, ni))
            ref[key] = rms + 40 * math.log10(ni / PRUEBA)   # y sus presets se igualan a ese INICIAL como antes (los 50 ms más fuertes):
            # el motor entero se mueve junto y su balance interno no cambia
            if ni != INICIAL[key][7]: nuevo_ini[key] = ni
            continue
        if lk < MUDO or key not in propio:
            avisos.append(f"{key} {nm}: no suena aquí (¿muestras?): se queda con NIVEL {previo.get((key, nm), INICIAL[key][7])}")
            salida.setdefault(key, []).append((nm, p + [previo.get((key, nm), INICIAL[key][7])])); continue
        if rms < -60: avisos.append(f"{key} {nm}: casi mudo ({rms:.0f} dB)")
        nivel = nivel_para(ref[key], rms)
        if nivel > 127: avisos.append(f"{key} {nm}: le falta volumen aun con NIVEL 127 ({ref[key] - rms - 40 * math.log10(127 / PRUEBA):+.1f} dB)")
        nivel = max(40, min(127, nivel))
        pk_final = pico + 40 * math.log10(nivel / PRUEBA)
        if pk_final > 6: avisos.append(f"{key} {nm}: pico alto ({pk_final:+.1f} dBFS con NIVEL {nivel})")
        if kind not in "YZ" and largo > 1950: avisos.append(f"{key} {nm}: no se apaga en 2 s")
        corto = 200 if kind in "YZ" else 0 if key == "PR_GRANIZO" else 60   # (los hats sí pueden ser un tic)
        if largo < corto: avisos.append(f"{key} {nm}: dura {largo:.0f} ms, suena a clic")
        salida.setdefault(key, []).append((nm, p + [nivel]))
    import numpy as np, scipy.io.wavfile as wf   # repetidos: el espectro (tercios de octava) por tramos de tiempo, sin contar el volumen
    def huella(i):
        r, x = wf.read(str(wavdir / f"{i:03d}.wav")); x = x.astype(float)
        perc = next(k for kk, k, *_ in MOTORES if kk == quien[i][0]) not in "YZ"
        out = []
        for t0, t1 in (((0, .02), (.02, .06), (.06, .15), (.15, .4), (.4, 1), (1, 2)) if perc else ((0, .1), (.1, .4), (.4, 1), (1, 2))):
            seg = x[int(t0 * r):int(t1 * r)]
            X = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2; f = np.fft.rfftfreq(len(seg), 1 / r)
            ed = np.geomspace(40, 16000, 27)                         # tercios de octava
            out += [10 * np.log10(X[(f >= ed[k]) & (f < ed[k + 1])].sum() + 1e-3) for k in range(26)]
        v = np.array(out); v = np.maximum(v - v.max(), -60)
        if perc: return v
        seg = x[int(.05 * r):int(1 * r)]                  # y las 12 notas (la armonía: un mayor y un sus4 tienen las mismas bandas)
        X = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2; f = np.fft.rfftfreq(len(seg), 1 / r)
        m = (f > 50) & (f < 5000); pc = np.round(12 * np.log2(f[m] / 440)).astype(int) % 12
        c = np.array([X[m][pc == k].sum() for k in range(12)]) + 1e-3
        c = np.maximum(10 * np.log10(c / c.max()), -40)
        return np.concatenate([v, c])
    H = [huella(i) for i in range(len(quien))]
    for key in salida:
        idx = [i for i, q in enumerate(quien) if q[0] == key and q[1] != "INITIAL"]
        for a_ in range(len(idx)):
            for b_ in range(a_ + 1, len(idx)):
                ha, hb = H[idx[a_]], H[idx[b_]]; vivo = np.maximum(ha, hb) > -45   # solo donde alguno suena
                d = float(np.mean(np.abs(ha - hb)[vivo]))
                if d < UMBRAL: avisos.append(f"{key}: {quien[idx[a_]][1]} y {quien[idx[b_]][1]} se parecen (diferencia {d:.1f} dB)")
    if "--sin-inicial" not in sys.argv:              # el NIVEL de los INICIAL: en el DEF de cada motor (src/*.c) y aquí mismo
        for key, ni in nuevo_ini.items():
            viejo = ", ".join(map(str, INICIAL[key])); nuevo = ", ".join(map(str, INICIAL[key][:7] + [ni]))
            hechos = 0
            for f in sorted((HERE / "src").glob("fg_*.c")):
                s = f.read_text()
                if s.count(viejo) == 1: f.write_text(s.replace(viejo, nuevo)); hechos += 1
            me = pathlib.Path(__file__); s = me.read_text()
            me.write_text(s.replace(f'"{key}": [{viejo}]', f'"{key}": [{nuevo}]'))
            print(f"INICIAL {key}: NIVEL {INICIAL[key][7]} -> {ni}" + ("" if hechos == 1 else f"  (aviso: su DEF está en {hechos} archivos; revísalo a mano)"))
    h = ["/* Generado por motores/tools/presets.py (los valores y el NIVEL igualado a la sonoridad, ponderación K, de su pista): no editar a mano. */"]
    for key, lista in salida.items():
        h.append(f"static const preset_t {key}[] = {{")
        h.append(",\n".join("    {\"%s\", {%s}}" % (nm, ", ".join(map(str, p))) for nm, p in lista))
        h.append("};")
    (HERE / "src" / "fg_presets.h").write_text("\n".join(h) + "\n")
    for a in avisos: print("aviso:", a)
    print(f"{sum(len(v) for v in salida.values())} presets -> src/fg_presets.h")


if __name__ == "__main__":
    main()
