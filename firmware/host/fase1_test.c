/* 0.10, phase 1: each pattern's sound (it changes right when the pattern starts, is saved and migrated), the new
 * taps (one tap opens on top, another the second page, hold clears, HOME + button), COPY / PASTE, the latched FX
 * and the FILL (edit as it sounds and the automatic one) */
#include <stdio.h>
#include <string.h>
#include "fg_box.h"
static fg_box_t B;
static uint8_t VMEM[100000];
static uint8_t SLOT[FBX_DEV_SLOT + 1][16384];
static uint32_t SLOTN[FBX_DEV_SLOT + 1];
int fg_core1_run(void (*fn)(uint32_t), uint32_t arg) { (void)fn; (void)arg; return 0; }
int fg_core1_wait(void) { return 0; }
uint32_t fg_now(void) { return 0; }
static int s_write(unsigned slot, const void *d, uint32_t n) { if (n > sizeof SLOT[0]) return -1; memcpy(SLOT[slot], d, n); SLOTN[slot] = n; return 0; }
static int s_read(unsigned slot, void *d, uint32_t cap, uint32_t *n) { if (!SLOTN[slot] || SLOTN[slot] > cap) return -1; memcpy(d, SLOT[slot], SLOTN[slot]); *n = SLOTN[slot]; return 0; }
static int s_has(unsigned slot) { return SLOTN[slot] != 0; }
static const uint8_t W2K[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static const uint8_t B2K[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};
static int bad;
static long blk;
static int kit_at = -1, kit_blk = -1, step0_at = -1, step0_blk = -1, caja_hits;
static void check_ev(void)
{
    for (int k = 0; k < B.nev; k++) {
        const fg_seq_ev_t *e = &B.ev[k];
        if (e->kind == FG_EV_KIT && kit_blk < 0) { kit_blk = (int)blk; kit_at = e->at; }
        if (e->kind == FG_EV_STEP && e->t == 0 && e->s == 0 && kit_blk >= 0 && step0_blk < 0) { step0_blk = (int)blk; step0_at = e->at; }
        if (e->kind == FG_EV_TRIG && e->t == 1) caja_hits++;
    }
}
static void run(unsigned ms) { static int32_t o[2 * FG_BLOCK]; static double acc; for (unsigned i = 0; i < ms; i++) { B.now++; fg_box_tick(&B, B.now); acc += FG_SR / 1000.0; while (acc >= FG_BLOCK) { acc -= FG_BLOCK; fg_box_audio(&B, o, FG_BLOCK); blk++; check_ev(); } if (B.now % 33u == 0) { static uint16_t px[240 * 16]; fg_box_frame(&B); for (unsigned y = 0; y < 240; y += 16) fg_box_band(&B, y, px); } fg_box_idle(&B); } }
static void btn(unsigned id, int d) { fg_box_button(&B, id, d); run(20); }
static void tap(unsigned id) { btn(id, 1); btn(id, 0); }
enum { FBA_NONE, FBA_OPEN, FBA_SAVE, FBA_PASTE, FBA_DEL, FBA_PDEL, FBA_NEW };   /* (as in fg_box.c) */
static void white(unsigned i, int d) { fg_box_key(&B, W2K[i], d); run(20); }
static void wtap(unsigned i) { white(i, 1); white(i, 0); }
static void black(unsigned i, int d) { fg_box_key(&B, B2K[i], d); run(20); }
static void ok(int c, const char *what) { printf("%s  %s\n", c ? "ok   " : "FAIL", what); bad += !c; }
static void to_pat(unsigned p) { btn(FB_HOME, 1); wtap(p); btn(FB_HOME, 0); run(80); }

int main(void)
{
    B.store_write = s_write; B.store_read = s_read; B.store_has = s_has;
    fg_box_init(&B, VMEM, 240, 240, 4, 1); fg_box_boot(&B); run(3000);

    /* ---- the sigil's driver knob, per track and engine ---- */
    {
        int none = 0, total = 0;
        static const unsigned NS[8] = {4, 5, 4, 5, 16, 16, 16, 16};
        for (unsigned t = 1; t < 8; t++) for (unsigned m = 0; m < NS[t]; m++) {
            unsigned keep = B.s.model[t]; B.s.model[t] = (uint8_t)m;
            int v = fbx_morph(&B, t); total++;
            if (v < 0) { none++; printf("      (no driver knob: track %u, engine %u: the level drives it)\n", t + 1, m); }
            B.s.model[t] = (uint8_t)keep;
        }
        ok(none * 3 < total, "most engines have a knob for their sigil");
        while (B.sel != 4) { fg_box_enc(&B, FE_SELECT, 1); run(5); }
        int d0 = fbx_morph(&B, 4);
        for (unsigned i = 0; i < 7; i++) B.s.p[4][B.s.model[4]][i] = 127;
        int d1 = fbx_morph(&B, 4);
        ok(d0 != d1 && d1 == 256, "WRAITH's driver follows its knob");
        B.vui.morph1 = 0; (void)d0;
    }
    /* ---- each pattern's sound ---- */
    while (B.sel != 4) { fg_box_enc(&B, FE_SELECT, 1); run(5); }
    unsigned m0 = B.s.model[4];
    to_pat(1);
    ok(B.s.cur == 1 && B.s.model[4] == m0, "an empty pattern starts with the sound of the one that was playing");
    fg_box_enc(&B, FE_ALGO, 1); run(20);
    unsigned m1 = B.s.model[4];
    tap(FB_ENV); fg_box_enc(&B, FE_K1, -10); run(20);
    unsigned vol1 = B.s.mix[4][0];
    tap(FB_SEQ); run(20);                                                /* (from the mix to the steps) */
    wtap(0); wtap(4); run(20);                                           /* (steps: pattern 1 already has something) */
    to_pat(0);
    ok(B.s.model[4] == m0 && B.a_model[4] == m0 && B.Q.model[4] == m0, "pattern 0 comes back with its engine (song, engine and sequencer)");
    ok(B.s.mix[4][0] != vol1, "and with its volume");
    to_pat(1);
    ok(B.s.model[4] == m1 && B.a_model[4] == m1 && B.s.mix[4][0] == vol1, "pattern 1 comes back with its own");
    /* playing: the change lands on the first step of the new pattern */
    tap(FB_PLAY); run(300);
    kit_blk = step0_blk = -1;
    to_pat(0);
    run(4500);
    printf("      new sound in block %d sample %d; step 1 of the kick in block %d sample %d\n", kit_blk, kit_at, step0_blk, step0_at);
    ok(kit_blk >= 0 && kit_blk == step0_blk && kit_at == step0_at, "playing, the sound changes at the sample of the first step of the new pattern");
    ok(B.a_model[4] == m0, "and the engine stayed that of pattern 0");
    tap(FB_PLAY); run(100);
    /* save and open: both sounds */
    uint8_t buf[16384];
    uint32_t n = fg_box_pack(&B, buf, sizeof buf);
    printf("      project v8: %u bytes (the slot holds %u)\n", n, FBX_PROJ_MAX);
    fbx_kit_t k0 = B.kit[0], k1 = B.kit[1];
    uint16_t own = B.kit_own;
    fg_box_init(&B, VMEM, 240, 240, 4, 2);
    B.store_write = s_write; B.store_read = s_read; B.store_has = s_has;
    ok(fg_box_unpack(&B, buf, n) == 0, "opens the v8 project");
    ok(!memcmp(&B.kit[0], &k0, sizeof k0) && !memcmp(&B.kit[1], &k1, sizeof k1) && B.kit_own == own, "with each pattern's sound the same");
    run(50);

    /* ---- toques ---- */
    tap(FB_EDIT); run(20);
    if (!B.seqmode) tap(FB_SEQ);
    tap(FB_ENV); run(20);
    ok(B.page == PG_ENV && B.vui.view == FG_VIEW_MIX, "ENV opens the mix over SEQ");
    unsigned mu = B.mute; wtap(2); run(30);
    ok((B.mute ^ mu) == 4u, "in the mix, a white key mutes its track");
    wtap(2); run(30);
    tap(FB_ARP); run(20);
    ok(B.page == PG_ARP && !B.seqmode, "ARP opens its page and the white keys play notes");
    tap(FB_ENV); run(20);
    ok(B.page == PG_ENV && B.vui.view == FG_VIEW_MIX, "ENV also opens the mix from PLAY");
    tap(FB_ARP); run(20);
    while (B.sel != 4) { fg_box_enc(&B, FE_SELECT, 1); run(5); }
    if ((B.s.arp_on >> 4) & 1u) { fg_box_enc(&B, FE_K1, -6); run(20); }
    run(100); fg_box_enc(&B, FE_K1, 1); run(100); fg_box_enc(&B, FE_K1, 1); run(100); fg_box_enc(&B, FE_K1, 1); run(20);
    ok(((B.s.arp_on >> 4) & 1u) && B.s.arp[4][0] == 0, "ARP: MODE from OFF to UP turns the arpeggiator on");
    tap(FB_ARP); run(20);
    fg_box_enc(&B, FE_K2, 2); run(20);
    ok(B.pn == 1 && B.s.arp2[4][1] >= 1, "ARP again: second page (REPEAT)");
    fg_box_enc(&B, FE_K1, -6); run(20);
    tap(FB_ARP); fg_box_enc(&B, FE_K1, -6); run(20);
    ok(!((B.s.arp_on >> 4) & 1u), "MODE on NO turns it off");
    tap(FB_SEQ); run(20);
    ok(B.seqmode && B.page == PG_EDIT, "SEQ: the white keys are steps");
    tap(FB_SEQ); run(20);
    ok(B.page == PG_PASO, "SEQ again: the STEP page");
    white(3, 1); fg_box_enc(&B, FE_K2, -20); run(20); white(3, 0);
    ok(B.Q.pat[B.s.cur].tr[4].st[3].p < 100, "STEP: hold a step and turn changes its probability");
    tap(FB_SEQ); run(20);
    ok(B.page == PG_EDIT, "SEQ a third time: back to EDIT");
    /* HOME */
    tap(FB_HOME); run(20);
    ok(B.at_home && B.page == PG_EDIT, "HOME: al visual");
    tap(FB_HOME); run(20);
    ok(B.page == PG_PATS && B.vui.view == FG_VIEW_PAT, "HOME again: the PATTERNS");
    wtap(5); run(80);
    ok(B.s.cur == 5, "PATTERNS: a white key picks the pattern");
    for (unsigned p = 0; p < 4; p++) B.Q.pat[p].tr[0].st[0].v = 1;
    btn(FB_HOME, 1); wtap(1); wtap(2); wtap(3); run(1500); btn(FB_HOME, 0); run(80);
    ok(B.page == PG_PATS && B.Q.pat[1].tr[0].st[0].v && B.Q.pat[2].tr[0].st[0].v && B.Q.pat[3].tr[0].st[0].v && B.s.chain_on,
       "PATTERNS: HOME + white keys builds the chain and deletes nothing");
    white(2, 1); run(1500); white(2, 0); run(20);
    ok(B.Q.pat[2].tr[0].st[0].v, "PATTERNS: holding a white key no longer deletes");
    btn(FB_REC, 1); wtap(1); run(20);
    ok(B.Q.pat[1].tr[0].st[0].v && B.arm, "REC + white key: asks for confirmation and deletes nothing");
    wtap(1); btn(FB_REC, 0);
    ok(!B.Q.pat[1].tr[0].st[0].v && !B.rec, "REC + the same white key again: empties it (and REC does not turn on)");
    ok(!strcmp(B.ov.label, "PATTERN 2") && !strcmp(B.ov.value, "EMPTY"), "and says PATTERN 2 / EMPTY");
    btn(FB_HOME, 1); tap(FB_OCTDN); btn(FB_HOME, 0);
    ok(B.Q.pat[1].tr[0].st[0].v, "HOME + OCT −: the emptied pattern comes back");
    btn(FB_REC, 1); wtap(0); wtap(2); btn(FB_REC, 0);
    ok(B.Q.pat[0].tr[0].st[0].v && B.Q.pat[2].tr[0].st[0].v, "confirming with another white key deletes none");
    run(4300); btn(FB_REC, 1); wtap(2); btn(FB_REC, 0);
    ok(B.Q.pat[2].tr[0].st[0].v && B.arm, "the confirmation expires 4 s after release");
    btn(FB_REC, 1); run(1500); wtap(2); btn(FB_REC, 0); run(20);
    ok(!B.Q.pat[2].tr[0].st[0].v, "REC held more than 1 s + white key: it empties it anyway");
    { unsigned c = B.s.cur; B.Q.pat[c].tr[0].st[0].v = 1; printf("      (pattern playing: %u, chain %d)\n", c + 1, B.s.chain_on); btn(FB_REC, 1); wtap(c); wtap(c); btn(FB_REC, 0);
      ok(!B.Q.pat[c].tr[0].st[0].v, "empty the pattern that is playing");
      btn(FB_HOME, 1); tap(FB_OCTDN); btn(FB_HOME, 0);
      printf("      (%s · %s, u_i %d u_n %d)\n", B.ov.label, B.ov.value, B.u_i, B.u_n);
      ok(B.Q.pat[c].tr[0].st[0].v, "HOME + OCT −: it comes back too"); }
    tap(FB_HOME); run(20);
    ok(B.page == PG_EDIT, "HOME from PATTERNS: to the visual");
    btn(FB_HOME, 1); tap(FB_SEQ); btn(FB_HOME, 0); run(20);
    ok(B.page == PG_CHAIN, "HOME + SEQ: the CHAIN");
    btn(FB_HOME, 1); tap(FB_SEQ); btn(FB_HOME, 0); run(20);
    while (B.sel != 5) { fg_box_enc(&B, FE_SELECT, 1); run(5); }
    run(800);
    uint8_t before[8]; memcpy(before, B.s.p[5][B.s.model[5]], 8);
    btn(FB_HOME, 1); tap(FB_EDIT); btn(FB_HOME, 0); run(800);
    ok(memcmp(before, B.s.p[5][B.s.model[5]], 8) != 0, "HOME + EDIT: random sound");
    btn(FB_HOME, 1); tap(FB_OCTDN); btn(FB_HOME, 0); run(20);
    ok(!memcmp(before, B.s.p[5][B.s.model[5]], 8), "HOME + OCT −: deshacer");
    /* COPIAR / PEGAR */
    if (!B.seqmode) tap(FB_SEQ);
    fg_track_t *tr = &B.Q.pat[B.s.cur].tr[5];
    tr->st[2].v = 2; tr->st[2].lk[0] = 70; tr->st[9].v = 0;
    black(9, 1); wtap(2); black(9, 0);
    black(10, 1); wtap(9); black(10, 0);
    ok(tr->st[9].v == 2 && tr->st[9].lk[0] == 70, "COPY + step, PASTE + another step");
    black(9, 1); black(5, 1); black(5, 0); black(9, 0);
    black(10, 1); black(7, 1); black(7, 0); black(10, 0);
    ok(!memcmp(&B.Q.pat[B.s.cur].tr[7], tr, sizeof *tr), "COPY + track, PASTE + another track");
    /* FX: tapping it opens its page (on release); holding it + white key = the effect while the white key is held;
     * releasing FX before the white key leaves it on; FX + that white key removes it */
    tap(FB_SEQ); if (B.page == PG_PASO) tap(FB_SEQ);
    tap(FB_FX); run(20);
    ok(B.page == PG_FX && B.seqmode, "FX opens its page and the white keys are still steps");
    tap(FB_SEQ); if (B.page == PG_PASO) tap(FB_SEQ);
    unsigned pg0 = B.page; uint16_t st0 = 0; for (unsigned i = 0; i < 16; i++) st0 |= (uint16_t)((B.Q.pat[B.s.cur].tr[B.sel].st[i].v != 0) << i);
    btn(FB_FX, 1); white(1, 1); run(50);
    ok((B.perf >> 1) & 1u, "FX held + white key: it sounds");
    white(1, 0); run(50);
    ok(!((B.perf >> 1) & 1u), "on releasing the white key it turns off");
    btn(FB_FX, 0); run(20);
    uint16_t st1 = 0; for (unsigned i = 0; i < 16; i++) st1 |= (uint16_t)((B.Q.pat[B.s.cur].tr[B.sel].st[i].v != 0) << i);
    ok(B.page == pg0 && st1 == st0, "using FX for an effect does not change the page or touch the steps");
    btn(FB_FX, 1); white(0, 1); run(50); btn(FB_FX, 0); run(20); white(0, 0); run(50);
    ok((B.perf & 1u) && (B.latch & 1u), "release FX before the white key: it stays on");
    btn(FB_FX, 1); wtap(0); btn(FB_FX, 0); run(50);
    ok(!(B.perf & 1u) && !(B.latch & 1u), "FX + esa blanca otra vez: lo quita");
    /* FILL */
    btn(FB_FX, 1); white(FBX_PERF_FILL, 1); btn(FB_FX, 0); white(FBX_PERF_FILL, 0); run(50);
    ok(B.Q.fill, "FILL latched: the sequencer in fill");
    tap(FB_SEQ); run(20);
    tr = &B.Q.pat[B.s.cur].tr[5];
    fg_seq_clear_track(tr); tr->st[0].v = 1;
    wtap(4); run(20);                                                    /* turning on in the fill: only in the fill */
    wtap(0); run(20);                                                    /* turning off in the fill: only outside it */
    ok(tr->st[4].v && tr->st[4].c == FG_COND_FILL && tr->st[0].v && tr->st[0].c == FG_COND_NOFILL, "with FILL, what turns on is fill and what turns off is no-fill");
    btn(FB_FX, 1); wtap(FBX_PERF_FILL); btn(FB_FX, 0); run(50);
    ok(!B.Q.fill, "FILL otra vez: fuera");
    /* the automatic one: a pattern without fill steps; the snare rolls */
    to_pat(9);
    for (unsigned t = 0; t < 8; t++) fg_seq_clear_track(&B.Q.pat[9].tr[t]);
    B.Q.pat[9].tr[0].st[0].v = 1;
    tap(FB_PLAY); run(200);
    caja_hits = 0; run(1935); unsigned plain = (unsigned)caja_hits;
    btn(FB_FX, 1); white(FBX_PERF_FILL, 1); btn(FB_FX, 0); white(FBX_PERF_FILL, 0); caja_hits = 0; run(1935); unsigned fillh = (unsigned)caja_hits;
    btn(FB_FX, 1); wtap(FBX_PERF_FILL); btn(FB_FX, 0); tap(FB_PLAY); run(50);
    printf("      snare in a bar: %u without fill, %u with the automatic fill\n", plain, fillh);
    ok(plain == 0 && fillh >= 16, "FILL without fill steps: the snare provides the fill");
    /* mantener 1.5 s (REC: long_ms = 1500 ms) */
    tap(FB_SEQ); white(6, 1); white(6, 0);
    B.Q.pat[B.s.cur].tr[B.sel].st[6].au[0] = 1; B.Q.pat[B.s.cur].tr[B.sel].st[6].au[1] = 30;
    unsigned rec = B.rec;
    btn(FB_REC, 1); run(1600); btn(FB_REC, 0);
    ok(B.Q.pat[B.s.cur].tr[B.sel].st[6].au[0] == FG_NONE && B.rec == rec, "REC 1.5 s: clears the automation (and does not turn REC on)");
    tap(FB_REC); ok(B.rec != rec, "REC tapped: turns it on or off"); tap(FB_REC);
    /* REC opens PLAY; turning REC off doesn't close it; only SEQ returns to steps */
    tap(FB_SEQ); if (B.page == PG_PASO) tap(FB_SEQ);
    B.rec = 0; tap(FB_REC);
    ok(B.rec && !B.seqmode && B.page == PG_EDIT, "REC: enters PLAY (the white keys are notes)");
    tap(FB_REC);
    ok(!B.rec && !B.seqmode, "REC apagado: sigue en TOCAR");
    tap(FB_SEQ);
    ok(B.seqmode, "SEQ: de regreso a pasos");
    /* RANURAS */
    tap(FB_SAVE); run(20);
    ok(B.page == PG_SLOTS && SLOTN[FBX_SLOTS], "SAVE: autosaves and opens the SLOTS");
    wtap(3); run(20);
    ok(!SLOTN[3] && !((B.slots >> 3) & 1u), "SLOTS: tapping an empty one does not save");
    btn(FB_SAVE, 1); wtap(3); btn(FB_SAVE, 0);
    ok(SLOTN[3] && ((B.slots >> 3) & 1u) && B.proj_slot == 4 && B.page == PG_SLOTS, "SAVE + white key: saves there, marks it and does not go back");
    B.s.bpm = 99; fg_box_enc(&B, FE_K1, 0);
    btn(FB_SAVE, 1); wtap(3); btn(FB_SAVE, 0); run(20);
    ok(!B.hold_what && !B.pdirty, "SAVE + the slot you are in: saves at once, no confirmation");
    B.s.bpm = 120; B.pdirty = 1;
    white(3, 1); run(300);
    ok(B.hold_what == FBA_OPEN && B.s.bpm == 120, "tapping a full one with unsaved changes: asks for a 1 s hold");
    white(3, 0); run(20);
    ok(!B.hold_what && B.s.bpm == 120 && B.pdirty, "released early: cancelled, nothing lost");
    white(3, 1); run(1100); white(3, 0);
    ok(B.s.bpm == 99 && B.proj_slot == 4 && !B.pdirty, "held 1 s: discards the changes and opens it");
    wtap(3); run(20);
    ok(B.s.bpm == 99 && !B.hold_what, "without unsaved changes, one tap just opens it");
    btn(FB_SAVE, 1); wtap(5); btn(FB_SAVE, 0);
    btn(FB_SAVE, 1); white(3, 1); run(300);
    ok(B.hold_what == FBA_SAVE, "SAVE + another full slot: asks for a 1 s hold");
    white(3, 0); btn(FB_SAVE, 0); run(20);
    ok(!B.hold_what, "(released early)");
    black(BK_COPY, 1); wtap(5); black(BK_COPY, 0);
    black(BK_PASTE, 1); wtap(6); black(BK_PASTE, 0);
    ok(SLOTN[6] && SLOTN[6] == SLOTN[5] && !memcmp(SLOT[6], SLOT[5], SLOTN[5]), "COPY + white key, PASTE + another: copies the slot");
    black(BK_PASTE, 1); white(3, 1); run(300);
    ok(B.hold_what == FBA_PASTE && SLOTN[3] != SLOTN[5] + 1u, "PASTE over a full one: asks for a 1 s hold");
    white(3, 0); black(BK_PASTE, 0); run(100);
    btn(FB_REC, 1); white(6, 1); run(300);
    ok(SLOTN[6] && B.hold_what == FBA_DEL, "REC + a full one: asks for a 1 s hold");
    run(900); white(6, 0); btn(FB_REC, 0);
    ok(!SLOTN[6] && !((B.slots >> 6) & 1u) && !B.rec, "held 1 s: deletes it (and REC does not turn on)");
    btn(FB_REC, 1); white(5, 1); run(1100); white(5, 0); btn(FB_REC, 0);
    btn(FB_REC, 1); white(3, 1); run(1100); white(3, 0); btn(FB_REC, 0);
    ok(!SLOTN[3] && B.proj_slot == 0, "delete the slot you are on: there is no current slot any more");
    tap(FB_PLAY); run(50);
    btn(FB_SAVE, 1); wtap(7); btn(FB_SAVE, 0);
    ok(!SLOTN[7] && B.fl_pend, "playing: SAVE + white key waits for you to stop");
    tap(FB_PLAY); run(100);
    ok(SLOTN[7] && B.proj_slot == 8 && !B.fl_pend, "on stop, it saves");
    B.pdirty = 1;
    tap(FB_SAVE); run(20);
    ok(B.page == PG_SLOTS && B.proj_slot == 8 && !B.pdirty && SLOTN[7], "SAVE again in the Projects: writes this project's slot, stays there");
    tap(FB_HOME); run(20);
    ok(B.page != PG_SLOTS, "HOME leaves the Projects");
    {
        unsigned full = 0; for (unsigned k = 0; k < 16; k++) full += SLOTN[k] ? 1u : 0u;
        tap(FB_SAVE); run(20);
        black(0, 1); black(0, 0);
        ok(B.proj_slot == 0 && B.pdirty, "NEW (black key 1) starts an untitled project with no slot needed");
        ok(!(fg_box_leds_half(&B) & (1u << FB_SAVE)), "(on the Projects page the SAVE light is full, not half)");
        tap(FB_SAVE); run(20);
        unsigned now = 0; for (unsigned k = 0; k < 16; k++) now += SLOTN[k] ? 1u : 0u;
        ok(B.proj_slot != 0 && !B.pdirty && now == full + 1u, "SAVE again on an untitled project takes the first empty slot");
        B.pdirty = 1; unsigned keep = B.proj_slot;
        black(0, 1); run(300); black(0, 0); run(20);
        ok(B.proj_slot == keep && B.pdirty, "NEW with unsaved changes, released early: nothing lost");
        black(0, 1); run(1100); black(0, 0); run(20);
        ok(B.proj_slot == 0 && B.pdirty, "NEW held 1 s with unsaved changes: a new untitled project");
        tap(FB_HOME); run(20);
    }
    { uint32_t n = 0; static uint8_t buf[16384]; B.proj_slot = 8; B.pdirty = 1; n = fg_box_pack(&B, buf, sizeof buf); B.proj_slot = 0; B.pdirty = 0;
      fg_box_unpack(&B, buf, n); ok(B.proj_slot == 8 && B.pdirty == 1, "the autosave remembers the slot and whether there are changes"); }
    /* mix lock: hold a step, tap ENV without releasing it and turn */
    {
        if (B.page == PG_PASO) tap(FB_SEQ);
        if (!B.seqmode) tap(FB_SEQ);
        fg_track_t *tr = &B.Q.pat[B.s.cur].tr[B.sel];
        tr->st[4].lk[8] = FG_NONE; uint8_t vol = B.s.mix[B.sel][0], v4 = tr->st[4].v;
        white(4, 1); tap(FB_ENV);
        ok(B.page == PG_ENV, "with a held step, ENV opens the mix");
        fg_box_enc(&B, FE_K1, -8); run(20);
        ok(tr->st[4].lk[8] != FG_NONE && B.s.mix[B.sel][0] == vol, "turning sets a volume lock on that step (the mix does not change)");
        tap(FB_ENV);
        ok(tr->st[4].lk[8] == FG_NONE, "ENV again with the held step: clears its mix locks");
        white(4, 0);
        ok(tr->st[4].v == v4, "releasing the step in the mix does not turn it on or off");
        fg_box_enc(&B, FE_K1, -8); run(20);
        ok(B.s.mix[B.sel][0] != vol && tr->st[4].lk[8] == FG_NONE, "without a held step, the knob moves the mix");
    }
    printf(bad ? "FAILS %d\n" : "all ok\n", bad);
    return bad;
}
