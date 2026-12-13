/* FM-1 visuals: a port of the screen from caja/index.html (draw, lifeOf, spawn, post2, renderMixer,
 * renderPatterns) to integers, on a 1-bit screen of any W×H (240×240 on the FM-1).
 *
 * Each track draws what sounds; its size follows its volume. It's drawn in 240×240 design coordinates
 * (the box's) onto an 8-bit intensity buffer of the screen's real size: the
 * trails live there, fading a little each frame. Then, in bands of 16 rows, the performance effects
 * and the 4×4 Bayer dither to 1 bit are applied: so the host only needs one band buffer for the LCD.
 *
 * Memory (the host provides it, no malloc): fg_vis_size(w, h, hist). At 240×240 that's 57.6 KB of intensity, 8.4 KB
 * of bands and 7.2 KB per history frame (repeat, stutter and reverse read from there). Without history those
 * effects are shown live.
 *
 * What is NOT here: the screen's text (knobs, names, step condition). The platform draws that with its own font
 * on top of the band. */
#pragma once
#include <stdint.h>

#define FG_VIS_ENTS 160
#define FG_VIS_BAND 16
#define FG_VIS_D 240                   /* side of the design space */

enum { FG_VIEW_VIS, FG_VIEW_MIX, FG_VIEW_PAT };
/* effects: the same bits as FGP_* in fg_mix.h, plus the sequencer's repeat ones */
enum { FG_VIS_REP4 = 1u << 12, FG_VIS_REP8 = 1u << 13 };

typedef struct {
    uint8_t t, m, p[8];
    uint16_t q[8], vq;                 /* p and speed as a Q8 fraction (0..256) */
    uint32_t seed, born;
} fg_vis_ent_t;

/* what the screen needs to know about the box on each frame */
typedef struct {
    uint32_t now_ms, perf;             /* perf: FGP_* | FG_VIS_REP4/8 */
    uint8_t view, bpm, sel, cur, queued;   /* queued: 255 = nada */
    uint16_t used;                     /* patterns with steps */
    uint8_t mix[8][4];
    uint8_t mute, solo, pend, has_pend;    /* pend: mutes waiting for the bar */
    uint8_t anim;                      /* 1 while something moves (playing, keys, knobs): the sigil animates; 0: it stands still */
    uint16_t morph1;                   /* the selected track's sigil driver + 1 (1..257); 0: none, its level drives it */
    uint16_t kmov[4];                  /* the knobs: K1 undulates, K2 lengthens the trails, K3 pixelates, K4 makes it glow (0..256) */
} fg_vis_ui_t;

typedef struct {
    uint16_t w, h, hist_n, stride;
    uint16_t xm[FG_VIS_D + 1], ym[FG_VIS_D + 1];   /* where each design pixel starts on screen */
    uint8_t *buf, *hist, *sa, *sb, *row;

    fg_vis_ent_t ents[FG_VIS_ENTS];
    uint16_t nents;
    int32_t level[8];                  /* Q15, with decay */
    uint8_t mute, solo;

    uint32_t rng, last_ms, brk, beat_ph;

    /* history and what the frame leaves said for the bands */
    uint16_t hp, hn, loop_n, loop_fr, loop_base;
    uint8_t loop_id, view;
    int16_t push_slot, src_slot;
    uint32_t perf, riser_seed;
    uint8_t gate_off;
    uint16_t kmov[4];
    uint32_t kph;
    int16_t mor;                       /* the sigil's morph, smoothed */
    uint32_t sph;                      /* the sigil's animation phase (it only advances while anim) */
    uint8_t tex, dash;                 /* the texture of the synth being drawn (0 solid, 1 dotted, 2 striped, 3 double) and the kick's dotted ring */
    int16_t clip0, clip1;              /* the synth's column (design x; clip1 = 0: no column) */
} fg_vis_t;

uint32_t fg_vis_size(unsigned w, unsigned h, unsigned hist);
void fg_vis_init(fg_vis_t *v, void *mem, unsigned w, unsigned h, unsigned hist, uint32_t seed);

/* a hit (FG_EV_TRIG with FG_EVF_FIRST or MANUAL): p are the 8 knobs already with locks (fg_seq_params) */
void fg_vis_hit(fg_vis_t *v, unsigned t, unsigned m, unsigned vel, const uint8_t p[8], uint32_t now_ms);
void fg_vis_level(fg_vis_t *v, unsigned t, int32_t peak);      /* the track's post-fader peak, Q15; every ~4 blocks */

/* one frame: trails, live hits, view; then fg_vis_band() for y0 = 0, 16, 32… */
void fg_vis_frame(fg_vis_t *v, const fg_vis_ui_t *ui);
/* rows ≤ 16 rows from y0 (a multiple of 8) at 1 bit, MSB first, (w + 7) / 8 bytes per row */
void fg_vis_band(fg_vis_t *v, unsigned y0, unsigned rows, uint8_t *out);
