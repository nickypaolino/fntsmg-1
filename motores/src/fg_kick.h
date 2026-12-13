/* Lane 1 · KICK: three models (sweep, membrane, sample) and a shared saturation that pushes it to the front.
 * Fixed point, no float. Monophonic with two slots: the new hit enters one and the previous one
 * fades out in ~3 ms in the other, without a click. */
#pragma once
#include <stdint.h>
#include "fg_dsp.h"
#include "fg_samp.h"
#include "fg_samples.h"

enum { FGK_BARRIDO, FGK_MEMBRANA, FGK_SAMPLE, FGK_MODELS };
#define FGK_NP 8
/* SWEEP:    PITCH SWEEP DECAY FOLD | SATURATE CLICK PUNCH LEVEL
 * MEMBRANE: PITCH TENSION DECAY MATERIAL | HIT SATURATE PUNCH LEVEL
 * SAMPLE:   TUNE SAMPLE START DECAY | CUTOFF CRUSH MODE LEVEL  (the one for all 8 tracks: fg_samp.h)
 * PITCH: sweep 20..97 Hz, membrane 22..120 Hz. SATURATE: drive and boost so it cuts through the mix.
 * PUNCH: the body holds a few ms before falling and the hit enters a saturation */

typedef struct {
    uint8_t on, cnt;
    uint32_t ph, inc, inc_end;
    int32_t amp, ka, kill;           /* amplitude envelope Q30 */
    int32_t penv, kp16, sweep;       /* pitch envelope Q30, sweep octaves Q16 */
    int32_t fold_g, lvl;             /* doblez Q12, nivel Q15 */
    int32_t fx1;                     /* the previous input of the fold (ADAA) */
    int32_t hold, drive;             /* punch: samples without falling, gain Q12 into the saturation */
    int32_t click, kc, clvl, chp;    /* CLICK: 0 = soft attack of ~3 ms, 127 = hard snap */
    int32_t att, att_inc;
    uint32_t cph, cinc, seed;
} fgk_sweep_t;

typedef struct {
    uint8_t on, cnt;
    uint32_t ph[4], inc0[4], inc[4];
    int32_t amp[4], k[4], g[4], kill;
    int32_t tenv, kt16, tens;        /* tension: the pitch starts high and falls (Q30 / Q28) */
    int32_t att, att_inc;            /* mallet attack, Q15 */
    int32_t click, kc, clvl, chp;    /* noise snap */
    int32_t lvl, norm;
    int32_t hold, drive;
    uint32_t seed;
} fgk_memb_t;



typedef struct {
    uint8_t model, cur;
    uint8_t p[FGK_MODELS][FGK_NP];
    fgk_sweep_t sw[2];
    fgk_memb_t mb[2];
    fg_sampv_t sm[2];
    int32_t sat_lp;                  /* SATURATE: low-pass for the boost */
    int32_t peak;                    /* peak of the last block, for the visuals */
} fg_kick_t;

void fg_kick_init(fg_kick_t *k);
void fg_kick_param(fg_kick_t *k, unsigned model, unsigned i, unsigned v);
void fg_kick_model(fg_kick_t *k, unsigned model);
void fg_kick_trig(fg_kick_t *k, unsigned vel, const uint8_t *ov, unsigned mask);   /* ov/mask: the step's locks */
void fg_kick_render(fg_kick_t *k, int32_t *out, unsigned n);   /* adds into out, n <= FG_BLOCK */
