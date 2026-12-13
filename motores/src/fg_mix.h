/* Mixer and effects: 8 mono tracks -> volume, pan, sends to delay and reverb; master bus with
 * DJ filter, drive, compressor and limiter; performance FX that can be held several at once. */
#pragma once
#include <stdint.h>
#include "fg_dsp.h"

#define FG_TRACKS 8
#ifndef FG_DLY_HALF
#define FG_DLY_HALF 1                     /* 1: the delay runs at 22 kHz: twice the time for the same memory, echoes without >11 kHz */
#endif
#ifndef FG_DLEN
#define FG_DLEN 16384u                    /* delay per side (power of 2): 0.74 s at 22 kHz (FG_DLY_HALF) */
#endif

enum { FGX_VOL, FGX_PAN, FGX_DLY, FGX_REV, FGX_FILT, FGX_WIDTH, FGX_SAT, FGX_DUCK, FGX_STRIP };   /* per track, 0..127 */
#define FGX_WD 256                        /* WIDTH: a short delay of the track to one side (up to 5.8 ms) */
enum { FGF_DTIME, FGF_DFB, FGF_DTONE, FGF_RSIZE, FGF_RTONE, FGF_FILT, FGF_DRIVE, FGF_COMP, FGF_N };   /* maestro */
enum {                                    /* performance FX (bits): several at once */
    FGP_LP = 1u << 0, FGP_HP = 1u << 1, FGP_BITS = 1u << 2, FGP_GATE = 1u << 3,
    FGP_THROW = 1u << 4, FGP_FREEZE = 1u << 5, FGP_RISER = 1u << 6,
    /* tape-like: they read from what just sounded */
    FGP_STUT16 = 1u << 7, FGP_STUT32 = 1u << 8, FGP_REV = 1u << 9, FGP_HALF = 1u << 10, FGP_BRAKE = 1u << 11,
};
#define FGP_TAPE (FGP_STUT16 | FGP_STUT32 | FGP_REV | FGP_HALF | FGP_BRAKE)
#ifndef FG_CAP
#define FG_CAP 16384u                     /* what just sounded: 0.37 s (power of 2) */
#endif

typedef struct {
    uint8_t v[FGX_STRIP], mute, solo;
    uint16_t ff_t;                        /* the filter's target; ff reaches it per block (no zipper). It's in the padding: costs no RAM */
    fg_svf_t sv;                          /* the track's FILTER (64: open); its cutoff and damping */
    int32_t ff, fq;
    int32_t pgl, pgr, psd, psr;           /* pan and sends of the previous block: they glide (no zipper) */
    int32_t xrev;                         /* extra send to the reverb requested by the engine (TEXTURE: WASH), Q15 */
    int16_t wd[FGX_WD];
    uint8_t ww;
    int32_t gain;                         /* current gain Q15 (no jumps) */
    int32_t mgain;                        /* mute / solo, Q15 without jumps: applied to the track itself (so it comes out silent over USB) */
    int32_t peak;                         /* post-fader peak of the last block: for the visuals */
} fg_strip_t;

#ifndef FG_REV_HALF
#define FG_REV_HALF 1                     /* 1: the reverb runs at 22 kHz: half the CPU and memory, tail without >11 kHz */
#endif
#define FG_REV_DIV (FG_REV_HALF ? 2 : 1)

typedef struct {
    int16_t buf[1557 / FG_REV_DIV];
    uint16_t len, pos;
    int32_t lp;
} fg_comb_t;
typedef struct { int16_t buf[579 / FG_REV_DIV]; uint16_t len, pos; } fg_ap_t;

typedef struct {
    fg_strip_t st[FG_TRACKS];
    uint8_t fx[FGF_N];
    uint32_t perf;
    uint8_t pk[12][2];                    /* knobs of each performance effect (bit FGP_*): 64 = as usual */
    uint32_t dlen, dpos, step, dlen_t;    /* delay: length in samples (the tempo sets it; dlen moves toward dlen_t gradually: no click) */
    int16_t dl[FG_DLEN], dr[FG_DLEN];
    int32_t dlpl, dlpr;
    int16_t dhl, dhr;                     /* high-pass (~100 Hz) on the delay feedback */
    int32_t drv;                          /* master bus drive of the previous block (it glides) */
    int32_t dacc, dpl, dpr, dcl, dcr;     /* half-rate delay: accumulated input, previous and current output */
    uint8_t dph;
    fg_comb_t cl[4], cr[4];
    fg_ap_t al[2], ar[2];
    int32_t racc, rpl, rpr, rcl, rcr;     /* half rate: accumulated input, previous and current output */
    int16_t rpd[512]; uint16_t rpdw;      /* reverb pre-delay (up to 23 ms, with SIZE) */
    uint32_t rlfo;                        /* the slow sway of one comb per side: the tail doesn't sound metallic */
    uint8_t rph;
    fg_svf_t fl, fr;                      /* filtro DJ */
    int32_t ff, fq, fmode, fsweep;        /* coeficiente, 1/Q, -1 pasabajos / 0 nada / 1 pasaaltos */
    int32_t comp_env, comp_gain, comp_thr;
    int32_t pump_env;                     /* kick envelope: ducks the others */
    uint32_t gate_len, gate_pos;          /* GATE: medio dieciseisavo encendido, medio apagado */
    uint32_t crush_cnt; int32_t crush_l, crush_r;
    int32_t dc_l, dc_r;                                   /* master bus DC blocker (Q8) */
    int32_t lim_l[FG_BLOCK], lim_r[FG_BLOCK];             /* final limiter: one block of lookahead (2.9 ms) */
    int32_t lim_g, lim_pk;                                /* its gain (Q15) and the peak of the block it's waiting on */
    uint16_t lim_w;
    fg_svf_t rs; uint32_t riser_t; int32_t riser_amp, riser_f;
    uint32_t frz_t;                       /* FREEZE: samples since it was turned on (the first ~90 ms go into the reverb) */
    uint32_t seed;
    int16_t capl[FG_CAP / 2u], capr[FG_CAP / 2u];   /* tape: at 22 kHz (the average of each pair of samples) */
    int32_t cpl, cpr;
    uint32_t capw, anchor, loop_len;
    uint64_t rpos;                        /* Q32.32 read head (relative to the anchor) */
    int32_t speed, xf;                    /* Q16 speed, live mix -> tape Q15 */
    uint32_t tape_prev;
} fg_mix_t;

void fg_mix_init(fg_mix_t *m);
void fg_mix_strip(fg_mix_t *m, unsigned track, unsigned which, unsigned v);
void fg_mix_mute(fg_mix_t *m, unsigned track, unsigned mute, unsigned solo);
void fg_mix_fx(fg_mix_t *m, unsigned which, unsigned v);
void fg_mix_tempo(fg_mix_t *m, uint32_t step_samples);   /* samples per sixteenth: sets delay and gate */
void fg_mix_perf(fg_mix_t *m, uint32_t flags);
/* in[t]: FG_BLOCK mono samples per track; outputs stereo in outl/outr */
void fg_mix_xrev(fg_mix_t *m, unsigned t, int32_t v);
/* a performance effect's two knobs (bit: the bit number of FGP_*) */
void fg_mix_perfk(fg_mix_t *m, unsigned bit, unsigned i, unsigned v);   /* extra send to the reverb requested by the track's engine */
void fg_mix_render(fg_mix_t *m, int32_t *const in[FG_TRACKS], int32_t *outl, int32_t *outr, unsigned n);
void fg_mix_tape(fg_mix_t *m, int32_t *outl, int32_t *outr, unsigned n);
/* the final limiter (after the tape): looks one block ahead, lowers the gain before the peak and raises it
 * slowly; so nothing gets clipped in fg_clamp16. Adds 2.9 ms of latency to the stereo output */
void fg_mix_limit(fg_mix_t *m, int32_t *outl, int32_t *outr, unsigned n);   /* after render */
