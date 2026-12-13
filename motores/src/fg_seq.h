/* FM-1 sequencer: a 1:1 port of caja/worklet.js, in integers and inside a struct.
 * 8 tracks with their own length and speed, engine locks (0–7) and mix locks (8–11), automation,
 * condition / probability / ratchet / microtiming per step, per-track LFO, RANDOM per hit, 16 patterns,
 * chains and bar-synced mutes.
 *
 * The clock runs at 1/32 and each step is decided 2 ticks ahead. So that swing and rounding come out
 * identical to the worklet without float, time is exact: whole sample + a fraction with denominator
 * D = bpm·20000 (swing is b·swing·0.66/100, so every tick fits in multiples of 1/D).
 *
 * The host doesn't give the sequencer access to the engines: for each block it calls fg_seq_process() and gets
 * ordered events (hit, parameter, mix, mute…) with their sample inside the block; it renders up to
 * each one and applies it. That way the same C serves the FM-1, the web, a VST or the Move.
 *
 * One deliberate difference from the worklet: the LFO's RANDOM (S&H) draws from its own generator. In the
 * worklet it shares Math.random() with probability and the steps' RANDOM, and since it draws on every LFO cycle
 * (even if the shape isn't RANDOM), changing the LFO speed changed which steps played.
 * test/seq_compare.mjs proves the rest comes out identical, sample by sample. */
#pragma once
#include <stdint.h>

#define FG_SEQ_T 8                    /* pistas: 0 bombo, 1 caja, 2 metal, 3 perc, 4..7 sintes */
#define FG_SEQ_NS 32                  /* steps per track */
#ifndef FG_SEQ_NP
#define FG_SEQ_NP 16                  /* patrones */
#endif
#define FG_SEQ_NM 16                  /* models per track: each engine's place in the project (the synths go up to 16) */
#define FG_SEQ_QMAX 128               /* pending events (decided and not yet played) */
#ifndef FG_SEQ_CHAIN
#define FG_SEQ_CHAIN 64                 /* (the CHAIN view: 16 rows with repeats, unrolled) */
#endif
#define FG_SEQ_PRE 65
#define FG_NONE 255u                  /* no lock / no automation */

enum { FG_COND_ALWAYS = 0, FG_COND_FILL = 10, FG_COND_NOFILL = 11 };
/* a step's automation: the value of knob i (FG_NONE if it has none); putting a third replaces the second */
#define FG_AU_GET(st, i) ((st)->au[0] == (i) ? (st)->au[1] : (st)->au[2] == (i) ? (st)->au[3] : FG_NONE)   /* 1..9: 1:2 2:2 1:3 2:3 3:3 1:4 2:4 3:4 4:4 */
enum { FG_SPD_HALF, FG_SPD_1, FG_SPD_2 };
enum { FG_SEQ_REP4 = 1u << 0, FG_SEQ_REP8 = 1u << 1, FG_SEQ_SOLOPERC = 1u << 2, FG_SEQ_NOKICK = 1u << 3 };
enum { FG_LFO_SIN, FG_LFO_TRI, FG_LFO_SAW, FG_LFO_SQR, FG_LFO_SH };

typedef struct {
    /* (packed in 3 bytes instead of 5: it's 4096 steps, 8 KB of RAM. It's saved field by field, so the
     * projects and the app's protocol don't change) */
    uint8_t v : 2, c : 4;             /* 0 off, 1 hit, 2 accent; condition 0..11 */
    uint8_t p : 7;                    /* probabilidad 0..100 (100 = siempre) */
    int8_t r : 4, u : 4;              /* ratchet 1..4; micro −8..+7 sixteenths of the step */
    uint8_t lk[12];                   /* locks: 0..7 engine (0 on a synth = relative NOTE, 64 = unmoved), 8..11 mix */
    uint8_t au[4];                    /* recorded automation (up to 2 knobs per step): index, value, index, value */
} fg_step_t;

typedef struct {
    fg_step_t st[FG_SEQ_NS];
    uint8_t len, spd;                 /* largo 1..32; velocidad FG_SPD_* */
} fg_track_t;

typedef struct { fg_track_t tr[FG_SEQ_T]; } fg_pattern_t;

/* ---- events the host consumes ---- */
enum {
    FG_EV_TRIG,                       /* hit: t, vel, mask + lk[] already in engine values, len = gate in samples */
    FG_EV_PRE,                        /* the snare starts to grow: len samples before the hit */
    FG_EV_PARAM,                      /* engine parameter: t, a = model, b = index, v = value */
    FG_EV_MIX,                        /* mix strip: t, b = index (FGX_*), v = value */
    FG_EV_MUTE,                       /* mutes: a = mute mask, b = solo mask */
    FG_EV_STEP,                       /* for the interface: track t passed through step s */
    FG_EV_PAT,                        /* for the interface: a = current pattern, b = queued (255 = none), v = position in the chain */
    FG_EV_KIT,                        /* pattern a starts: its sound enters the engines at this sample */
};
enum { FG_EVF_FIRST = 1u << 0, FG_EVF_MANUAL = 1u << 1, FG_EVF_LFO = 1u << 2, FG_EVF_AUTO = 1u << 3 };

typedef struct {
    uint16_t at;                      /* sample inside the block (0..n) */
    uint8_t kind, t, s, a, b, v, flags, vel;
    uint16_t mask;
    uint8_t lk[8];
    int32_t len;
} fg_seq_ev_t;

/* pending event: keeps its exact time and copies what it needs from the step (the pattern may change before) */
typedef struct {
    uint32_t s, f;                    /* sample + fraction in 1/D */
    uint8_t kind, t, st, vel, first, r0;
    uint8_t lk[12], au[8];
    uint8_t mute, solo;
    int32_t len;
} fg_seq_q_t;

typedef struct {
    fg_pattern_t pat[FG_SEQ_NP];

    /* what the sequencer needs to know about the sound */
    uint32_t sr;
    uint8_t model[FG_SEQ_T];
    uint8_t pbase[FG_SEQ_T][FG_SEQ_NM][8];   /* knob values: base for relative locks, RANDOM and LFO */
    uint8_t mix[FG_SEQ_T][4];
    uint8_t lfo[FG_SEQ_T][4];         /* destino, velocidad, profundidad, forma */
    uint8_t azar[FG_SEQ_T], ahead[FG_SEQ_T];
    int8_t transp;
    uint8_t bpm, swing, fill, playing, muteq, perf;

    /* pattern and chain */
    uint8_t cur, chain[FG_SEQ_CHAIN], nchain, chainpos;
    int16_t queued;

    /* reloj */
    uint32_t D, dt_q[2], dt_r[2], sd_q[3], sd_r[3];   /* tick with swing (+, −) and step duration by speed */
    uint32_t clock, tick, patTick, tickS, tickF;
    int16_t pos[FG_SEQ_T], repA[FG_SEQ_T];
    int32_t repK[FG_SEQ_T];
    uint32_t loops[FG_SEQ_T];
    uint8_t mixLocked[FG_SEQ_T];

    /* mutes */
    uint8_t mute, solo, pend_mute, pend_solo, pend;

    /* LFO */
    uint32_t lfoPh[FG_SEQ_T], lfoInc[FG_SEQ_T];
    int32_t lfoSH[FG_SEQ_T];
    int16_t lfoLastD[FG_SEQ_T], lfoLastV[FG_SEQ_T];
    /* the second LFO (if it points at the same knob as the first, they add) */
    uint8_t lfo2[FG_SEQ_T][4];
    uint32_t lfo2Ph[FG_SEQ_T], lfo2Inc[FG_SEQ_T];
    int32_t lfo2SH[FG_SEQ_T];
    int16_t lfo2LastD[FG_SEQ_T], lfo2LastV[FG_SEQ_T];
    /* per track: transpose (semitones for synths, PITCH units for percussion), human, density */
    int8_t ttr[FG_SEQ_T];
    uint8_t hum[FG_SEQ_T], dens[FG_SEQ_T];

    uint32_t rng, lfo_rng;

    /* cola */
    fg_seq_q_t q[FG_SEQ_QMAX];
    uint16_t nq;
    int32_t pre[FG_SEQ_PRE];
    uint8_t npre;
    fg_seq_ev_t now[24];              /* what happened between blocks (mute at once, LFO restored…) */
    uint8_t nnow;

    /* each pattern's sound: when one starts, on_kit puts its sound into what the sequencer knows (at the
     * exact moment, before its first steps) and FG_EV_KIT goes out for the engines */
    void (*on_kit)(void *ctx, unsigned pat);
    void *kit_ctx;
} fg_seq_t;

void fg_seq_init(fg_seq_t *q, uint32_t sr, uint32_t seed);
void fg_seq_clear_track(fg_track_t *tr);
/* One block of n samples: writes up to cap ordered events into out and returns how many. */
int fg_seq_process(fg_seq_t *q, unsigned n, fg_seq_ev_t *out, int cap);
/* Samples per 1/16 step for fg_mix_tempo (rounded) */
uint32_t fg_seq_step_samples(const fg_seq_t *q);
/* Final values of the 8 knobs for a hit (base + locks): for the visuals */
void fg_seq_params(const fg_seq_t *q, unsigned t, unsigned mask, const uint8_t *lk, uint8_t *out);

/* what are messages in the worklet */
void fg_seq_play(fg_seq_t *q, int on);
void fg_seq_tempo(fg_seq_t *q, unsigned bpm);
void fg_seq_swing(fg_seq_t *q, unsigned swing);
void fg_seq_param(fg_seq_t *q, unsigned t, unsigned m, unsigned i, unsigned v);   /* the host already moved the engine */
void fg_seq_model(fg_seq_t *q, unsigned t, unsigned m);
void fg_seq_mix(fg_seq_t *q, unsigned t, unsigned i, unsigned v);
void fg_seq_lfo(fg_seq_t *q, unsigned t, const uint8_t v[4]);
void fg_seq_mutes(fg_seq_t *q, unsigned mute, unsigned solo, int now);   /* now = 0: on the bar if muteq */
void fg_seq_perf(fg_seq_t *q, unsigned seqflags);
void fg_seq_fill(fg_seq_t *q, int on);
void fg_seq_queue(fg_seq_t *q, unsigned p);
void fg_seq_chain(fg_seq_t *q, const uint8_t *list, unsigned n);
/* a hand-played note: key goes in the event (a) to release it later; hold > 0: its gate in samples */
void fg_seq_lfo2(fg_seq_t *q, unsigned t, const uint8_t v[4]);
/* a hand-played note at an exact sample (the arpeggiator) */
void fg_seq_note_at(fg_seq_t *q, unsigned t, unsigned vel, const uint8_t lk[8], int32_t gate, uint32_t at);
/* SCL page 2: i 1 TRANSPOSE (64 = 0), 2 HUMAN, 3 DENSITY (127 = all steps) */
void fg_seq_track2(fg_seq_t *q, unsigned t, unsigned i, unsigned v);
void fg_seq_audition(fg_seq_t *q, unsigned t, unsigned vel, const uint8_t lk[8], unsigned key, int32_t hold);
