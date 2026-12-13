/* Tracks 5..8 · SYNTHS: eight engines, each track picks one with ALGORITHM.
 * SH:        NOTE WAVE SUB CUTOFF | RESO ENV SHAPE LEVEL
 *   the SH-101 / S-1: saw -> square -> pulse -> PWM, sub −1/−2 oct, 4-pole filter and an ADSR (SHAPE: pluck,
 *   bass, lead, pad). Electro basses, leads, bleeps, stabs.
 * ACID:      NOTE CUTOFF RESO ENV | DECAY GRIT GLIDE LEVEL
 *   saw or square (or rough sync) through a 24 dB ladder filter that saturates inside; accent and glide.
 * FM:        NOTE RATIO INDEX FEEDBACK | HIT DECAY GROWL LEVEL
 *   techno FM: feedback up to chaos, pitch and index jump on the hit, folding and saturation.
 * STRINGS:   NOTE DETUNE BRIGHT CHORUS | ATTACK RELEASE SUB LEVEL
 *   pad of three detuned saws and a sub, soft low-pass and chorus: fills the mix.
 * The racks (an engine with its effects; the 8 knobs are its macros):
 * TEXTURE:   NOTE SAMPLE POSITION MOTION | BRIGHT WASH RELEASE LEVEL
 *   textures made elsewhere and stored in flash (fg_samples), tuned, undulating, filtered, sent to the reverb.
 * DRONE:     NOTE BEAT SHAPE MOTION | BRIGHT ENSEMBLE SATURATE LEVEL
 *   oscillators that beat and drift slowly, chorus and saturation; slow in and slow out.
 * DUB:       NOTE TYPE CUTOFF DECAY | ECHO TIME DIRT LEVEL
 *   chord stab with its tape echo (one per machine: the first synth on DUB; the others have no echo of their own).
 * RESONATOR: NOTE MATERIAL DECAY BOW | BRIGHT SYMPATHY MOTION LEVEL
 *   six tuned modes (string, bar, bell, glass) excited by a hit and a bow; sympathy that sustains them.
 * SAMPLE:    TUNE SAMPLE START DECAY | CUTOFF CRUSH MODE LEVEL
 *   the one for all 8 tracks (fg_samp.h); TUNE is the note: the keys play it chromatically. Two voices.
 * Paraphony: on STRINGS, TEXTURE and DRONE the held keys enter the same voice (up to 4 notes through one filter
 * and one envelope): it sounds like a big chord and costs almost as much as one voice.
 * Polyphony: up to FGY_VOICES notes per track (the sequencer and the keyboard overlap; the keyboard or
 * MIDI note sounds while it's held). ACID (glide) stays mono with two slots. */
#pragma once
#include <stdint.h>
#include "fg_dsp.h"
#include "fg_samp.h"

enum { FGY_SH, FGY_ACIDO, FGY_FM, FGY_CUERDAS, FGY_TEXTURA, FGY_DRON, FGY_DUB, FGY_RESONADOR, FGY_SAMPLE, FGY_MODELS };
#define FGY_GRAINS 8
#define FGY_VOICES 4
#define FGY_CHO 256                          /* the chorus of STRINGS and DRONE: 5.8 ms of line per track */
#define FGY_HOLD 0x7FFFFFFFu                 /* gate of a held note (until it's released) */
#define FGY_NP 8

typedef struct { uint8_t unused; } fg_synth_shared_t;      /* (it used to be the photo and the sample: gone now) */

typedef struct {
    uint8_t on, model, cnt, accent;
    uint8_t p[FGY_NP];
    uint16_t locked;                     /* parameters locked on this step: the knobs don't move them */
    int32_t note_q8, target_q8, gstep;   /* pitch (with glide) */
    uint32_t gate;                       /* samples until the note is released */
    int32_t amp, att, att_inc, kd, kr, rel;
    int32_t env, ke;                     /* modulation envelope (filter, gate, dcw, tension) Q30 */
    int32_t tens;                        /* SH: the sustain level of its ADSR (Q30) */
    uint32_t ph[3], inc[3], sph;
    int32_t y[4], dc;                    /* filtro escalera */
    fg_svf_t sv;
    int32_t hold;
    uint32_t gpos[FGY_GRAINS], gwinc[FGY_GRAINS], subph;   /* chord: phases and increments of its 8 oscillators; DRONE: its sub */
    int32_t fbz;
    uint8_t key;                         /* the key holding it (255: none); to release it */
    uint8_t nn, keys[4];                 /* paraphony (pads): the held notes sounding in this voice */
    int32_t cg; uint32_t cdt, crdt, cw;  /* what's computed every 16 samples (cutoff, BLEP, width, index): carries on between stretches */
    int16_t idx_s;                       /* smoothed cutoff (Q4; 0 = not started): 7-bit knobs don't give steps. It's in the padding */
    int32_t nq[4];
    uint32_t age, rng;
    union {                              /* (a voice plays a single model: they share space) */
        fg_smpv_t hd[3];                 /* TEXTURE: one head per note */
        struct { int32_t rz[6][2], rc[6][2]; };   /* RESONATOR: state and coefficients of its modes */
        fg_sampv_t smp;                  /* SAMPLE */
    };
} fgy_voice_t;
#define FGY_ECO 8192                         /* DUB's echo: 0.74 s at 11 kHz, 8 bits (dirty on purpose) */
typedef struct { int8_t b[FGY_ECO]; uint32_t w, acc, ph; int32_t lp, sum, last, prev; uint8_t sub; } fgy_eco_t;

typedef struct {
    uint8_t model, cur;
    uint8_t p[FGY_MODELS][FGY_NP];
    fgy_voice_t v[FGY_VOICES];
    int16_t cho[FGY_CHO];                /* the track's chorus / vibrato */
    uint32_t chw, chph;
    const fg_synth_shared_t *sh;
    int32_t last_q8;
    int32_t peak;
    uint8_t maxv;                        /* voices allowed now (the platform drops to 2 if the core can't keep up) */
    uint32_t age;
    uint32_t step;                       /* samples per sixteenth (DUB's echo runs in tempo) */
    fgy_eco_t *eco;                      /* DUB's echo, if this track has it (the platform provides it) */
    int32_t xrev;                        /* TEXTURE: how much reverb its WASH asks for (Q15; the mix adds it to the send) */
} fg_synth_t;

void fg_synth_init(fg_synth_t *s, const fg_synth_shared_t *sh, unsigned model);
void fg_synth_param(fg_synth_t *s, unsigned model, unsigned i, unsigned v);
void fg_synth_model(fg_synth_t *s, unsigned model);
/* key: the key holding it (gate = FGY_HOLD until fg_synth_release), 255 = sequencer note */
void fg_synth_trig(fg_synth_t *s, unsigned vel, const uint8_t *ov, unsigned mask, uint32_t gate, unsigned key);
void fg_synth_release(fg_synth_t *s, unsigned key);
/* no more than n voices sounding: the oldest extras are turned off quickly (they don't wait for their RELEASE) */
void fg_synth_limit(fg_synth_t *s, unsigned n);
unsigned fg_synth_voices(const fg_synth_t *s);
void fg_synth_render(fg_synth_t *s, int32_t *out, unsigned n);
