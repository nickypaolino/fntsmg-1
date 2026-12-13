/* SAMPLE: the same engine on all 8 tracks. Plays a sample from flash: the factory ones (KICKS, SNARES, TEXTURES) or
 * the ones you sent from the app (YOURS).
 * TUNE SAMPLE START DECAY | CUTOFF CRUSH MODE LEVEL
 *   TUNE: ±24 semitones on percussion (64 = as is); on synths it's the note (the keys play it chromatically,
 *   C4 = as is). SAMPLE: which one (the banks have fixed places: a project doesn't change sample if you add one).
 *   START: from where. DECAY: shortens it (127 = whole). CUTOFF: below 64 removes highs, above removes lows.
 *   CRUSH: fewer bits and fewer samples. MODE: HIT, LOOP (repeats; on synths, while held),
 *   REVERSE. LEVEL: the volume, which saturates softly above ~64.
 * One block of 64 samples is decoded at a time (128 bytes per voice); reverse reads it backwards. */
#pragma once
#include <stdint.h>
#include "fg_samples.h"

enum { FGSV_GOLPE, FGSV_LAZO, FGSV_REVERSA };
/* the places of each bank on the SAMPLE knob (0..127) */
enum { FGSB_BOMBOS = 0, FGSB_CAJAS = 24, FGSB_TEXTURAS = 48, FGSB_TUYOS = 96, FGSB_END = 128 };
#define FGS_USR 32                           /* user samples (YOURS) */

typedef struct {
    uint8_t on, mode, rel, crush_n, crush_k, lp, seg;
    const fg_sample_t *s;
    int16_t buf[64], after, loopv;           /* the block that sounds (64 samples), the next one, and the one at the start of the loop */
    int32_t blk, pos;
    uint32_t frac, step, lps, lpe;           /* lazo: desde lps hasta lpe */
    int32_t amp, kd, kill, att;              /* Q30; the input (no click when starting halfway) Q15 */
    int32_t m, dm;                           /* gain of this sample (envelope × LEVEL, Q13) and its step */
    int32_t g, y0, y1, hp;                   /* CORTE: dos polos; hp = 1 quita graves */
    int32_t gain, crush_y, crush_m;          /* LEVEL Q12; CRUSH: held sample and bit mask */
} fg_sampv_t;

/* the app's: the platform fills them (fbx: from flash); name must live as long as it's set */
extern fg_sample_t fg_usr[FGS_USR];
extern uint32_t fg_usr_mask;

/* the sample for a knob value (if that place is empty, the previous one there is); 0 if there's none */
const fg_sample_t *fg_samp_at(unsigned v);
int fg_samp_valid(unsigned v);
unsigned fg_samp_bank(unsigned v);           /* 0 BOMBOS, 1 CAJAS, 2 TEXTURAS, 3 TUYOS */
/* the next place with a sample in that direction (for turning the knob); the same if there are no more */
unsigned fg_samp_step(unsigned v, int dir);

/* synth: TUNE is the note (the track's note_q8); otherwise ±24 semitones */
void fg_sampv_trig(fg_sampv_t *v, const uint8_t *p, unsigned vel, int synth, int32_t note_q8);
void fg_sampv_release(fg_sampv_t *v);       /* LOOP on a synth: release the note */
void fg_sampv_render(fg_sampv_t *v, int32_t *out, unsigned n);   /* adds into out */
