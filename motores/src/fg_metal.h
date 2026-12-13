/* Lane 3 · METAL: two models.
 * HAIL:  DENSITY DECAY COLOR RESO | SHAKE GRAIN PUNCH LEVEL
 *   loose noise grains through a resonant filter: from crackle to hiss, from closed hat to shaker.
 * PLATE: PITCH DECAY SHAPE BRIGHT | HIT BEATING PUNCH LEVEL
 *   six inharmonic modes (each with a detuned twin): SHAPE goes from gong to bell to cymbal. */
#pragma once
#include <stdint.h>
#include "fg_dsp.h"
#include "fg_samp.h"

enum { FGM_GRANIZO, FGM_PLACA, FGM_SAMPLE, FGM_MODELS };   /* SAMPLE: fg_samp.h */
#define FGM_NP 8
#define FGM_MODES 6

typedef struct {
    uint8_t on;
    int32_t amp, ka, kill, att, att_inc;
    uint32_t thresh;                    /* grain probability per sample (out of 2^32) */
    int32_t glen, gpos, gamp, ginv;     /* grain in progress: length, position, amplitude, 1/length (Q16) */
    uint32_t gph, ginc, cinc;           /* high GRAIN: each grain is a drop with pitch near COLOR */
    int32_t tone;
    int32_t lo, bp, sf, sq, norm, hpz;
    int32_t hold, drive, lvl;
    uint32_t seed;
} fgm_hail_t;

typedef struct {
    uint8_t on;
    uint32_t ph[FGM_MODES * 2], inc[FGM_MODES * 2];
    int32_t amp[FGM_MODES], k[FGM_MODES], g[FGM_MODES], twin, norm, kill;
    int32_t att, att_inc, click, kc, clvl, chp;
    int32_t hold, drive, lvl;
    uint32_t seed;
} fgm_plate_t;

typedef struct {
    uint8_t model, cur;
    uint8_t p[FGM_MODELS][FGM_NP];
    fgm_hail_t h[2];
    fgm_plate_t pl[2];
    fg_sampv_t sm[2];
    int32_t peak;
} fg_metal_t;

void fg_metal_init(fg_metal_t *m);
void fg_metal_param(fg_metal_t *m, unsigned model, unsigned i, unsigned v);
void fg_metal_model(fg_metal_t *m, unsigned model);
void fg_metal_trig(fg_metal_t *m, unsigned vel, const uint8_t *ov, unsigned mask);
void fg_metal_render(fg_metal_t *m, int32_t *out, unsigned n);
