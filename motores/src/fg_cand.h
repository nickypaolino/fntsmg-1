/* Candidate engines (phase 2 of 0.10), second round: what Cris voted for and the open-engine benchmark
 * (revision/benchmark-motores.md). They're heard on the engines page next to the current ones; they aren't on the
 * device yet. Fixed point, no float, monophonic.
 * IMPACT (kick): sine with phase starting at 90°, exponential sweep, held body, noise attack,
 *   saturation after the VCA and Chebyshev harmonics (like the DS Kick).    PITCH DROP CURVE ATTACK | DECAY SATURATION HARMONICS LEVEL
 * 909 SNARE (snare): two distorted sines (1 and 1.47) that fall in pitch, noise between a low-pass and a high-pass
 *   tied to the pitch, which holds before falling (Plaits synthetic_snare_drum).   PITCH BODY NOISE DECAY | COLOR ATTACK SATURATION LEVEL
 * DRUMHEAD (perc; born as Plaits' 808 snare): five modes (1, 2, 3.18, 4.16, 5.62) from a pulse; TIMBRE opens from
 *   2 to 5; rectified noise through a band-pass. Analog toms and timbales.   PITCH TIMBRE BODY NOISE | DECAY COLOR SATURATION LEVEL
 * CLAPS (snare): noise bursts spaced apart through a band-pass, the last with a tail, and a dark room tail.
 *   PITCH CLAPS SPREAD DECAY | ROOM COLOR SATURATION LEVEL
 * METALLIC (metal): six squares at the ratios of Plaits' 808 hat, band-pass, high-pass and a two-stage
 *   envelope (hat to cymbal).                                   PITCH DECAY COLOR NOISE | RESONANCE HIT SATURATION LEVEL
 * FOUR (synth): four-operator FM with three algorithms (Digitone style).
 *   NOTE ALGORITHM RATIO INDEX | HIT FEEDBACK DECAY LEVEL
 * LYRA (synth): four voices in a ring that modulate each other sample by sample, saturated-output feedback and two
 *   cross delays tuned to the note (TIME: 1 to 8 turns), Soma Lyra-8 style.                 NOTE EDGE MODULATION FEEDBACK | DELAY TIME SATURATION LEVEL
 * FOLD (synth): sine with FM, folder and low-pass gate with a hit (west coast, Buchla).
 *   NOTE FOLD SYMMETRY FM | RATIO DECAY GATE LEVEL
 * TABLE (synth): 16 waves in a row (analog, sync, organ, bells, digital), warped phase, filter and envelope.
 *   NOTE POSITION WARP MOTION | FILTER RESONANCE SHAPE LEVEL
 * RUST (synth): two squares in cross modulation and ring, through a resonant low-pass that follows the note:
 *   industrial basses and leads.                                NOTE RATIO CROSS RING | FILTER RESONANCE DECAY LEVEL
 * Third batch: what the techno, electro and breaks setups had and was missing here.
 * SWARM (synth): up to 6 detuned saws or pulses that drift, with a pitch drop: reese and hoover.
 *   NOTE VOICES DETUNE DRIFT | SHAPE DROP FILTER LEVEL
 * PHASE (synth): Casio CZ-style phase distortion (saw, square and resonant) with its envelope: electro basses and leads.
 *   NOTE SHAPE DISTORTION ENVELOPE | DECAY SUB SATURATION LEVEL
 * SYNC (synth): an oscillator synced to another, with a sweep: the Prophet lead in electro and Detroit.
 *   NOTE SYNC SWEEP DECAY | CHAOS FILTER RESONANCE LEVEL   (CHAOS: the slave pushes the master; above 64, ring)
 * ORGAN (synth): six registers with percussion and spin: the house organ bass (Korg M1) and the Hammond.
 *   NOTE LOWS HIGHS STRETCH | PERCUSSION DECAY SPIN LEVEL   (STRETCH: inharmonic registers; SPIN goes up to ring) */
#pragma once
#include <stdint.h>
#include "fg_dsp.h"

enum { FGC_IMPACTO, FGC_CAJA909, FGC_PARCHE, FGC_PALMAS, FGC_METALICO, FGC_CUATRO, FGC_LYRA, FGC_PLIEGUE, FGC_TABLA, FGC_OXIDO,
       FGC_ENJAMBRE, FGC_FASE, FGC_SYNC, FGC_ORGANO, FGC_N };
#define FGC_NP 8
#define FGC_DL 2048
enum { FGC_R_BOMBO, FGC_R_CAJA, FGC_R_METAL, FGC_R_PERC, FGC_R_SINTE };

typedef struct {
    uint8_t model, p[FGC_NP], on, gated;
    uint32_t gate, rng, t;
    int32_t amp, att_inc, kd, kr, sus, vel;  /* envolvente Q30 */
    int32_t env2, k2, env3, k3;              /* sweep, noise, hit envelopes */
    uint32_t ph[6], inc[6], lph;
    int32_t note_q8, y[6], fb, hold, hcnt, lp;
#ifndef FG_DEVICE
    int32_t lp2;                             /* (LYRA) */
#endif
    fg_svf_t f[6];
#ifndef FG_DEVICE
    int16_t dl[2][FGC_DL];                   /* LYRA: the two delays (LYRA was left out: it doesn't go to the device) */
    uint32_t dw;
#endif
    uint8_t ep[FGC_NP];                      /* the engine's knobs (p is the voice: with the step's locks) */
    int32_t peak;
} fg_cand_t;

void fg_cand_init(fg_cand_t *c, unsigned model);
void fg_cand_param(fg_cand_t *c, unsigned i, unsigned v);                 /* (the engines page: the engine that sounds) */
/* the device: switches engine (the voice is cut) with its knobs (src: that engine's; 0: the factory ones) */
void fg_cand_model(fg_cand_t *c, unsigned model, const uint8_t *src);
void fg_cand_param_m(fg_cand_t *c, unsigned model, unsigned i, unsigned v); /* one knob (if it belongs to another engine, it does nothing) */
void fg_cand_trig(fg_cand_t *c, unsigned vel, uint32_t gate);
/* with the step's locks (ov/mask, like the other engines); gate: samples until release (FGY_HOLD: until release) */
void fg_cand_trig_lk(fg_cand_t *c, unsigned vel, uint32_t gate, const uint8_t *ov, unsigned mask);
void fg_cand_release(fg_cand_t *c);
void fg_cand_render(fg_cand_t *c, int32_t *out, unsigned n);
extern const char *const FGC_NAME[FGC_N];
extern const char *const FGC_LAB[FGC_N][FGC_NP];
extern const uint8_t FGC_DEF[FGC_N][FGC_NP];
extern const uint8_t FGC_ROLE[FGC_N];
extern const uint8_t FGC_RND[FGC_N][FGC_NP][2];   /* the RANDOM range of each knob: where it sounds good */
