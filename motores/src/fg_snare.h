/* Lane 2 · SNARE: three models.
 * SNARE:    PITCH BODY NOISE DECAY | BRIGHT SNAP PUNCH LEVEL
 *   the machine one (909/808): two head tones that fall in pitch, bright noise with its decay, a
 *   snap at the start and PUNCH (held body + saturation). SNAP above 90 adds the rim (rimshot).
 * CLAP:     PITCH CLAPS SPACING DECAY | ROOM COLOR PUNCH LEVEL
 *   several very short, uneven noise bursts (hands that don't land together) through a band filter;
 *   the last one leaves the tail, and ROOM adds a longer dark tail, like the room.
 * SAMPLE:   TUNE SAMPLE START DECAY | CUTOFF CRUSH MODE LEVEL  (the one for all 8 tracks: fg_samp.h) */
#pragma once
#include <stdint.h>
#include "fg_dsp.h"
#include "fg_samp.h"

enum { FGS_CAJA, FGS_APLAUSO, FGS_SAMPLE, FGS_MODELS };
#define FGS_NP 8

typedef struct {
    uint8_t on, cnt;
    uint32_t ph[2], inc0[2], inc[2], rph[2], rinc[2];
    int32_t amp[2], k[2], g, kill;
    int32_t tenv, kt16, depth;              /* the head falls in pitch on the hit */
    int32_t snap, ksnap, slvl, wire, kw, wlvl;   /* ruido: chasquido inicial + cola */
    int32_t hpz, lpz, chp, clp;             /* noise: low-pass and high-pass (BRIGHT) */
    int32_t click, kc, clvl;                /* the rim (SNAP above 90) */
    int32_t hold, drive;
    uint32_t seed;
} fgs_voice_t;

typedef struct {
    uint8_t on, left;
    uint32_t t, next, gap;               /* bursts: when the next one arrives and how many are left */
    int32_t env, kb, tail, kt, room, kr, a;
    int32_t lo, bp, lo2, bp2, sf, sq, gain, rlp, rlvl;
    int32_t hold, drive, kill;
    uint32_t seed;
} fgs_clap_t;


typedef struct {
    uint8_t model, cur;
    uint8_t p[FGS_MODELS][FGS_NP];
    fgs_voice_t v[2];
    fgs_clap_t c[2];
    fg_sampv_t sm[2];
    int32_t peak;
} fg_snare_t;

void fg_snare_init(fg_snare_t *s);
void fg_snare_param(fg_snare_t *s, unsigned model, unsigned i, unsigned v);
void fg_snare_model(fg_snare_t *s, unsigned model);
unsigned fg_snare_ahead(const fg_snare_t *s);           /* there's no lookahead anymore: always 0 (kept for the API) */
void fg_snare_pre(fg_snare_t *s, uint32_t samples);
void fg_snare_trig(fg_snare_t *s, unsigned vel, const uint8_t *ov, unsigned mask);
void fg_snare_render(fg_snare_t *s, int32_t *out, unsigned n);
