/* 0.11, phase 2 of Save: the names (two words, up to 12 characters), the 0xA6 trailer in the saved project (and a
 * project without it), the slot index read at boot, PRESET rolling a name and SELECT walking the slots on the Projects page */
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
static void run(unsigned ms) { static int32_t o[2 * FG_BLOCK]; static double acc; for (unsigned i = 0; i < ms; i++) { B.now++; fg_box_tick(&B, B.now); acc += FG_SR / 1000.0; while (acc >= FG_BLOCK) { acc -= FG_BLOCK; fg_box_audio(&B, o, FG_BLOCK); } if (B.now % 33u == 0) { static uint16_t px[240 * 16]; fg_box_frame(&B); for (unsigned y = 0; y < 240; y += 16) fg_box_band(&B, y, px); } fg_box_idle(&B); } }
static void btn(unsigned id, int d) { fg_box_button(&B, id, d); run(20); }
static void tap(unsigned id) { btn(id, 1); btn(id, 0); }
static int bad;
static void ok(int c, const char *what) { printf("%s  %s\n", c ? "ok   " : "FAIL", what); bad += !c; }
static void scpy_(char *d, const char *s) { size_t n = strlen(s); if (n > 12) n = 12; memcpy(d, s, n); d[n] = 0; }
static void roll_to(int d, int n) { for (int i = 0; i < n; i++) { fg_box_enc(&B, FE_PRESET, d); run(5); } }
int main(void)
{
    B.store_write = s_write; B.store_read = s_read; B.store_has = s_has;
    fg_box_init(&B, VMEM, 240, 240, 4, 7); fg_box_boot(&B); run(3000);

    /* a new box has a name from the start: two words, only what the font draws, up to 12 characters */
    ok(B.pname[0] && strlen(B.pname) <= 12 && strchr(B.pname, ' '), "a blank project starts with a two-word name");
    printf("   name: %s\n", B.pname);

    /* the Projects page: SELECT moves the ring (not the track), PRESET rolls the name and turning back restores it */
    tap(FB_SAVE); run(100);
    ok(B.page == PG_SLOTS, "SAVE opens Projects");
    { unsigned sel0 = B.sel, ring0 = B.slot_sel; fg_box_enc(&B, FE_SELECT, 1); fg_box_enc(&B, FE_SELECT, 1);
      ok(B.sel == sel0 && B.slot_sel == ((ring0 + 2u) & 15u), "SELECT walks the slots, not the tracks"); }
    { char first[13], second[13]; int longest = 0, distinct = 0;
      scpy_(first, B.pname);
      roll_to(1, 1); scpy_(second, B.pname);
      ok(strcmp(first, second) != 0 && B.pdirty, "PRESET rolls a new name and marks the project unsaved");
      roll_to(-1, 1);
      ok(!strcmp(B.pname, first), "turning back brings the last name back");
      for (int i = 0; i < 3000; i++) { char before[13]; scpy_(before, B.pname); roll_to(1, 1); int l = (int)strlen(B.pname); if (l > longest) longest = l; distinct += strcmp(before, B.pname) != 0; }
      ok(longest <= 12 && distinct > 2900, "3000 rolls: every name fits in 12 characters and they differ"); printf("   longest %d, changed %d of 3000\n", longest, distinct); }

    /* a name goes into the saved project, as the 0xA6 trailer after the slot's 0xA5, and comes back out */
    { static uint8_t buf[16384]; static fg_box_t C; static uint8_t V2[100000];
      scpy_(B.pname, "COLD HARBOR");
      uint32_t n = fg_box_pack(&B, buf, sizeof buf);
      ok(n > 40 && buf[n - 20] == 0xA5 && buf[n - 17] == 0xA6 && !memcmp(buf + n - 16, "COLD HARBOR\0", 12), "the project ends with 0xA5 and a 0xA6 name trailer");
      fg_box_init(&C, V2, 240, 240, 4, 99);
      ok(!fg_box_unpack(&C, buf, n) && !strcmp(C.pname, "COLD HARBOR"), "opening it restores the name");
      /* an older project (no trailer): it gets a name from its own bytes, the same every time */
      uint32_t m = n - 17;
      ok(!fg_box_unpack(&C, buf, m), "a project without the trailer still opens");
      char a[13]; scpy_(a, C.pname);
      fg_box_init(&C, V2, 240, 240, 5, 12345); fg_box_unpack(&C, buf, m);
      ok(a[0] && !strcmp(a, C.pname), "an older project's name comes from its bytes: the same on every device"); printf("   older project: %s\n", a);
      /* a typed name from Estacion: lower case becomes capitals, characters the font lacks become '?' */
      memcpy(buf + n - 16, "bob\xC3\xA9zz\0\0\0\0\0\0", 12);
      ok(!fg_box_unpack(&C, buf, n) && !strcmp(C.pname, "BOB??ZZ"), "a typed name is cleaned for the font"); }

    /* saving keeps the name in the slot and in the index; the index is rebuilt at boot from the slots */
    { static fg_box_t D; static uint8_t V3[100000];
      scpy_(B.pname, "SLOW COMET"); B.pdirty = 1; B.proj_slot = 0;
      tap(FB_SAVE); run(100);                             /* (the page is open: the second SAVE writes the first empty slot) */
      unsigned at = B.proj_slot ? B.proj_slot - 1u : 99u;
      ok(at < 16 && !strcmp(B.sidx[at].name, "SLOW COMET") && B.sidx[at].bpm == B.s.bpm, "SAVE, SAVE writes the project and its index entry");
      memset(&D, 0, sizeof D);
      D.store_write = s_write; D.store_read = s_read; D.store_has = s_has;
      fg_box_init(&D, V3, 240, 240, 4, 3); fg_box_boot(&D);
      ok(at < 16 && !strcmp(D.sidx[at].name, "SLOW COMET") && D.sidx[at].bpm == B.s.bpm, "after a restart the index has the name and the tempo");
      ok(D.sidx[at].npat >= 1 && D.sidx[at].tmask, "and the patterns and tracks in use"); }

    printf(bad ? "FAILS %d\n" : "all ok\n", bad);
    return bad;
}
