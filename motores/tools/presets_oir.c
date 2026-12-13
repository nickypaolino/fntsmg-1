/* Listens to the presets on the Mac: reads one line per preset from stdin ("K|S|M|P|Y model p0..p7"), plays a hit (percussion)
 * or a note held for 1 s (synths; with "3" at the end, three notes as a chord) and writes per preset:
 *   peak_db rms_db (of its loudest 50 ms) length_ms (down to −50 dB from the peak) brightness_hz lk_db (loudness with
 *   K-weighting, like LUFS: the loudest 400 ms; compares different engines without the transient winning)
 * With a directory argument it also saves NNN.wav (mono 44.1 kHz).
 * Used by motores/tools/presets.py to level the LEVEL and flag presets that are silent, clip or are duplicates.
 *   cc -O2 -Isrc -o /tmp/presets_oir tools/presets_oir.c src/fg_{kick,snare,metal,perc,synth,smp,samples,tables}.c -lm */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "fg_kick.h"
#include "fg_snare.h"
#include "fg_metal.h"
#include "fg_perc.h"
#include "fg_synth.h"
#include "fg_cand.h"

#define SR 44100
#define LEN (SR * 3)
static int32_t buf[LEN + FG_BLOCK];   /* (+ one block: the last block goes over LEN, and it used to overwrite the TABLE in fg_cand.c) */
static fg_kick_t K; static fg_snare_t SN; static fg_metal_t MT; static fg_perc_t PC; static fg_synth_t SY; static fgy_eco_t E;
static fg_cand_t CA;   /* C and Z: the new engines (fg_cand.c), percussion and synth */

static void wav(const char *fn, int n)
{
    FILE *f = fopen(fn, "wb"); if (!f) return;
    uint32_t ds = (uint32_t)n * 2, rs = 36 + ds, sr = SR, br = SR * 2, fl = 16; uint16_t pcm = 1, ch = 1, ba = 2, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&rs, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fl, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f);
    fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&ds, 4, 1, f);
    for (int i = 0; i < n; i++) { int32_t v = buf[i]; if (v > 32767) v = 32767; if (v < -32767) v = -32767; int16_t s = (int16_t)v; fwrite(&s, 2, 1, f); }
    fclose(f);
}

int main(int argc, char **argv)
{
    char line[256], kind; unsigned m, p[8], idx = 0;
    while (fgets(line, sizeof line, stdin)) {
        int chord = 0;
        int n = sscanf(line, " %c %u %u %u %u %u %u %u %u %u %d", &kind, &m, &p[0], &p[1], &p[2], &p[3], &p[4], &p[5], &p[6], &p[7], &chord);
        if (n < 10) continue;
        memset(buf, 0, sizeof buf);
        uint8_t lk[8]; memset(lk, 255, 8);
        int synth = kind == 'Y', cs = kind == 'Z', len = synth || cs ? LEN : SR * 2;
        if (kind == 'K') { fg_kick_init(&K); fg_kick_model(&K, m); for (int i = 0; i < 8; i++) fg_kick_param(&K, m, i, p[i]); fg_kick_trig(&K, 110, lk, 0); }
        if (kind == 'S') { fg_snare_init(&SN); fg_snare_model(&SN, m); for (int i = 0; i < 8; i++) fg_snare_param(&SN, m, i, p[i]); fg_snare_trig(&SN, 110, lk, 0); }
        if (kind == 'M') { fg_metal_init(&MT); fg_metal_model(&MT, m); for (int i = 0; i < 8; i++) fg_metal_param(&MT, m, i, p[i]); fg_metal_trig(&MT, 110, lk, 0); }
        if (kind == 'P') { fg_perc_init(&PC); fg_perc_model(&PC, m); for (int i = 0; i < 8; i++) fg_perc_param(&PC, m, i, p[i]); fg_perc_trig(&PC, 110, lk, 0); }
        if (kind == 'C' || cs) { fg_cand_init(&CA, m); for (int i = 0; i < 8; i++) fg_cand_param(&CA, i, p[i]); fg_cand_trig(&CA, 110, cs ? SR : 1); }
        if (synth) {
            fg_synth_init(&SY, 0, m); SY.maxv = 4; SY.eco = &E; memset(&E, 0, sizeof E); SY.step = 5337;   /* 124 BPM */
            for (int i = 0; i < 8; i++) fg_synth_param(&SY, m, i, p[i]);
            fg_synth_trig(&SY, 110, lk, 0, FGY_HOLD, 1);
        }
        for (int b = 0; b * FG_BLOCK < len; b++) {
            if (synth && chord && b == 8) { lk[0] = (uint8_t)(p[0] + 4 < 128 ? p[0] + 4 : p[0]); fg_synth_trig(&SY, 100, lk, 1, FGY_HOLD, 2); }
            if (synth && chord && b == 16) { lk[0] = (uint8_t)(p[0] + 7 < 128 ? p[0] + 7 : p[0]); fg_synth_trig(&SY, 100, lk, 1, FGY_HOLD, 3); }
            if (synth && b == SR / FG_BLOCK) { fg_synth_release(&SY, 1); fg_synth_release(&SY, 2); fg_synth_release(&SY, 3); }
            int32_t *o = buf + b * FG_BLOCK;
            if (kind == 'K') fg_kick_render(&K, o, FG_BLOCK);
            if (kind == 'S') fg_snare_render(&SN, o, FG_BLOCK);
            if (kind == 'M') fg_metal_render(&MT, o, FG_BLOCK);
            if (kind == 'P') fg_perc_render(&PC, o, FG_BLOCK);
            if (synth) fg_synth_render(&SY, o, FG_BLOCK);
            if (kind == 'C' || cs) fg_cand_render(&CA, o, FG_BLOCK);
        }
        double pk = 0, best = 0, cross = 0; int W = SR / 20, a0 = 0;            /* loud = the loudest 50 ms */
        for (int i = 0; i < len; i++) { double a = fabs((double)buf[i]); if (a > pk) pk = a; }
        for (int s0 = 0; s0 + W <= len; s0 += W / 2) {
            double ss = 0; for (int i = s0; i < s0 + W; i++) ss += (double)buf[i] * buf[i];
            if (ss > best) { best = ss; a0 = s0; }
        }
        int a1 = a0 + W;
        for (int i = a0 + 1; i < a1; i++) if ((buf[i - 1] < 0) != (buf[i] < 0)) cross++;   /* zero crossings: an idea of the brightness */
        int end = 0; double th = pk * 0.00316;                                                 /* −50 dB from the peak */
        for (int i = 0; i < len; i++) if (fabs((double)buf[i]) > th) end = i;
        double lkw = -120;                                                                     /* K-weighting (BS.1770) */
        {
            const double PI = 3.14159265358979, fs = SR;
            double K = tan(PI * 1681.974450955533 / fs), Q = 0.7071752369554196, Vh = pow(10, 3.999843853973347 / 20), Vb = pow(Vh, 0.4996667741545416);
            double a0 = 1 + K / Q + K * K, b[3] = {(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0}, a[2] = {2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0};
            double K2 = tan(PI * 38.13547087602444 / fs), Q2 = 0.5003270373238773, c0 = 1 + K2 / Q2 + K2 * K2, c[2] = {2 * (K2 * K2 - 1) / c0, (1 - K2 / Q2 + K2 * K2) / c0};
            static double z[LEN]; double x1 = 0, x2 = 0, y1 = 0, y2 = 0, u1 = 0, u2 = 0, w1 = 0, w2 = 0;
            for (int i = 0; i < len; i++) {
                double x = buf[i] / 32768.0, y = b[0] * x + b[1] * x1 + b[2] * x2 - a[0] * y1 - a[1] * y2; x2 = x1; x1 = x; y2 = y1; y1 = y;
                double w = y - 2 * u1 + u2 - c[0] * w1 - c[1] * w2; u2 = u1; u1 = y; w2 = w1; w1 = w; z[i] = w * w;
            }
            int Wk = SR * 4 / 10; double bestk = 0;
            for (int s0 = 0; s0 + Wk <= len; s0 += SR / 10) { double ss = 0; for (int i = s0; i < s0 + Wk; i++) ss += z[i]; if (ss > bestk) bestk = ss; }
            lkw = -0.691 + 10 * log10(bestk / Wk + 1e-12);
        }
        printf("%u %.1f %.1f %d %.0f %.1f\n", idx, 20 * log10(pk / 32768 + 1e-9), 10 * log10(best / W / (32768.0 * 32768) + 1e-12),
               end * 1000 / SR, cross / 2 / ((double)(a1 - a0) / SR), lkw);
        if (argc > 1) { char fn[512]; snprintf(fn, sizeof fn, "%s/%03u.wav", argv[1], idx); wav(fn, len); }
        idx++;
    }
    return 0;
}
