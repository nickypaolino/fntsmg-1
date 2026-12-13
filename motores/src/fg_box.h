/* The box: the FM-1's whole groovebox in portable C (a port of caja/index.html + caja/worklet.js).
 * Two sides, like the page and its worklet:
 *   audio     fg_box_audio() in the audio callback: sequencer, 8 engines, mix. The synths can go on
 *             another core (fg_core1_run/wait, provided by the platform).
 *   interface fg_box_button/key/enc/tick in the main loop; fg_box_leds() and fg_box_frame()/fg_box_band()
 *             for the lights and the screen.
 * The interface talks to the audio through a message queue (like postMessage) and the audio answers with hits,
 * positions and levels. The patterns live only once (in the sequencer) and the interface edits them in place:
 * a step is a byte, and what moves many bytes (copy, load) pauses the audio for one block.
 * The platform provides: fg_core1_run/wait (another core or nothing), and in fg_box_t the save functions and the clock. */
#pragma once
#include <stdint.h>
#include "fg_kick.h"
#include "fg_snare.h"
#include "fg_metal.h"
#include "fg_perc.h"
#include "fg_synth.h"
#include "fg_cand.h"
#include "fg_mix.h"
#include "fg_seq.h"
#include "fg_vis.h"
#include "fg_usr.h"

/* buttons, in the order of the FM-1's labels (the same as Felucca panel.c) */
enum { FB_FX, FB_SCL, FB_ENV, FB_LFO, FB_EDIT, FB_GLO, FB_HOME, FB_SAVE, FB_ARP, FB_SEQ, FB_PLAY, FB_REC,
       FB_OCTDN, FB_OCTUP, FB_NBTN };
/* knobs: the three on top and the four sound ones */
enum { FE_SELECT, FE_ALGO, FE_PRESET, FE_K1, FE_K2, FE_K3, FE_K4, FE_NENC };
#define FBX_KEYS 27                         /* keys F3..G5: 16 white (steps) and 11 black */
#define FBX_SLOTS 16                        /* project slots (SAVE + white key) */
#define FBX_UPRE 32                         /* sounds saved inside a project (the old ones: when opened they move to the bank) */
#define FBX_UBANK 96                        /* the user's sound bank: one for all projects (more doesn't fit in RAM with 8 USB tracks) */
#define FBX_UBANK_SLOT (FBX_SLOTS + 1)      /* its slot in memory */
#define FBX_DEV_SLOT (FBX_SLOTS + 2)        /* the device's settings (language): separate from the projects */
#define FBX_PROJ_MAX 8180u                  /* what fits in a project slot (8 KB minus the header) */
#define FBX_AUTO_MAX 16372u                 /* the autosave (16 KB): a project that didn't fit in a slot does fit here */
#define FBX_NP FG_SEQ_NP
#define FBX_NM FG_SEQ_NM                    /* engines per track (the synths have 10) */

/* pages: one tap opens the button's page over whatever there is; another tap, its second page. ENV, FX, CHAIN,
 * PATTERNS and SLOTS keep the white keys (mutes, effects, rows, patterns, slots); on the others the
 * white keys are steps (SEQ) or notes (ARP) */
enum { PG_EDIT, PG_ENV, PG_FX, PG_SCL, PG_LFO, PG_GLO, PG_CHAIN, PG_ARP, PG_PASO, PG_PATS, PG_SLOTS, PG_N };
enum { BK_MUTE = 8, BK_COPY = 9, BK_PASTE = 10 };  /* the three black keys on top: holding them changes what the others do */
#define FBX_PERF_FILL 15                    /* the performance FX that is FILL (white key 16) */

typedef struct { uint8_t type, t, a, b; int32_t v; } fbx_msg_t;
typedef struct { uint8_t t, m, vel, p[8]; } fbx_hit_t;
typedef struct { uint8_t key, m; char name[11]; uint8_t p[8]; } fbx_upre_t;   /* key = pista; m = modelo */
/* a synth's arpeggiator (audio side): the held keys and where it is */
typedef struct {
    uint8_t on, cfg[4], cfg2[4], n, keys[16], lks[16], pos, up, held, rep, cnt, last;
    uint32_t next, lastk;
    int32_t rx;                             /* REC: the tick of the last recorded note (one per step) */
} fbx_arp_t;
#define FBX_UNDO_N 6                        /* undo: saved states (the tracks' sound + the pattern) */
#define FBX_UNDO_SZ 1392                    /* (without the knobs of engines that aren't sounding: the patterns fit almost as before in 2048) */

/* the project: everything that's saved (the patterns are in the sequencer) */
typedef struct {
    uint8_t model[8], p[8][FBX_NM][8], mix[8][4], fx[8], lfo[8][4], azar[8];
    uint8_t bpm, swing, scale, muteq, cur;
    int8_t transp;
    uint8_t eu[FBX_NP][8][2];               /* euclidiano: golpes, rotar */
    uint8_t has_hand[FBX_NP];               /* bit t: there are hand-made steps saved for HITS at 0 */
    uint8_t hand[FBX_NP][8][32];
    uint8_t edited[8][FBX_NM][8];           /* PRESETS: your version, first in the list */
    uint16_t has_edited[8];
    uint8_t crow[16], crep[16], chain_on;   /* CHAIN: pattern of each row (255 = empty), times, whether it plays */
    uint8_t reloj, rsv_clk, mnotes;         /* MIDI: CLOCK 0 no, 1 in, 2 out, 3 in and out (up to v6: in and out in two bytes); notes 0 no, 1 in, 2 out, 3 both */
    uint8_t mix2[8][4];                     /* ENV page 2: FILTER (64 open: below lows, above highs), RESO, SATURATE, SIDECHAIN */
    uint8_t scl2[8][4];                     /* SCL page 2: (SHIFT isn't saved), TRANSPOSE (64 = 0), HUMAN, DENSITY */
    uint8_t lfo2[8][4];                     /* LFO page 2: the second LFO (target, speed, depth, shape) */
    uint8_t arp[8][4], arp_on;              /* ARP: modo, velocidad, octavas, sostener; bit t: prendido */
    uint8_t arp2[8][4];                     /* ARP page 2 (v8): LENGTH (64 = as usual), REPEAT (0 = each note once), PROBABILITY, ACCENT */
} fbx_song_t;
/* the song up to v8 (0.10 before the new engines): 11 engines per track. It's read and converted to the current one */
const char *fbx_model_name(unsigned t, unsigned m);   /* the name of an engine of track t (with the "\1" mark) */
#define FBX_NM8 11
typedef struct {
    uint8_t model[8], p[8][FBX_NM8][8], mix[8][4], fx[8], lfo[8][4], azar[8];
    uint8_t bpm, swing, scale, muteq, cur;
    int8_t transp;
    uint8_t eu[FBX_NP][8][2];
    uint8_t has_hand[FBX_NP];
    uint8_t hand[FBX_NP][8][32];
    uint8_t edited[8][FBX_NM8][8];
    uint16_t has_edited[8];
    uint8_t crow[16], crep[16], chain_on;
    uint8_t reloj, rsv_clk, mnotes;
    uint8_t mix2[8][4];
    uint8_t scl2[8][4];
    uint8_t lfo2[8][4];
    uint8_t arp[8][4], arp_on;
    uint8_t arp2[8][4];
} fbx_song_v8_t;
#define FBX_SONG_V7 (sizeof(fbx_song_v8_t) - 32u)  /* the song up to v7 (without arp2) */

/* a pattern's sound: each track's engine with its 8 knobs, the mix, the LFOs, SCL page 2, RANDOM and the ARP.
 * The song (fbx_song_t) always has the one of the pattern in view; the knobs of the other engines are shared by all */
typedef struct {
    uint8_t model[8], kp[8][8], mix[8][4], mix2[8][4], lfo[8][4], lfo2[8][4], scl2[8][4], azar[8];
    uint8_t arp[4][4], arp2[4][4], arp_on;
} fbx_kit_t;

typedef struct {
    char label[44], value[28];
    int16_t bar;                            /* 0..256, −1 without a bar */
    uint32_t until;
} fbx_ov_t;

typedef struct fg_box {
    /* ---------------- audio ---------------- */
    fg_kick_t K; fg_snare_t SN; fg_metal_t MT; fg_perc_t PC; fg_synth_t SY[4];
    fg_cand_t CA[8];                        /* the new 0.10 engines (fg_cand.h): one per track, the one that's chosen */
    fg_metal_t MT2;                         /* PLATE on the PERC track (the METAL one stays in MT) */
    fg_mix_t MX;
    fg_seq_t Q;
    fg_seq_ev_t ev[96];
    int nev;
    int32_t trk[8][FG_BLOCK], outl[FG_BLOCK], outr[FG_BLOCK];
    uint32_t blocks, perf_seq;
    volatile uint8_t pause_req, pause_ack;
    /* cola interfaz -> audio */
    fbx_msg_t mq[192];
    volatile uint16_t mq_w, mq_r;
    uint8_t chain_buf[FG_SEQ_CHAIN];
    /* audio -> interfaz */
    fbx_hit_t hq[32];
    volatile uint16_t hq_w, hq_r;
    volatile int16_t pos[8];
    volatile uint8_t a_cur, a_queued, a_chainpos, a_mute, a_solo, a_playing;
    volatile int32_t level[8];
    /* outgoing MIDI clock: 24 ppqn pulses the platform sends (and start/stop) */
    /* outgoing MIDI (notes): USB-MIDI packets the platform sends from the audio callback */
    uint32_t mo[64];
    volatile uint16_t mo_w, mo_r;
    uint8_t off_note[8], mclk_out, mnotes_out;   /* (audio-side copies of the MIDI configuration) */
    int32_t off_left[8];
    volatile uint16_t clk_pulses;
    volatile uint8_t clk_start, clk_stop;
    uint32_t clk_acc;
    /* incoming MIDI clock (audio side: fg_box_clock): measured tempo and phase locked on each eighth note */
    uint8_t ck_in, ck_on, ck_have;
    volatile uint8_t a_ext_play, a_bpm;     /* for the interface: 1 started / 2 stopped; the outside tempo */
    uint32_t ck_n, ck_cnt, ck_avg;          /* pulses since the start; measured; average interval (samples, Q8) */
    int32_t ck_last;
    volatile int32_t ck_err;                /* the last corrected offset (samples; + = we were late) */
    volatile uint32_t ck_fix, ck_snap;
    fbx_arp_t ar[4];
    fgy_eco_t eco;                          /* DUB's tape echo: from the first synth track that uses it */
    int32_t apos;                           /* the arpeggiator: where it is (ticks Q8) */
    uint8_t aplay;
    uint8_t arec;                           /* the arpeggio recorded notes (the audio announces it; the interface marks changes) */
    /* held notes: the ones released at the end of the block (after their hit sounded) */
    uint8_t noff[32][2], n_noff, maxv;
    uint32_t v_blk;
    uint32_t blk_ticks;                     /* how long a block lasts in fg_now units (0: not measured; always 4 voices) */
    /* how long each part takes (fg_now units) */
    uint32_t t_core0, t_core1, t_wait, t_total, t_max, t_core0_max, t_core1_max;
    uint32_t t_avg, t_n, late;

    /* ---------------- interfaz ---------------- */
    fbx_song_t s;
    fbx_kit_t kit[FBX_NP];                  /* each pattern's sound (the audio reads it when the pattern changes) */
    uint16_t kit_own;                       /* patterns with their own sound (an empty one without its own sound takes the one that's playing) */
    uint8_t sel, page, pn, seqmode, rec, sp, playing, chainpos;
    int8_t oct;
    uint8_t mute, solo, pend, has_pend;     /* masks per track; pend: what will be after the bar */
    uint16_t down;                          /* botones sostenidos */
    uint16_t wdown, bdown;                  /* held white and black keys */
    uint8_t hw[16], nhw;                    /* held white keys, in order */
    uint8_t kt[16];                         /* PLAY: the track each white key sounded (to release it on the same one) */
    uint16_t used_btn, used_w;              /* already used as a modifier: on release it doesn't do its own thing */
    uint16_t perf, latch, perf_held;        /* performance FX (per white key): sounding, latched, pressed */
    uint16_t note_w;                        /* white keys that played a note (on release, it's released) */
    uint16_t arp_w;                         /* of those, the ones that went to the arpeggiator (the end goes to the same side) */
    uint32_t marp[4][4];                    /* MIDI: each synth's notes that went to the arpeggiator */
    uint8_t a_model[8];                     /* (audio) the engine each track has */
    uint8_t copy_pat;                       /* COPY: the pattern of the copied track */
    fg_step_t copy_st;                      /* COPY: the copied step */
    uint8_t at_home;                        /* HOME took it to the visual: another tap opens the PATTERNS */
    /* SLOTS and PATTERNS: what asks for confirmation (the same white key again with the same gesture). It blinks, and the notice
     * stays while it can be confirmed: up to 4 s after releasing the white key */
    uint8_t arm, arm_i, arm_up;             /* what (FBA_*), on which white key, already released */
    uint8_t hold_what, hold_i;              /* Projects: what a 1 s hold of a white key will do (FBA_*; 0: nothing) and on which */
    uint32_t hold_ms;
    uint32_t arm_ms;
    uint8_t proj_slot, pdirty;              /* the project slot (+1; 0: none) and whether it changed since it was opened or saved */
    char pname[13], pname_prev[13];         /* the project's name (two words, up to 12 characters) and the one PRESET replaced */
    uint8_t slot_sel;                       /* Projects: the slot SELECT points at (its details show below the grid) */
    struct { char name[13]; uint8_t npat, tmask; uint16_t bpm; } sidx[FBX_SLOTS];   /* what each slot holds (read at boot; bpm 0: an old project, no details yet) */
    uint8_t fl_pend, fl_i, fl_src;          /* save, delete or paste a slot by tapping: done on stop (FBA_*) */
    uint8_t save_open;                      /* SAVE opened the SLOTS when pressed: on release it doesn't go back */
    uint8_t keyled;                         /* GLO page 3: keys 0 by state, 1 off dim, 2 all on, 3 dim only 1/5/9/13 */
    uint8_t avisos, ubic, tip_seen;         /* GLO page 3: notices 0 short, 1 long, 2 fixed; the location strip; the gestures notice already appeared */
    uint32_t idle_ms, rest_ms;              /* the last thing touched; the last hit of the idle screen */
    int32_t batt;                           /* the battery (the platform: ADC reading, 0 = unknown) */
    uint32_t batt_ms, batt_low_ms;          /* the last battery notice; since when it's been low */
    uint8_t batt_shown;                     /* the level of the last notice (if it goes from low to empty, it's announced right then) */
    uint16_t hold_k[4];                     /* HOLD without ARP: the white keys that were released and keep sounding, per synth */
    uint8_t perf_last, pk[16][2];           /* the last effect touched and each one's knobs (K1, K2; 64 = as usual) */
    uint16_t kmov[4];                       /* how much K1..K4 just moved (0..256): the visual feels it */
    uint8_t home_list[16], nhome;
    int8_t copy_kind, copy_idx;             /* what's copied (stays until something else is copied): 0 nothing, 1 pattern, 2 step, 3 track */
    uint8_t fx_used, saved_preset, just_on, queued;
    uint32_t tap_btn[FB_NBTN], tap_step[32], tap_slot[FBX_SLOTS];
    uint32_t mix_t[8];                      /* ENV: a track's white key pressed (hold = solo) */
    uint8_t mix_armed;
    uint8_t cursor;
    uint8_t preset_idx[8][FBX_NM];
    fbx_upre_t upre[FBX_UPRE];
    uint8_t nupre;
    int32_t acc[4];                         /* knobs: fractional Q8 value in their context */
    uint32_t acc_key[4], enc_ms[FE_NENC];
    fbx_ov_t ov;
    char names[4][16];
    uint32_t names_until, big_until, msg_until;
    char msg[28];
    uint32_t now;                           /* ms */
    uint8_t dirty, save_slot_req, load_slot_req;
    uint16_t slots;                         /* slots with a saved project */
    uint8_t crow_cur, prev_page;            /* CHAIN: the chosen row; the page HOME returns to */
    uint32_t press_ms[FB_NBTN];             /* when each button was pressed (hold 1 s) */
    uint16_t long_done;                     /* already did its hold thing */
    uint32_t rtrk_sum;                      /* HOME + SCL: the footprint of the last random pattern and the track's length before it */
    uint8_t rtrk_t, rtrk_len;               /* (if the track stays the same, the next one starts from that length and not the one that came out) */
    uint32_t rng;
    uint32_t dirty_ms;
    uint32_t retry_ms;                      /* a write failed: don't retry before this (each attempt erases the flash) */
    /* undo / redo: each burst of changes that settles leaves a state; HOME + OCT− / OCT+ walk through them */
    uint8_t undo[FBX_UNDO_N][FBX_UNDO_SZ];
    uint16_t u_len[FBX_UNDO_N];
    uint8_t u_n, u_i, u_dirty;
    /* pantalla */
    uint32_t intro_t0;                      /* the startup: BobOS (fg_box_draw.c), ~2 s or until something is touched */
    uint8_t intro, intro_k;
    fg_vis_t vis;
    fg_vis_ui_t vui;
    uint8_t view;
    uint32_t band_sum[16];                  /* the last thing sent for each band: if unchanged, it isn't sent */
    /* mirror: hits also go to a queue the platform sends over USB (fg_box_mirror) */
    fbx_hit_t mh[16];
    uint8_t mh_w, mh_r, mirror;

    /* ---------------- plataforma ---------------- */
    /* saving: slot 0..FBX_SLOTS-1, FBX_SLOTS = autosave, FBX_UBANK_SLOT = sound bank, FBX_DEV_SLOT = device settings. They return 0 on success */
    int (*store_write)(unsigned slot, const void *data, uint32_t len);
    int (*store_read)(unsigned slot, void *data, uint32_t cap, uint32_t *len);
    int (*store_has)(unsigned slot);
    int (*store_info)(unsigned slot, uint32_t *len, uint32_t *crc);   /* (the app: slot LIST; 0 = empty) */
    uint32_t (*ms)(void);
    /* the app (PROTOCOLO.md, fg_box_proto.h): where the replies go out (F0..F7), the YOURS flash and the version */
    int (*sysex_out)(const uint8_t *p, unsigned n);
    const fg_usr_io_t *usr_io;
    const char *version;
} fg_box_t;

/* the platform: another core for the synths (1 = it took it) and a clock for measuring */
int fg_core1_run(void (*fn)(uint32_t), uint32_t arg);
int fg_core1_wait(void);
uint32_t fg_now(void);

void fg_box_init(fg_box_t *b, void *vis_mem, unsigned vis_w, unsigned vis_h, unsigned vis_hist, uint32_t seed);
/* audio: n <= FG_BLOCK interleaved stereo frames in int16 range */
void fg_box_audio(fg_box_t *b, int32_t *out, unsigned n);
/* interfaz */
void fg_box_button(fg_box_t *b, unsigned id, int down);
void fg_box_key(fg_box_t *b, unsigned k, int down);
extern const char *const fbx_tn[8];            /* the track names (the sigils) */
int fbx_morph(const fg_box_t *b, unsigned t);   /* the sigil's driver for a track: 0..256, or -1 (use the level) */
void fg_box_enc(fg_box_t *b, unsigned role, int steps);
void fg_box_tick(fg_box_t *b, uint32_t now_ms);
void fg_box_leds(fg_box_t *b, uint32_t *buttons, uint32_t *keys);
uint32_t fg_box_keys_half(const fg_box_t *b, uint32_t keys);   /* off keys that go at half light (per GLO KEYS; keys = what fg_box_leds returned) */
uint32_t fg_box_leds_half(const fg_box_t *b);   /* page buttons at half light (the ones that aren't chosen) */
/* audio, before fg_box_audio: a clock byte (F8 FA FB FC) that arrived age samples before this block */
void fg_box_clock(fg_box_t *b, uint8_t byte, uint32_t age);
/* channel 1..8 = track 1..8: notes; CC 16–23 the engine's 8 knobs, 7 volume, 10 pan, 12 delay, 91 reverb;
 * program change 0..7 = pattern at the end of the one that's playing */
void fg_box_midi_in(fg_box_t *b, uint8_t status, uint8_t d1, uint8_t d2);
int fg_box_midi_out(fg_box_t *b, uint32_t *pkt);
int fg_box_chain_row(const fg_box_t *b);     /* the CHAIN row that's playing (−1 if no chain is playing) */   /* audio: the next USB-MIDI packet to send (1 = there is one) */
/* screen: one frame, then the bands of 16 rows (y0 = 0, 16, …). px: 240×16 RGB565 with the bytes swapped
 * (as the ST7789 wants). Returns 0 if the band is the same as the last one sent */
void fg_box_frame(fg_box_t *b);
/* mirror of the visual: the next SysEx message (F0..F7) in buf; 0 if there's none. Hits first, then the frame's
 * state (state = 1: ask for it). The format is read by espejo/index.html */
unsigned fg_box_mirror(fg_box_t *b, uint8_t *buf, int state);
int fg_box_band(fg_box_t *b, unsigned y0, uint16_t *px);
/* project in bytes (for the flash): returns the length, 0 if it doesn't fit */
uint32_t fg_box_pack(fg_box_t *b, uint8_t *buf, uint32_t cap);
int fg_box_unpack(fg_box_t *b, const uint8_t *buf, uint32_t len);
/* at power-on: opens the autosave if there is one */
void fg_box_boot(fg_box_t *b);
void fg_box_note(fg_box_t *b, const char *label, const char *value);
/* the app: a message that arrived (from cmd, after F0 7D 46 47, without F7); what it listens to (bit 0 mirror, bit 1 notices) */
void fg_box_sysex(fg_box_t *b, const uint8_t *m, unsigned n);
unsigned fg_box_listening(const fg_box_t *b);
/* the main loop calls this when there's nothing else to do: saves if it's due */
void fg_box_idle(fg_box_t *b);
