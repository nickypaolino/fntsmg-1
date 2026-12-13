/* The box's screen (frame() of caja/index.html): fg_vis's visual in bands of 16 rows and, on top, the
 * text notices on solid strips. Each frame builds a short list of rectangles and texts; each band
 * paints what falls to it. It comes out as RGB565 with the bytes swapped (as the ST7789 wants). */
#include <stddef.h>
#include "fg_box.h"
#include "fg_dsp.h"
#include "fg_font.h"
#include "fg_lang.h"

#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
static const uint16_t C_FG = RGB(232, 224, 206), C_BG = RGB(8, 7, 9), C_DIM = RGB(140, 132, 128), C_LINE = RGB(66, 56, 62),
                      C_RED = RGB(168, 48, 74), C_HOT = RGB(255, 233, 194);
/* one ink per track (the sigils): the visual, the track's name strip and the slots rule use the selected track's colour.
 * INK_DARK: the inks light enough to carry near-black letters */
static const uint16_t INK[8] = {RGB(168, 48, 74), RGB(139, 90, 158), RGB(184, 154, 85), RGB(184, 176, 154),
                                RGB(62, 140, 138), RGB(106, 111, 196), RGB(217, 154, 58), RGB(168, 117, 127)};
#define INK_DARK 0xCCu   /* tracks 3 KNELL, 4 RITE, 6 WARD, 7 OMEN */

enum { D_RECT, D_TEXT, D_DOT };
typedef struct { uint8_t kind, align; int16_t x, y, w, h; uint16_t col; const fg_font_t *f; char s[44]; uint32_t hh; } dcmd_t;   /* hh: its hash (which bands it changes) */
#define NDL 72
static dcmd_t DL[NDL];
static unsigned nDL;
static int cover;                                          /* a page that paints the whole screen: the visual under it isn't computed */

static uint32_t utf8(const char **p)
{
    const uint8_t *s = (const uint8_t *)*p;
    uint32_t c = *s++;
    if (c >= 0xC0 && c < 0xE0 && *s) { c = (c & 0x1Fu) << 6 | (*s++ & 0x3Fu); }
    else if (c >= 0xE0 && c < 0xF0 && s[0] && s[1]) { c = (c & 0x0Fu) << 12 | (uint32_t)(s[0] & 0x3Fu) << 6 | (s[1] & 0x3Fu); s += 2; }
    *p = (const char *)s;
    return c;
}
static const fg_glyph_t *glyph(const fg_font_t *f, uint32_t c)
{
    if (c >= 'a' && c <= 'z') c -= 32;                   /* (there are only capitals) */
    for (unsigned i = 0; i < f->n; i++) if (f->g[i].cp == c) return &f->g[i];
    return 0;
}
static int adv(const fg_font_t *f, const fg_glyph_t *g) { return g ? g->adv + (g->cp == ' ' ? f->size / 6 : 0) : f->size / 3; }   /* (slightly wider spaces) */
static int text_w(const fg_font_t *f, const char *s)
{
    int w = 0;
    while (*s) w += adv(f, glyph(f, utf8(&s)));
    return w;
}
static void rect(int x, int y, int w, int h, uint16_t c)
{
    if (nDL >= NDL) return;
    dcmd_t *d = &DL[nDL++];
    d->kind = D_RECT; d->x = (int16_t)x; d->y = (int16_t)y; d->w = (int16_t)w; d->h = (int16_t)h; d->col = c;
}
/* fit(): the biggest letter (up to px) with which the word fits in maxw; if even the small one doesn't fit, the small one */
static void text(const char *s0, int x, int y, int px, int maxw, uint16_t c, int right)
{
    static const fg_font_t *const F[4] = {&FG_FONT_XL, &FG_FONT_L, &FG_FONT_M, &FG_FONT_S};
    if (nDL >= NDL) return;
    dcmd_t *d = &DL[nDL++];
    fg_tr(s0, d->s, sizeof d->s);                          /* in the device's language (fg_lang.c) */
    int i = px >= 36 ? 0 : px >= 20 ? 1 : px >= 13 ? 2 : 3;
    while (i < 3 && text_w(F[i], d->s) > maxw) i++;
    d->kind = D_TEXT; d->f = F[i]; d->x = (int16_t)x; d->y = (int16_t)y; d->col = c; d->align = (uint8_t)right;
#ifdef FG_TEXT_LOG
    {   /* (only on the Mac: firmware/host/textos.c matches each text with the screen where it appears) */
        void fg_text_log(const char *s0, const char *s, int x, int y, int w, int h);
        int w = text_w(F[i], d->s);
        fg_text_log(s0, d->s, right == 2 ? x - w / 2 : right ? x - w : x, y, w, F[i]->asc + F[i]->desc);
    }
#endif
}
static void number(const char *s, int x, int y, uint16_t c)
{
    if (nDL >= NDL) return;
    dcmd_t *d = &DL[nDL++];
    d->kind = D_TEXT; d->f = &FG_FONT_N; d->x = (int16_t)x; d->y = (int16_t)y; d->col = c; d->align = 0;
    unsigned k = 0; while (s[k] && k + 1 < sizeof d->s) { d->s[k] = s[k]; k++; } d->s[k] = 0;
}
static void number_s(const char *s, int x, int y, uint16_t c)   /* small untranslated font (the strip: P02 · 3 · R05) */
{
    if (nDL >= NDL) return;
    dcmd_t *d = &DL[nDL++];
    d->kind = D_TEXT; d->f = &FG_FONT_S; d->x = (int16_t)x; d->y = (int16_t)y; d->col = c; d->align = 0;
    unsigned k = 0; while (s[k] && k + 1 < sizeof d->s) { d->s[k] = s[k]; k++; } d->s[k] = 0;
}
static void rawtext(const char *name, int x, int y, int px, int maxw, uint16_t c, int right)   /* a name: not translated (\1) */
{
    char r[20]; unsigned n = 0;
    r[n++] = '\1';
    for (unsigned i = 0; name[i] && n < sizeof r - 1u; i++) r[n++] = name[i];
    r[n] = 0;
    text(r, x, y, px, maxw, c, right);
}
static void dot(int x, int y, int r, uint16_t c)
{
    if (nDL >= NDL) return;
    dcmd_t *d = &DL[nDL++];
    d->kind = D_DOT; d->x = (int16_t)x; d->y = (int16_t)y; d->w = (int16_t)r; d->col = c;
}
static void band(int h) { rect(0, 240 - h, 240, h, C_BG); rect(0, 240 - h, 240, 1, C_LINE); }

/* ---- what each view says (the box's frame()) ---- */
static void scpy(char *d, const char *s, unsigned cap) { unsigned i = 0; while (s && s[i] && i + 1 < cap) { d[i] = s[i]; i++; } d[i] = 0; }
static void scat(char *d, const char *s, unsigned cap) { unsigned n = 0; while (d[n]) n++; scpy(d + n, s, cap > n ? cap - n : 0); }
static void cati(char *d, int v, unsigned cap)
{
    char t[12]; int n = 0; unsigned u = v < 0 ? (unsigned)-v : (unsigned)v;
    do t[n++] = (char)('0' + u % 10u); while ((u /= 10u) && n < 11);
    char o[14]; unsigned k = 0; if (v < 0) o[k++] = '-'; while (n) o[k++] = t[--n]; o[k] = 0;
    scat(d, o, cap);
}
#define TN fbx_tn                                    /* (the sigil names: in fg_box.c) */
/* (engine names: fbx_model_name in fg_box.c; they aren't translated) */
static const char *const CONDS[12] = {"ALWAYS", "1:2", "2:2", "1:3", "2:3", "3:3", "1:4", "2:4", "3:4", "4:4", "FILL", "NO FILL"};
static const char *const MIXL[4] = {"VOLUME", "PAN", "DELAY", "REVERB"};

static int held(const fg_box_t *b, unsigned id) { return (b->down >> id) & 1u; }
static int heldb(const fg_box_t *b, unsigned i) { return (b->bdown >> i) & 1u; }

/* the startup: signal lines that lock in, BobOS letter by letter with glitches, the red dot; ~2 s */
static uint32_t hsh(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16); }
static void intro(uint32_t t)
{
    static const char NAME[] = "BobOS";
    uint32_t f = t / 45u;                                   /* the noise changes every ~45 ms */
    if (t >= 400u && t < 1300u) {                           /* the tracks' visuals (fg_box_tick gives them hits) */
        for (unsigned i = 0; i < 2u; i++) {
            uint32_t r = hsh(f * 53u + i);
            if (r & 3u) continue;
            int w = 40 + (int)(r >> 8) % 160;
            rect((int)(r >> 16) % (240 - w), (int)(r >> 4) % 240, w, 1, C_FG);
        }
        return;
    }
    rect(0, 0, 240, 240, C_BG);
    if (t < 400u) {                                         /* the signal: lines that gather toward the baseline */
        unsigned n = 9u - t / 50u;
        for (unsigned i = 0; i < n; i++) {
            uint32_t r = hsh(f * 131u + i);
            int y = 132 + (int)(r % 200u) - 100, w = 30 + (int)(r >> 8) % 180;
            y = 132 + (y - 132) * (int)(400u - t) / 400;
            rect((int)(r >> 16) % (240 - w), y, w, 1 + (int)(r >> 24) % 3, i == 0 && (f & 1u) ? C_RED : C_FG);
        }
        return;
    }
    t -= 780u;                                              /* the name: as if it started at 520 */
    const unsigned NL = sizeof NAME - 1u;
    unsigned k = t < 1080u ? 1u + (t - 520u) / 70u : NL;    /* letras escritas */
    if (k > NL) k = NL;
    char s[12]; unsigned j = 0;
    for (; j < k; j++) s[j] = NAME[j];
    s[j] = 0;
    int jit = 0;
    if (t < 1250u) { uint32_t r = hsh(f * 7u + 3u); jit = (int)(r % 7u) - 3; }
    text(s, 14 + jit, 140, 40, 212, C_FG, 0);
    if (t < 1250u) {                                        /* glitches: background strips that cross the name */
        for (unsigned i = 0; i < 2u; i++) {
            uint32_t r = hsh(f * 977u + i * 31u);
            if (r & 1u) rect(0, 104 + (int)(r >> 4) % 40, 240, 1 + (int)(r >> 12) % 4, C_BG);
        }
        if (k < NL && (f & 1u)) rect(16 + jit + text_w(&FG_FONT_XL, s), 110, 3, 31, C_FG);   /* the cursor */
    } else {
        if (t < 1450u || (t / 160u) & 1u) dot(14 + text_w(&FG_FONT_XL, NAME) + 12, 127, 5, C_RED);
        rect(14, 160, t < 1700u ? (int)(t - 1250u) * 212 / 450 : 212, 1, C_LINE);
        text("BUILT ON FELUCCA", 14, 186, 11, 200, C_DIM, 0);
    }
}

void fg_box_frame(fg_box_t *b)
{
    uint32_t now = b->now;
    fg_vis_ui_t *u = &b->vui;
    const fg_track_t *tr = &b->Q.pat[b->s.cur].tr[b->sel];
    u->now_ms = now;
    u->perf = 0;
    static const uint16_t PM[16] = {FG_VIS_REP4, FG_VIS_REP8, FGP_STUT16, FGP_STUT32, FGP_REV, FGP_HALF, FGP_BRAKE, FGP_GATE,
                                    FGP_LP, FGP_HP, FGP_BITS, FGP_THROW, FGP_FREEZE, 0, 0, 0};
    for (int i = 0; i < 16; i++) if ((b->perf >> i) & 1u) u->perf |= PM[i];
    int chainv = b->page == PG_CHAIN, slotv = b->page == PG_SLOTS;
    u->view = (b->page == PG_PATS || (held(b, FB_HOME) && b->nhome)) && !chainv && !slotv ? FG_VIEW_PAT : b->page == PG_ENV ? FG_VIEW_MIX : FG_VIEW_VIS;
    u->anim = (uint8_t)(b->playing || b->down || b->wdown || b->bdown || u->kmov[0] || u->kmov[1] || u->kmov[2] || u->kmov[3] || b->intro);
    u->morph1 = (uint16_t)(fbx_morph(b, b->sel) + 1); u->bpm = b->s.bpm; u->sel = b->sel; u->cur = b->s.cur; u->queued = b->queued;
    u->used = 0;
    for (unsigned p = 0; p < FBX_NP; p++)
        for (unsigned t = 0; t < 8; t++) for (unsigned s = 0; s < FG_SEQ_NS; s++) if (b->Q.pat[p].tr[t].st[s].v) { u->used |= (uint16_t)(1u << p); t = 8; break; }
    for (unsigned t = 0; t < 8; t++) for (unsigned i = 0; i < 4; i++) u->mix[t][i] = b->s.mix[t][i];
    u->mute = b->mute; u->solo = b->solo; u->pend = b->pend; u->has_pend = b->has_pend;
    for (int k = 0; k < 4; k++) { u->kmov[k] = b->kmov[k]; b->kmov[k] = (uint16_t)(b->kmov[k] * 7u / 8u); }   /* (it settles in ~1 s) */
    b->vis.mute = b->intro ? 0 : b->mute; b->vis.solo = b->intro ? 0 : b->solo;
    cover = slotv && !b->intro;
    if (!cover) fg_vis_frame(&b->vis, u);

    nDL = 0;
    if (b->intro && now - b->intro_t0 >= 2780u) b->intro = 0;
    if (b->intro) { intro(now - b->intro_t0); goto hash; }
    char s1[44], s2[44];
    uint8_t hs[16]; unsigned nhs = 0;
    for (unsigned k = 0; k < b->nhw; k++) { unsigned s = b->sp * 16u + b->hw[k]; if (s < tr->len) hs[nhs++] = (uint8_t)s; }
    if (chainv) {                                          /* CHAIN: 16 rows like a tracker, the chosen one in white */
        int on = b->s.chain_on, now_r = fg_box_chain_row(b);
        rect(0, 0, 240, 240, C_BG);
        text("CHAIN", 12, 25, 16, 140, C_FG, 0);
        text(on ? "ON" : "OFF", 228, 25, 16, 80, on ? C_FG : C_DIM, 1);
        rect(0, 35, 240, 1, C_LINE);
        for (int r = 0; r < 16; r++) {
            int x = r < 8 ? 4 : 124, y = 40 + (r & 7) * 22, sel = r == b->crow_cur, has = b->s.crow[r] < FBX_NP;
            uint16_t cn = sel ? C_BG : C_DIM, cp = sel ? C_BG : on ? C_FG : C_DIM;
            if (sel) rect(x, y, 112, 20, C_FG);
            if (r == now_r) rect(x, y, 4, 20, C_RED);
            s1[0] = 0; if (r < 9) scat(s1, "0", sizeof s1); cati(s1, r + 1, sizeof s1);
            text(s1, x + 8, y + 15, 11, 24, cn, 0);
            if (has) {
                scpy(s2, "PATTERN ", sizeof s2); cati(s2, b->s.crow[r] + 1, sizeof s2);
                text(s2, x + 32, y + 15, 13, 60, cp, 0);
                if (b->s.crep[r] > 1) { scpy(s2, "×", sizeof s2); cati(s2, b->s.crep[r], sizeof s2); text(s2, x + 108, y + 15, 11, 22, cp, 1); }
            } else text("–", x + 32, y + 15, 13, 60, cn, 0);
        }
        text("1 PATTERN   2 TIMES   4 ON / OFF", 12, 233, 11, 216, C_DIM, 0);
    }
    if (slotv) {                                           /* PROJECTS: all 16 by name, filled ones in white; yours with red below, SELECT's ring and its details */
        char nm[16];
        rect(0, 0, 240, 240, C_BG);
        text("PROJECTS", 12, 25, 16, 110, C_FG, 0);
        rawtext(b->pname, 228, 25, 11, 100, C_DIM, 1);
        if (b->pdirty) dot(228 - text_w(&FG_FONT_S, b->pname) - 12, 19, 4, C_RED);   /* (unsaved: the red dot) */
        rect(0, 33, 240, 3, INK[b->sel & 7u]);
        for (int i = 0; i < 16; i++) {
            int x = 8 + (i & 3) * 58, y = 41 + (i >> 2) * 40, full = (b->slots >> i) & 1u;
            int arm = b->arm && b->arm_i == i && ((now >> 7) & 1u);
            rect(x, y, 50, 32, full ? C_FG : C_LINE);       /* (empty: the border is a box with another on top) */
            if (!full || arm) rect(x + 3, y + 3, 44, 26, C_BG);
            if (b->slot_sel == i) { rect(x - 3, y - 3, 56, 2, C_HOT); rect(x - 3, y - 3, 2, 38, C_HOT); rect(x + 51, y - 3, 2, 38, C_HOT); rect(x - 3, y + 33, 56, 2, C_HOT); }
            if (b->proj_slot == i + 1) rect(x, y + 34, 50, 4, C_RED);
            uint16_t ink = full && !arm ? C_BG : full ? C_FG : C_DIM;
            s1[0] = 0; cati(s1, i + 1, sizeof s1);
            if (full) {                                    /* the first word of its name, and its number small below */
                unsigned k = 0; while (b->sidx[i].name[k] && b->sidx[i].name[k] != ' ' && k < 7u) { nm[k] = b->sidx[i].name[k]; k++; } nm[k] = 0;
                rawtext(nm, x + 25 - text_w(&FG_FONT_M, nm) / 2, y + 17, 13, 46, ink, 0);
                text(s1, x + 25 - text_w(&FG_FONT_S, s1) / 2, y + 29, 11, 40, ink, 0);
            } else text(s1, x + 25 - text_w(&FG_FONT_M, s1) / 2, y + 22, 13, 40, ink, 0);
        }
        {                                                  /* the details of the one SELECT points at */
            unsigned i = b->slot_sel & 15u, full = (b->slots >> i) & 1u;
            s1[0] = 0; if (i < 9) scat(s1, "0", sizeof s1); cati(s1, (int)i + 1, sizeof s1);
            if (full) { scat(s1, " ", sizeof s1); scat(s1, b->sidx[i].name, sizeof s1); rawtext(s1, 12, 217, 13, 216, C_FG, 0); }
            else { scat(s1, " · EMPTY", sizeof s1); text(s1, 12, 217, 13, 216, C_DIM, 0); }
            s2[0] = 0;
            if (full && b->sidx[i].bpm) {
                cati(s2, b->sidx[i].bpm, sizeof s2); scat(s2, " BPM · ", sizeof s2); cati(s2, b->sidx[i].npat, sizeof s2); scat(s2, b->sidx[i].npat == 1 ? " PATTERN · " : " PATTERNS · ", sizeof s2);
                unsigned c = 0; for (unsigned t = 0; t < 8; t++) c += (b->sidx[i].tmask >> t) & 1u;
                cati(s2, (int)c, sizeof s2); scat(s2, c == 1 ? " TRACK" : " TRACKS", sizeof s2);
            } else if (full) scpy(s2, "SAVE IT AGAIN FOR DETAILS", sizeof s2);
            else scpy(s2, "SAVE + KEY SAVES HERE", sizeof s2);
            text(s2, 12, 234, 11, 216, C_DIM, 0);
        }
    }
    if (u->view == FG_VIEW_PAT && now < b->ov.until) {     /* PATTERNS: the notice at the bottom, in place of the pattern (clear, copy) */
        band(56);
        text(b->ov.label, 12, 206, 11, 216, C_DIM, 0);
        text(b->ov.value, 12, 232, 20, 216, C_FG, 0);
    } else if (u->view == FG_VIEW_PAT) {
        band(34);
        s1[0] = 0;
        if (b->nhome > 1) { scpy(s1, "CHAIN  ", sizeof s1); for (unsigned k = 0; k < b->nhome; k++) { if (k) scat(s1, " › ", sizeof s1); cati(s1, b->home_list[k] + 1, sizeof s1); } }
        else if (b->s.chain_on) {
            int now_r = fg_box_chain_row(b), k = 0;
            scpy(s1, "CHAIN  ", sizeof s1);
            for (int r = 0; r < 16; r++) {
                if (b->s.crow[r] >= FBX_NP) continue;
                if (k++) scat(s1, " › ", sizeof s1);
                if (r == now_r) scat(s1, "[", sizeof s1);
                cati(s1, b->s.crow[r] + 1, sizeof s1);
                if (r == now_r) scat(s1, "]", sizeof s1);
            }
        }
        else { scpy(s1, "PATTERN ", sizeof s1); cati(s1, b->s.cur + 1, sizeof s1); if (b->queued != 255 && b->queued != b->s.cur) { scat(s1, "  ›  ", sizeof s1); cati(s1, b->queued + 1, sizeof s1); } }
        text(s1, 12, 229, 16, 216, C_FG, 0);
    } else if (heldb(b, BK_MUTE) && !held(b, FB_FX)) {     /* MUTE: the 8 tracks, as they are (and which one changes on the bar) */
        uint8_t want = b->has_pend ? b->pend : b->mute;
        band(72);
        text("TRACKS (MUTES)", 12, 190, 13, 130, C_FG, 0);
        text(b->s.muteq ? "ON THE BAR" : "INSTANT", 228, 190, 11, 96, C_DIM, 1);
        for (unsigned t = 0; t < 8; t++) {
            int x = 8 + (int)t * 28, so = (b->solo >> t) & 1u, off = ((want >> t) & 1u) || (b->solo && !so);
            int pend = b->has_pend && (((b->pend ^ b->mute) >> t) & 1u) && ((now >> 8) & 1u);
            uint16_t bg = so ? C_RED : off ? C_LINE : C_FG;
            char d[2] = {(char)('1' + t), 0};
            if (!pend) rect(x, 200, 26, 30, bg);
            else { rect(x, 200, 26, 2, C_DIM); rect(x, 228, 26, 2, C_DIM); }
            text(d, x + 8, 221, 13, 20, pend ? C_DIM : so ? C_FG : off ? C_DIM : C_BG, 0);
        }
    } else if ((heldb(b, BK_COPY) || heldb(b, BK_PASTE)) && now >= b->ov.until) {   /* COPY / PASTE: what's copied */
        band(40);
        scpy(s1, heldb(b, BK_COPY) ? "COPY\3b" : "PASTE", sizeof s1);
        text(s1, 12, 226, 15, 100, C_FG, 0);
        s2[0] = 0;
        if (b->copy_kind == 3) scpy(s2, TN[b->copy_idx & 7], sizeof s2);
        else if (b->copy_kind) { scpy(s2, b->copy_kind == 1 ? "PATTERN " : b->copy_kind == 4 ? "SLOT " : "STEP ", sizeof s2); cati(s2, b->copy_idx + 1, sizeof s2); }
        else scpy(s2, "–", sizeof s2);
        text(s2, 228, 226, 13, 120, C_DIM, 1);
    } else if (b->page == PG_PASO && nhs) {
        const fg_step_t *st = &tr->st[hs[0]];
        band(108);
        scpy(s1, "STEP ", sizeof s1); cati(s1, hs[0] + 1, sizeof s1); scat(s1, "  ·  ", sizeof s1); scat(s1, TN[b->sel], sizeof s1);
        text(s1, 12, 152, 13, 216, C_FG, 0);
        static const char *const L[4] = {"CONDITION", "% CHANCE", "RATCHET\3b", "NUDGE"};
        char V[4][16];
        scpy(V[0], CONDS[st->c < 12 ? st->c : 0], 16);
        V[1][0] = 0; cati(V[1], st->p, 16); scat(V[1], "%", 16);
        scpy(V[2], "×", 16); cati(V[2], st->r, 16);
        V[3][0] = 0; if (st->u > 0) scat(V[3], "+", 16); cati(V[3], st->u, 16); scat(V[3], "/16", 16);
        for (int k = 0; k < 4; k++) {
            int x = 12 + (k % 2) * 116, y = k < 2 ? 172 : 212;
            text(L[k], x, y, 11, 104, C_DIM, 0);
            text(V[k], x, y + 22, 20, 104, C_FG, 0);
        }
    } else if (now < b->ov.until && slotv) {                /* SLOTS: the notice at the top, above the title (the slots are still visible) */
        rect(0, 0, 240, 40, C_BG); rect(0, 40, 240, 1, C_LINE);
        text(b->ov.label, 12, 15, 11, 216, C_DIM, 0);
        text(b->ov.value, 12, 35, 16, 216, C_FG, 0);
    } else if (now < b->ov.until && u->view == FG_VIEW_MIX) {
        rect(0, 0, 240, 40, C_BG); rect(0, 40, 240, 1, C_LINE);
        int ismix = 0;
        for (int i = 0; i < 4; i++) { const char *a = MIXL[i], *c = b->ov.label; while (*a && *a == *c) { a++; c++; } if (!*a && !*c) ismix = 1; }
        s1[0] = 0;
        if (ismix) { scpy(s1, TN[b->sel], sizeof s1); scat(s1, " · ", sizeof s1); }
        scat(s1, b->ov.label, sizeof s1);
        text(s1, 12, 25, 13, 120, C_DIM, 0);
        text(b->ov.value, 228, 28, 22, 100, C_FG, 1);
    } else if (now < b->ov.until) {
        band(100);
        /* label: "A · B" -> A on the left, B dim on the right */
        const char *l = b->ov.label, *dot = 0;
        for (const char *c = l; *c; c++) if ((uint8_t)c[0] == 0xC2 && (uint8_t)c[1] == 0xB7 && c > l && c[-1] == ' ') { dot = c - 1; break; }
        if (dot) {
            unsigned n = (unsigned)(dot - l); if (n > 43) n = 43;
            for (unsigned k = 0; k < n; k++) s1[k] = l[k];
            s1[n] = 0;
            scpy(s2, dot + 4, sizeof s2);                /* " · " son 4 bytes */
            text(s1, 12, 158, 14, 120, C_FG, 0);
            text(s2, 228, 158, 12, 96, C_DIM, 1);
        } else text(l, 12, 158, 14, 216, C_FG, 0);
        text(b->ov.value, 11, 202, 40, 218, C_FG, 0);
        if (b->ov.bar >= 0) {
            int w = b->ov.bar > 256 ? 216 : b->ov.bar * 216 / 256;
            rect(12, 218, 216, 8, C_LINE); rect(12, 218, w, 8, C_FG);
        }
    } else if (now < b->names_until && u->view == FG_VIEW_MIX) {   /* in the mix, at the top: the tracks are below */
        rect(0, 0, 240, 44, C_BG); rect(0, 44, 240, 1, C_LINE);
        for (int k = 0; k < 4; k++) {
            int x = 12 + (k % 2) * 116, y = k < 2 ? 19 : 38;
            char d[2] = {(char)('1' + k), 0};
            text(d, x, y, 11, 12, C_DIM, 0);
            text(b->names[k], x + 14, y, 13, 94, C_FG, 0);
        }
    } else if (now < b->names_until) {
        band(78);
        for (int k = 0; k < 4; k++) {
            int x = 12 + (k % 2) * 116, y = k < 2 ? 186 : 222;
            char d[2] = {(char)('1' + k), 0};
            text(d, x, y, 11, 12, C_DIM, 0);
            text(b->names[k], x + 14, y, 15, 94, C_FG, 0);
        }
    } else if (now < b->big_until && u->view == FG_VIEW_MIX) {     /* track chosen in the mix: at the top, like the notices */
        rect(0, 0, 240, 40, C_BG); rect(0, 40, 240, 1, C_LINE);
        s1[0] = 0; cati(s1, b->sel + 1, sizeof s1); scat(s1, " · ", sizeof s1); scat(s1, TN[b->sel], sizeof s1);
        text(s1, 12, 25, 13, 100, C_DIM, 0);
        text(fbx_model_name(b->sel, b->s.model[b->sel]), 228, 28, 22, 120, C_FG, 1);
    } else if (now < b->big_until) {
        band(96);                                          /* BANNER: the name on a strip in the track's ink, the engine under it */
        char d[2] = {(char)('1' + b->sel), 0};
        rect(0, 144, 240, 48, INK[b->sel & 7u]);
        text(TN[b->sel], 12, 182, 40, 216, (INK_DARK >> (b->sel & 7u)) & 1u ? C_BG : C_HOT, 0);
        number(d, 10, 237, INK[b->sel & 7u]);
        text(fbx_model_name(b->sel, b->s.model[b->sel]), 56, 224, 26, 172, C_FG, 0);
    } else if (b->nhw && b->seqmode && nhs) {
        band(40);
        scpy(s1, "LOCK  ·  STEP", sizeof s1);
        for (unsigned k = 0; k < nhs && k < 4; k++) { scat(s1, " ", sizeof s1); cati(s1, hs[k] + 1, sizeof s1); }
        if (nhs == 1 && tr->st[hs[0]].v == 2) scat(s1, "  ·  ACCENT", sizeof s1);
        text(s1, 12, 226, 15, 216, C_FG, 0);
    }
    if (u->view == FG_VIEW_MIX && !heldb(b, BK_MUTE)) {    /* mix: each track with the MUTES code (bone sounds, gray off, red solo) */
        uint8_t want = b->has_pend ? b->pend : b->mute;
        for (unsigned t = 0; t < 8; t++) {
            int x = (80 + (int)t * 470) / 16, so = (b->solo >> t) & 1u, off = ((want >> t) & 1u) || (b->solo && !so);
            int pend = b->has_pend && (((b->pend ^ b->mute) >> t) & 1u) && ((now >> 8) & 1u);
            char d[2] = {(char)('1' + t), 0};
            if (!pend) rect(x, 201, 23, 24, so ? C_RED : off ? C_LINE : C_FG);
            else { rect(x, 201, 23, 2, C_DIM); rect(x, 223, 23, 2, C_DIM); }
            text(d, x + 7, 219, 13, 20, pend ? C_DIM : so ? C_FG : off ? C_DIM : C_BG, 0);
            if (t == b->sel) rect(x, 229, 23, 3, C_FG);
        }
    }
    int quiet = now >= b->ov.until && now >= b->names_until && now >= b->big_until && !nhs && !b->bdown && !b->down;
    if (!chainv && !slotv && u->view == FG_VIEW_VIS && quiet && !b->playing && now - b->idle_ms > 4000u) {   /* idle: stopped and untouched */
        rawtext(b->pname, 14, 124, 26, 212, C_FG, 0);
        scpy(s1, "PATTERN ", sizeof s1); if (b->s.cur < 9) scat(s1, "0", sizeof s1); cati(s1, b->s.cur + 1, sizeof s1);
        if (b->proj_slot) { scat(s1, " · SLOT ", sizeof s1); if (b->proj_slot < 10) scat(s1, "0", sizeof s1); cati(s1, b->proj_slot, sizeof s1); }
        text(s1, 14, 152, 13, 212, C_DIM, 0);
        if (b->pdirty) dot(14 + text_w(&FG_FONT_M, s1) + 12, 147, 4, C_RED);   /* (not saved yet) */
        text("PLAY TO START", 14, 222, 11, 212, C_DIM, 0);
    } else if (b->ubic && !chainv && !slotv && u->view == FG_VIEW_VIS) {   /* the strip: pattern · track · slot (and the steps page) */
        int x0 = (b->perf >> FBX_PERF_FILL) & 1u ? 64 : 6;
        s1[0] = 0; scpy(s1, "P", sizeof s1); if (b->s.cur < 9) scat(s1, "0", sizeof s1); cati(s1, b->s.cur + 1, sizeof s1);
        scat(s1, " · ", sizeof s1); cati(s1, b->sel + 1, sizeof s1);
        scat(s1, " · R", sizeof s1);
        if (b->proj_slot) { if (b->proj_slot < 10) scat(s1, "0", sizeof s1); cati(s1, b->proj_slot, sizeof s1); } else scat(s1, "–", sizeof s1);
        if (b->sp) { scat(s1, " · ", sizeof s1); cati(s1, b->sp * 16 + 1, sizeof s1); scat(s1, "–", sizeof s1); cati(s1, b->sp * 16 + 16, sizeof s1); }
        rect(x0, 4, text_w(&FG_FONT_S, s1) + 8, 17, C_BG);
        number_s(s1, x0 + 4, 17, C_DIM);
    }
    if (b->batt_ms && now - b->batt_ms < 4000u && b->batt_low_ms) {   /* the drums: a small notice, without covering the visual */
        if (b->batt_shown == 2) {                          /* empty: big and centered, so it shows even while playing */
            rect(0, 72, 240, 96, C_BG); rect(0, 72, 240, 1, C_RED); rect(0, 167, 240, 1, C_RED);
            text("BATTERY", 120, 113, 26, 224, C_RED, 2);
            text("DEAD", 120, 149, 26, 224, C_RED, 2);
        } else text("LOW BATTERY", 214, 18, 11, 140, C_RED, 1);
    }
    if (b->rec) dot(226, 14, 5, C_RED);
    if ((b->perf >> FBX_PERF_FILL) & 1u) { rect(8, 8, 50, 22, C_FG); text("FILL", 14, 25, 13, 40, C_BG, 0); }
hash:;
    for (unsigned k = 0; k < nDL; k++) {                       /* each command's hash: a band is only resent if one that touches it changed */
        dcmd_t *d = &DL[k];
        uint32_t h = 2166136261u;
        const uint8_t *q = (const uint8_t *)d;
        for (unsigned i = 0; i < offsetof(dcmd_t, f); i++) h = (h ^ q[i]) * 16777619u;   /* (kind to colour) */
        if (d->kind == D_TEXT) {                                 /* the font and the text up to its end (not what's left in the buffer) */
            h = (h ^ (uint32_t)(uintptr_t)d->f) * 16777619u;
            for (unsigned i = 0; d->s[i] && i < sizeof d->s; i++) h = (h ^ (uint8_t)d->s[i]) * 16777619u;
        }
        d->hh = h;
    }
}

static uint16_t blend(uint16_t fg, uint16_t bg, unsigned a)    /* a 0..15 */
{
    unsigned r = ((bg >> 11) * (15 - a) + (fg >> 11) * a) / 15, g = (((bg >> 5) & 63) * (15 - a) + ((fg >> 5) & 63) * a) / 15,
             bl = ((bg & 31) * (15 - a) + (fg & 31) * a) / 15;
    return (uint16_t)(r << 11 | g << 5 | bl);
}
static inline uint16_t swp(uint16_t c) { return (uint16_t)(c >> 8 | c << 8); }

static void draw_text(const dcmd_t *d, unsigned y0, uint16_t *px)
{
    const fg_font_t *f = d->f;
    int x = d->x;
    if (d->align) x -= d->align == 2 ? text_w(f, d->s) / 2 : text_w(f, d->s);   /* (2: centrado) */
    const char *s = d->s;
    while (*s) {
        const fg_glyph_t *g = glyph(f, utf8(&s));
        if (!g) { x += f->size / 3; continue; }
        int gx = x + g->x, gy = d->y + g->y, stride = (g->w + 1) / 2;
        for (int yy = 0; yy < g->h; yy++) {
            int py = gy + yy - (int)y0;
            if (py < 0 || py >= FG_VIS_BAND) continue;
            const uint8_t *row = f->bits + g->off + (uint32_t)yy * (uint32_t)stride;
            for (int xx = 0; xx < g->w; xx++) {
                int pxx = gx + xx;
                if (pxx < 0 || pxx >= 240) continue;
                unsigned a = (row[xx >> 1] >> ((xx & 1) ? 0 : 4)) & 15u;
                if (!a) continue;
                uint16_t *o = &px[py * 240 + pxx];
                *o = swp(a == 15 ? d->col : blend(d->col, swp(*o), a));
            }
        }
        x += adv(f, g);
    }
}

int fg_box_band(fg_box_t *b, unsigned y0, uint16_t *px)
{
    uint8_t bits[FG_VIS_BAND * 30];
    if (cover) { for (unsigned i = 0; i < sizeof bits; i++) bits[i] = 0; }   /* (a page covers all of it: no visual to compute) */
    else fg_vis_band(&b->vis, y0, FG_VIS_BAND, bits);
    /* changed? the visual's bits and the commands that touch this band; if not, it isn't even converted */
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < sizeof bits; i++) h = (h ^ bits[i]) * 16777619u;
    for (unsigned k = 0; k < nDL; k++) {
        const dcmd_t *d = &DL[k];
        int a = d->y, z = d->y + (d->kind == D_RECT ? d->h : d->kind == D_DOT ? d->w + 1 : 24);
        if (d->kind == D_TEXT) a = d->y - 66;                   /* (the biggest font reaches 64 up from the baseline) */
        else if (d->kind == D_DOT) a = d->y - d->w;
        if (z < (int)y0 || a >= (int)y0 + FG_VIS_BAND) continue;
        h = (h ^ d->hh) * 16777619u;
    }
    h += (b->sel & 7u) * 0x85EBCA6Bu;                           /* (the ink is the track's) */
    unsigned bi = y0 / FG_VIS_BAND;
    if (bi < 16 && b->band_sum[bi] == h) return 0;
    if (bi < 16) b->band_sum[bi] = h;
    const uint16_t fg = swp(INK[b->sel & 7u]), bg = swp(C_BG);
    for (unsigned y = 0; y < FG_VIS_BAND; y++) {                /* (the visual is 240×240: 30 bytes per row) */
        uint16_t *o = px + y * 240;
        const uint8_t *r = bits + y * 30u;
        for (unsigned xb = 0; xb < 30u; xb++, o += 8) {
            unsigned v = r[xb];
            o[0] = v & 0x80u ? fg : bg; o[1] = v & 0x40u ? fg : bg; o[2] = v & 0x20u ? fg : bg; o[3] = v & 0x10u ? fg : bg;
            o[4] = v & 0x08u ? fg : bg; o[5] = v & 0x04u ? fg : bg; o[6] = v & 0x02u ? fg : bg; o[7] = v & 0x01u ? fg : bg;
        }
    }
    for (unsigned k = 0; k < nDL; k++) {
        const dcmd_t *d = &DL[k];
        if (d->kind == D_RECT) {
            int ya = d->y > (int)y0 ? d->y : (int)y0, yb = d->y + d->h < (int)y0 + FG_VIS_BAND ? d->y + d->h : (int)y0 + FG_VIS_BAND;
            int xa = d->x < 0 ? 0 : d->x, xb = d->x + d->w > 240 ? 240 : d->x + d->w;
            uint16_t c = swp(d->col);
            for (int y = ya; y < yb; y++) { uint16_t *o = px + (y - (int)y0) * 240; for (int x = xa; x < xb; x++) o[x] = c; }
        } else if (d->kind == D_TEXT) draw_text(d, y0, px);
        else {
            uint16_t c = swp(d->col);
            for (int y = d->y - d->w; y <= d->y + d->w; y++) {
                int py = y - (int)y0;
                if (py < 0 || py >= FG_VIS_BAND) continue;
                for (int x = d->x - d->w; x <= d->x + d->w; x++) if ((x - d->x) * (x - d->x) + (y - d->y) * (y - d->y) <= d->w * d->w) px[py * 240 + x] = c;
            }
        }
    }
    return 1;
}
