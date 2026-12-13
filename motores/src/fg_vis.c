/* FM-1 visuals (see fg_vis.h). Each block carries the name of its counterpart in caja/index.html.
 * Conventions: design coordinates in Q4 (1/16 of a 240 pixel), parameters and fractions in Q8 (0..256),
 * times in Q16 seconds, angles in 32-bit turns (fg_sin), intensity 0..255 (stored in 4 bits: two pixels per
 * byte; the screen comes out at 1 bit with a 16-level Bayer, so nothing visible is lost). */
#include "fg_vis.h"
#include "fg_dsp.h"
#include "fg_mix.h"
#include "fg_synth.h"

#define TURN(n) (0xFFFFFFFFu / (uint32_t)(n))
#define RAD 683565276u                                    /* 1 radian in 32-bit turns */

static const uint8_t BAYER[16] = {7, 135, 39, 167, 199, 71, 231, 103, 55, 183, 23, 151, 247, 119, 215, 87};   /* (2b+1)·255/32 */
static const uint8_t DIG[10][5] = {{7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1},
                                   {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 2, 2, 2}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};
static const uint16_t POW06[17] = {0, 12417, 18820, 24003, 28526, 32612, 36382, 39908, 43237, 46403, 49431, 52340, 55145, 57859, 60489, 63046, 65535};
static const uint16_t RATIO[9] = {128, 256, 384, 512, 768, 1024, 1280, 1792, 2304};   /* FM: .5 1 1.5 2 3 4 5 7 9 */

static inline int32_t mul8(int32_t a, int32_t b) { return (a * b) >> 8; }
static inline int32_t SIN(uint32_t ph) { return fg_sin(ph); }
static inline int32_t COS(uint32_t ph) { return fg_sin(ph + 0x40000000u); }
static inline int mini(int a, int b) { return a < b ? a : b; }
static inline uint32_t R16(fg_vis_t *V) { return fg_rand(&V->rng) >> 16; }
static uint32_t h16(uint32_t a, uint32_t b)               /* instead of fract(sin(n)·43758): any even hash will do */
{
    uint32_t x = a ^ (b * 0x9E3779B9u);
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x >> 16;
}
/* 2^-x and e^-x, x in Q16 → Q16 */
static uint32_t exp2neg(uint32_t x)
{
    uint32_t ip = x >> 16;
    if (ip >= 16) return 0;
    return (fg_exp2_q16(65536u - (x & 0xFFFFu)) >> 1) >> ip;
}
static uint32_t expneg(uint32_t x) { return exp2neg((uint32_t)(((uint64_t)x * 94548u) >> 16)); }
static uint32_t isqrt(uint32_t n)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > n) b >>= 2;
    while (b) { if (n >= r + b) { n -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return r;
}

/* ---- pixels: the design is 240, the screen is w×h ---- */

static void pxd(fg_vis_t *V, int x, int y, int v)
{
    if ((unsigned)x >= FG_VIS_D || (unsigned)y >= FG_VIS_D || v <= 0) return;
    if (V->clip1 && (x < V->clip0 || x >= V->clip1)) return;  /* each synth in its column */
    if (V->tex) {                                             /* and with its texture: B dotted, C striped, D double */
        if (V->tex == 1 && ((x + y) & 1)) return;
        if (V->tex == 2 && ((y >> 1) & 1)) return;
        if (V->tex == 3) { V->tex = 0; pxd(V, x + 2, y - 2, v >> 1); V->tex = 3; }
    }
    unsigned q = v > 255 ? 15u : (unsigned)v >> 4;             /* 4 bits */
    if (!q) return;
    unsigned x0 = V->xm[x], x1 = V->xm[x + 1], y0 = V->ym[y], y1 = V->ym[y + 1];
    if (x1 == x0) x1++;
    if (y1 == y0) y1++;
    for (unsigned yy = y0; yy < y1; yy++) {
        uint8_t *r = V->buf + yy * (V->w >> 1);
        for (unsigned xx = x0; xx < x1; xx++) {
            uint8_t *b = r + (xx >> 1);
            if (xx & 1u) { if ((*b & 15u) < q) *b = (uint8_t)((*b & 0xF0u) | q); }
            else if ((*b >> 4) < q) *b = (uint8_t)((*b & 15u) | q << 4);
        }
    }
}
/* a row of the 8-bit intensity (0..255) */
static void unpack(const fg_vis_t *V, unsigned y, uint8_t *d)
{
    const uint8_t *s = V->buf + y * (V->w >> 1);
    for (unsigned x = 0; x < V->w; x += 2) { unsigned b = *s++; d[x] = (uint8_t)((b >> 4) * 17u); d[x + 1] = (uint8_t)((b & 15u) * 17u); }
}
static inline void px4(fg_vis_t *V, int x4, int y4, int v) { pxd(V, x4 >> 4, y4 >> 4, v); }

static void disc(fg_vis_t *V, int cx4, int cy4, int r4, int v)
{
    if (r4 <= 0 || v <= 0) return;
    int ya = (cy4 - r4) >> 4, yb = (cy4 + r4) >> 4, xa = (cx4 - r4) >> 4, xb = (cx4 + r4) >> 4, r2 = r4 * r4;
    if (ya < 0) ya = 0;
    if (xa < 0) xa = 0;
    if (yb > FG_VIS_D - 1) yb = FG_VIS_D - 1;
    if (xb > FG_VIS_D - 1) xb = FG_VIS_D - 1;
    for (int y = ya; y <= yb; y++) {
        int dy = y * 16 - cy4;
        for (int x = xa; x <= xb; x++) { int dx = x * 16 - cx4; if (dx * dx + dy * dy <= r2) pxd(V, x, y, v); }
    }
}
/* ring with wobble: wob8 in Q8 pixels, sd = extra wobble phase */
static void ring(fg_vis_t *V, int cx4, int cy4, int r4, int w4, int v, int wob8, uint32_t sd)
{
    int n = (r4 * 7) >> 4;
    if (n < 30) n = 30;
    uint32_t step = TURN(n), mul = 1280u + (uint32_t)wob8;          /* sin(an·(5 + wob) + sd) */
    for (int j = 0; j < n; j++) {
        if (V->dash && (j & 3) >= 2) continue;                /* (the kick: dotted) */
        uint32_t ph = step * (uint32_t)j;
        int rr = r4 + (((wob8 >> 4) * SIN((uint32_t)(((uint64_t)ph * mul) >> 8) + sd)) >> 15);
        int32_t c = COS(ph), s = SIN(ph);
        for (int q = -w4 / 2; q <= w4 / 2; q += 11) {             /* every 0.7 px */
            int rq = rr + q;
            px4(V, cx4 + ((c * rq) >> 15), cy4 + ((s * rq) >> 15), v);
        }
    }
}
static void digit(fg_vis_t *V, unsigned d, int cx4, int cy4, int v, int s)
{
    for (int y = 0; y < 5; y++) for (int x = 0; x < 3; x++) {
        if (!((DIG[d][y] >> (2 - x)) & 1u)) continue;
        for (int a = 0; a < s; a++) for (int b = 0; b < s; b++) px4(V, cx4 - 24 * s + (x * s + a) * 16, cy4 + (y * s + b) * 16, v);
    }
}
static void number(fg_vis_t *V, unsigned n, int cx4, int cy4, int v, int s)
{
    unsigned d[3], len = 0;
    do { d[len++] = n % 10u; n /= 10u; } while (n && len < 3);
    for (unsigned i = 0; i < len; i++) digit(V, d[len - 1 - i], cx4 + (int)(2 * i + 1 - len) * s * 4 * 8, cy4, v, s);
}

/* ---- golpes ---- */

static uint32_t lifeOf(const fg_vis_ent_t *e)                 /* segundos Q16 */
{
    const uint16_t *q = e->q;
    switch (e->t) {
    case 0: return 13107u + q[2] * 205u;                      /* (kick: 0.2 to 1 s; it used to go up to 1.5) */
    case 1: return e->m == 0 ? 16384u + q[3] * 154u : 13107u + q[3] * 230u + q[4] * 154u;
    case 2: return e->m == 0 ? 3932u + q[1] * 307u : 7864u + q[1] * 666u;
    case 3: return e->m == 0 ? 9830u + q[2] * 358u + q[4] * 307u : 7864u + q[3] * 282u;
    default:
        if (e->m == FGY_CUERDAS || e->m == FGY_DRON) return 32768u + q[5] * 700u;   /* pads: live as long as their RELEASE */
        if (e->m == FGY_TEXTURA) return 32768u + q[6] * 700u;
        if (e->m == FGY_DUB) return 45000u;
        if (e->m == FGY_SH) return 16384u + q[6] * 500u;      /* as long as their SHAPE */
        return 16384u + q[5] * 358u;
    }
}

static void draw(fg_vis_t *V, const fg_vis_ent_t *e, uint32_t a16, int k8, int sc8)
{
    const uint16_t *q = e->q;
    const uint8_t *p = e->p;
    int v = mul8(mul8(256 - k8, 128 + e->vq / 2), 154 + mul8(102, sc8));
    if (v > 256) v = 256;
    uint32_t seed = e->seed;
    switch (e->t) {
    case 0:
        if (e->m == 0) {                                        /* shock wave: small, short and dotted (the kick is usually the loudest) */
            int vk = mul8(v, 180);
            int r4 = mul8(96 + mul8(mul8(k8, 1150), 128 + mul8(q[1], 179)), mini(sc8, 300));
            int w4 = mul8(32 + mul8(q[3], 64) + mul8(mul8(q[6], 64), 256 - k8), mini(sc8, 360));
            V->dash = 1;
            ring(V, 1920, 1920, r4, w4, vk, q[3] * 9, (uint32_t)(((uint64_t)seed * 815u) >> 8));
            V->dash = 0;
            if (q[4] > 5) {
                int rk8 = mini(256, (int)((a16 << 8) / (13107u + q[4] * 300u)));
                disc(V, 1920, 1920, mul8(256 + mul8(mul8(q[4], 640), 256 - mul8(rk8, 102)), mini(sc8, 300)), mul8(mul8(36, q[4]), 256 - rk8));
            }
            if (q[5] > 12 && a16 < 1638u) disc(V, 1920, 1920, mul8(48 + mul8(q[5], 128), mini(sc8, 300)), 200);
        } else {                                                /* membrane: modes that die out */
            int R4 = mul8(544 + mul8(q[0], 480), sc8);
            uint32_t e18 = expneg(a16 * 18u), e6 = expneg(a16 * 6u), e8 = expneg(a16 * 8u);
            uint32_t ten = 65536u + ((q[1] * 358u) * (e18 >> 1) >> 15);
            int amp4 = mul8(mul8(160 + mul8(q[4], 160) + mul8(q[6], 160), v), sc8);
            uint64_t ph = (((uint64_t)a16 * ten) >> 16) * 625830u;   /* a·60·ten radianes */
            int32_t s0 = SIN((uint32_t)ph), s1 = SIN((uint32_t)((ph * 407u) >> 8)), s2 = SIN((uint32_t)((ph * 548u) >> 8));
            int32_t t1 = ((s1 * (51 + mul8(q[3], 154))) >> 8) * (int32_t)(e6 >> 1) >> 15;
            int32_t t2 = ((s2 * (26 + mul8(q[3], 128))) >> 8) * (int32_t)(e8 >> 1) >> 15;
            uint32_t sd6 = (uint32_t)(((uint64_t)seed * 244u) >> 8);
            for (int j = 0; j < 220; j++) {
                uint32_t an = TURN(220) * (uint32_t)j;
                int32_t d = (s0 >> 1) + ((COS(an + sd6) * t1) >> 15) + ((COS(an * 2u) * t2) >> 15);
                int rd = R4 + ((amp4 * d) >> 15);
                px4(V, 1920 + ((COS(an) * rd) >> 15), 1920 + ((SIN(an) * rd) >> 15), v);
            }
        }
        return;
    case 1: {
        int cx4 = 960 + (int)(((seed >> 16) * 1920u) >> 16), cy4 = 800 + (int)((h16(seed, 9) * 1760u) >> 16);
        if (e->m == 1) {                                        /* clap: several hands that burst out of phase; ROOM leaves a cloud */
            int nb = 1 + p[1] * 599 / 12700, n = 8 + p[5] * 20 / 127;
            uint32_t gap = 262u + (uint32_t)mul8(q[2], 1704);
            for (int b = 0; b < nb; b++) {
                int32_t tb = (int32_t)a16 - b * (int32_t)gap;
                if (tb < 0) continue;
                int hx4 = cx4 + mul8((((int)h16(seed ^ 7u, (uint32_t)b) - 32768) * 1120) >> 16, sc8);
                int hy4 = cy4 + mul8((((int)h16(seed ^ 3u, (uint32_t)b) - 32768) * 800) >> 16, sc8);
                int kk8 = mini(256, (int)(((uint32_t)tb << 8) / (5243u + q[3] * 128u)));
                int vv = mul8(v, 256 - mul8(kk8, 154));
                for (int i = 0; i < n; i++) {
                    uint32_t an = TURN(n) * (uint32_t)i + (uint32_t)b * RAD;
                    int sp4 = mul8(mul8(480 + (int)((h16(seed, (uint32_t)(i + b + 1000)) * 1440u) >> 16), sc8), kk8);
                    px4(V, hx4 + ((COS(an) * sp4) >> 15), hy4 + ((SIN(an) * sp4) >> 15), vv);
                }
            }
            if (p[4] > 3) {
                int rn = (p[4] * 220 / 127) * (256 - k8) * sc8 >> 16;
                for (int i = 0; i < rn; i++) {
                    uint32_t an = fg_rand(&V->rng);
                    int rr4 = mul8((int)((R16(V) * 1280u) >> 16), sc8);
                    px4(V, cx4 + mul8((COS(an) * rr4) >> 15, 358), cy4 + ((SIN(an) * rr4) >> 15), mul8(v, 90));
                }
            }
            return;
        }
        int n = mul8(2560 + q[2] * 34, mini(sc8, 384)) >> 8;     /* sparks coming out of the center */
        uint32_t sd6 = (uint32_t)(((uint64_t)seed * 244u) >> 8);
        for (int i = 0; i < n; i++) {
            uint32_t an = TURN(n) * (uint32_t)i + sd6;
            int sp4 = mul8(mul8(960 + (int)((h16(seed, (uint32_t)i + 2000u) * 2400u) >> 16), 128 + q[1]), sc8);
            int d4 = (sp4 * (int)(a16 >> 2)) >> 14;
            int x4 = cx4 + ((COS(an) * d4) >> 15), y4 = cy4 + ((SIN(an) * d4) >> 15);
            px4(V, x4, y4, v); px4(V, x4 + 16, y4, v); px4(V, x4, y4 + 16, v);
        }
        int wn = (p[2] * 160 / 127) * (256 - k8) * sc8 >> 16;
        for (int i = 0; i < wn; i++) {
            uint32_t an = fg_rand(&V->rng);
            int rr4 = mul8(mul8((int)((R16(V) * 480u) >> 16), 256 + q[3]), sc8);
            px4(V, cx4 + ((COS(an) * rr4) >> 15), cy4 + ((SIN(an) * rr4) >> 15), mul8(v, 179));
        }
        return; }
    case 2:
        if (e->m == 0) {                                        /* rain of little dashes */
            int yc4 = 352 + mul8(256 - q[2], 1120), h4 = mul8(128 + mul8(q[1], 800), sc8);
            int n = ((5120 + q[0] * 320) * (256 - k8) >> 8) * sc8 >> 16, len = 1 + p[5] * 3 / 127;
            int sh4 = (mul8(q[4], 640) * SIN((uint32_t)((uint64_t)a16 * 312906u))) >> 15;
            for (int i = 0; i < n; i++) {
                int x4 = (int)((R16(V) * 3840u) >> 16) + sh4, y4 = yc4 + ((((int)R16(V) - 32768) * h4) >> 16);
                for (int k = 0; k < len; k++) px4(V, x4 + k * 16, y4, v);
            }
        } else {                                                /* cymbal: 6 flickering stripes */
            int base4 = 2400 - mul8(q[0], 1440), gap4 = mul8(96 + mul8(q[2], 224), sc8), scc = mini(sc8, 282);
            uint32_t fr = (uint32_t)(((uint64_t)a16 * (uint32_t)(30 + p[5] * 260 / 127)) >> 16);
            uint32_t thr = 22938u + (uint32_t)(256 - q[5]) * 128u;
            for (int i = 0; i < 6; i++) {
                int amp8 = ((i ? 64 + mul8(q[3], 192) : 256) * (256 - i * 20)) >> 8;
                int L4 = mul8(mul8(mul8(1760, v), amp8), scc), y4 = base4 - i * gap4, vv = mul8(v, amp8);
                for (int x4 = 1920 - L4; x4 < 1920 + L4; x4 += 32)
                    if (h16((uint32_t)(x4 >> 4) * 7919u + fr, (uint32_t)i) < thr) px4(V, x4, y4, vv);
            }
        }
        return;
    case 3:
        if (e->m == 0) {                                        /* drop: a ring (nb = floor(p4·9/128)+1 in the box: always 1) */
            int cx4 = 640 + (int)(((seed >> 16) * 2560u) >> 16), cy4 = 2720 - mul8(q[0], 1280);
            int r4 = mul8(48 + ((int)((a16 * 1440u) >> 16) * (128 + q[2]) >> 8), sc8);
            ring(V, cx4, cy4, r4, 24, v, 0, 0);
        } else {                                                /* blocks that pixelate */
            int n = mul8(1536 + q[1] * 26, mini(sc8, 410)) >> 8, blk8 = 256 + q[5] * 6;
            int cx8 = 120 * 256 + ((((int)h16(seed, 3) - 32768) * 80) >> 8), cy8 = 150 * 256 + ((((int)h16(seed, 5) - 32768) * 60) >> 8);
            for (int i = 0; i < n; i++) {
                int w8 = mul8(512 + (int)((R16(V) * 12u * (102u + q[4])) >> 16), sc8);
                int h8 = 256 + (int)((R16(V) * 3u * (uint32_t)blk8) >> 16);
                int x8 = cx8 + mul8(mul8((((int)R16(V) - 32768) * 110) >> 8, sc8), 102 + q[1]);
                int y8 = cy8 + mul8((((int)R16(V) - 32768) * 70) >> 8, sc8);
                for (int yy = 0; yy * 256 < h8; yy++) for (int xx = 0; xx * 256 < w8; xx++) {
                    int X = x8 + xx * 256, Y = y8 + yy * 256;
                    X = (X >= 0 ? X / blk8 : -((-X + blk8 - 1) / blk8)) * blk8;
                    Y = (Y >= 0 ? Y / blk8 : -((-Y + blk8 - 1) / blk8)) * blk8;
                    pxd(V, X >> 8, Y >> 8, v);
                }
            }
        }
        return;
    default: {
        int slot = e->t - 4, note = 24 + p[0] * 61 / 128;
        int cy4 = 3600 - (note - 24) * 54, cx4 = 576 + slot * 896;
        if (cy4 < 320) cy4 = 320;
        if (cy4 > 3600) cy4 = 3600;
        V->clip0 = (int16_t)(8 + slot * 56); V->clip1 = (int16_t)(V->clip0 + 56); V->tex = (uint8_t)(slot & 3);
        if (e->m == FGY_ACIDO) {                         /* ACID: a running sine */
            int A4 = mul8(mul8(64 + mul8(q[3], 320), v), sc8);
            uint32_t inc = (uint32_t)(((uint64_t)(65536u + q[1] * 1280u) * 17895697u) >> 16), ph = (uint32_t)((uint64_t)a16 * 73013u);
            for (int x = 0; x < FG_VIS_D; x++) {
                int y = (cy4 + ((A4 * SIN(ph + inc * (uint32_t)x)) >> 15)) >> 4;
                pxd(V, x, y, v); pxd(V, x, y + 1, v);
            }
        } else if (e->m == FGY_SH) {                            /* SH: sawtooth teeth; WAVE multiplies them, CUTOFF sharpens them */
            int A4 = mul8(mul8(96 + mul8(q[3], 256), v), sc8), ex = 256 + q[3] * 3, n = ex >> 8, fr8 = ex & 255;
            uint32_t teeth = 196608u + q[1] * 2304u;
            for (int x = 0; x < FG_VIS_D; x++) {
                uint32_t f = ((uint32_t)x * teeth / 240u + a16 * 2u) & 0xFFFFu, pw = 65536u;
                for (int k = 0; k < n; k++) pw = (pw * f) >> 16;
                pw = (uint32_t)(((uint64_t)pw * (65536u - ((uint32_t)fr8 << 8) + ((fr8 * f) >> 8))) >> 16);   /* f^e entre potencias enteras */
                pxd(V, x, (cy4 + ((A4 * ((int)pw - 32768) * 2) >> 16)) >> 4, v);
            }
        } else if (e->m == FGY_FM) {                            /* FM: Lissajous of the ratio */
            int A4 = mul8(mul8(160 + mul8(q[2], 416), sc8), v);
            uint32_t R = RATIO[mini(8, p[1] * 9 / 127)], aph = (uint32_t)((uint64_t)a16 * 31291u), p3 = q[3] * 8010487u;
            for (int j = 0; j < 260; j++) {
                uint32_t tt = TURN(260) * (uint32_t)j;
                px4(V, cx4 + ((A4 * SIN((uint32_t)(((uint64_t)tt * R) >> 8) + aph)) >> 15), cy4 + ((A4 * SIN(tt + p3)) >> 15), v);
            }
        } else if (e->m == FGY_CUERDAS) {                       /* STRINGS: three detuned strands that beat against each other */
            int A4 = mul8(mul8(80 + mul8(q[2], 200), v), sc8);
            uint32_t ph = (uint32_t)((uint64_t)a16 * 20000u), det = (uint32_t)q[1] * 90000u;
            for (int k = 0; k < 3; k++) {
                uint32_t inc = TURN(240) * 3u + (uint32_t)(k - 1) * (det >> 4), p0 = ph * (uint32_t)(k + 1) + (seed >> k);
                for (int x = 0; x < FG_VIS_D; x++) pxd(V, x, (cy4 + ((A4 * SIN(p0 + inc * (uint32_t)x)) >> 15) + (k - 1) * 48) >> 4, mul8(v, 200 + k * 28));
            }
        } else if (e->m == FGY_TEXTURA) {                       /* TEXTURE: grains that float and scatter */
            int nd = 20 + mul8(q[1], 120), spr = 300 + mul8(q[3], 1800), r4 = 8 + mul8(q[2], 40);
            uint32_t drift = (uint32_t)((uint64_t)a16 * 400u);
            for (int i = 0; i < nd; i++) {
                int x4 = cx4 + (int)(((int32_t)h16(seed, (uint32_t)i) - 32768) * spr >> 15) + (int)((drift * (uint32_t)(1 + (i & 3))) >> 16);
                int y4 = cy4 + (int)(((int32_t)h16(seed, (uint32_t)i + 777u) - 32768) * (spr / 2) >> 15) - (int)(drift >> 17);
                disc(V, x4, y4, r4, mul8(v, 120 + (int)(h16(seed, (uint32_t)i + 99u) >> 9)));
            }
        } else if (e->m == FGY_DRON) {                          /* DRONE: bursts of running lines */
            int nl = 10 + mul8(q[2], 40), wv = 40 + mul8(q[3], 240);
            uint32_t run = (uint32_t)((uint64_t)a16 * (60000u + q[2] * 900u));
            for (int i = 0; i < nl; i++) {
                int y0 = cy4 + (int)(((int32_t)h16(seed, (uint32_t)i) - 32768) * 900 >> 15);
                int x0 = (int)((h16(seed, (uint32_t)i + 31u) * 240u + (run >> 16) * (uint32_t)(2 + (i & 3))) % 300u) - 30, len = 20 + (int)(h16(seed, (uint32_t)i + 57u) % 60u);
                for (int x = x0; x < x0 + len; x++) pxd(V, x, (y0 + ((wv * SIN((uint32_t)x * 30000000u + run)) >> 15)) >> 4, mul8(v, 90 + (int)((uint32_t)(x - x0) * 166u / (uint32_t)len)));
            }
        } else if (e->m == FGY_DUB) {                           /* DUB: the faders, pulsing with the echo */
            int lv[4] = {q[1], q[2], q[3], q[3] / 2}, wob = mul8(q[5], 12);
            for (int k = 0; k < 4; k++) {
                int h4 = mul8(mul8(lv[k] * 6 + 160, v), sc8) + ((wob * SIN((uint32_t)((uint64_t)a16 * 90000u) + (uint32_t)k * 0x40000000u)) >> 15) * 16;
                int x4 = cx4 - 360 + k * 240;
                for (int y4 = cy4 - h4; y4 <= cy4; y4 += 16) for (int xx = 0; xx < 160; xx += 16) px4(V, x4 + xx, y4, mul8(v, 160 + k * 24));
            }
        } else if (e->m == FGY_RESONADOR) {                     /* RESONATOR: rings at the ratios of its material */
            static const uint16_t RR[4][4] = {{256, 512, 768, 1024}, {256, 706, 1383, 2287}, {256, 410, 573, 763}, {256, 594, 1088, 1697}};
            const uint16_t *rr = RR[mini(3, p[1] * 3 / 127)];
            for (int k = 0; k < 4; k++) {
                int r4 = mul8(mul8(mul8(160 + k * 30, 256 + (int)(rr[k] >> 3)), sc8), 128 + mul8(k8, 128));
                ring(V, cx4, cy4, r4, 20, mul8(v, 256 - k * 40), q[6] * 2, seed + (uint32_t)k * 77777u);
            }
        } else {                                                /* SAMPLE and the 0.10 engines: bars in their column; each engine with how many and at what rhythm */
            int nb = 2 + (int)(e->m % 5u), bw = 56 / nb, H4 = mul8(mul8(mul8(240 + mul8(q[2], 420), v), sc8), 256 - mul8(k8, 200));
            uint32_t sp = (uint32_t)(e->m * 9000u + 20000u), ph = (uint32_t)((uint64_t)a16 * sp);
            for (int k = 0; k < nb; k++) {
                int h4 = mul8(H4, 96 + (int)((h16(seed, (uint32_t)k) >> 9) + ((SIN(ph + (uint32_t)k * 0x30000000u) >> 8) + 128) / 2));
                int x = 8 + slot * 56 + k * bw + bw / 2 - 1;
                for (int y4 = cy4 - h4; y4 <= cy4 + h4; y4 += 16) { pxd(V, x, y4 >> 4, v); pxd(V, x + 1, y4 >> 4, v); }
            }
        }
        V->clip1 = 0; V->tex = 0;
        return; }
    }
}

/* ---- vistas fijas ---- */

static void renderMixer(fg_vis_t *V, const fg_vis_ui_t *ui)
{
    fg_zero(V->buf, (unsigned)V->w * V->h / 2u);
    unsigned MU = ui->has_pend ? ui->pend : ui->mute;
    for (int t = 0; t < 8; t++) {
        int x04 = 80 + t * 470, cx4 = x04 + 184, vol = ui->mix[t][0], pan = ui->mix[t][1], dly = ui->mix[t][2], rev = ui->mix[t][3];
        int off = ((MU >> t) & 1u) || (ui->solo && !((ui->solo >> t) & 1u)), dim = off ? 90 : 256;
        int fh = (vol * 320 + 127) / 254, top = 196 - fh;
        if ((MU >> t) & 1u) {
            for (int x4 = x04; x4 < x04 + 368; x4 += 16) { px4(V, x4, 195 * 16, 154); px4(V, x4, 196 * 16, 154); }
        } else {
            for (int y = top; y <= 196; y += 2) { px4(V, x04, y * 16, mul8(141, dim)); px4(V, x04 + 22 * 16, y * 16, mul8(141, dim)); }
            for (int x4 = x04; x4 < x04 + 368; x4 += 32) px4(V, x4, top * 16, mul8(141, dim));
            int lh = mini(fh, (int)((isqrt((uint32_t)V->level[t] * 2u) * 170u + 128u) >> 8));
            for (int y = 196 - lh; y <= 196; y++) for (int x4 = x04 + 48; x4 < x04 + 320; x4 += 16) px4(V, x4, y * 16, mul8(((ui->solo >> t) & 1u) ? 256 : 218, dim));
            int pxm4 = cx4 + (pan - 64) * 144 / 64;
            for (int y = 20; y < 25; y++) { px4(V, pxm4, y * 16, dim); px4(V, pxm4 + 16, y * 16, dim); }
            /* at the top, in dots: delay (top row) and reverb (bottom); the reverb used to be a gray halo that was confused with off */
            int nd = (dly * 10 + 127) / 254, nr = (rev * 10 + 127) / 254;
            for (int d = 0; d < nd; d++) for (int yy = 10; yy <= 11; yy++) { px4(V, x04 + (2 + d * 4) * 16, yy * 16, dim); px4(V, x04 + (3 + d * 4) * 16, yy * 16, dim); }
            for (int d = 0; d < nr; d++) for (int yy = 15; yy <= 16; yy++) { px4(V, x04 + (2 + d * 4) * 16, yy * 16, dim); px4(V, x04 + (3 + d * 4) * 16, yy * 16, dim); }
        }
    }   /* (the track numbers, on/off/solo in color, are put on top by the box: fg_box_draw) */
}

/* (erases a pixel: the dark number on the filled box) */
static void pxz(fg_vis_t *V, int x, int y)
{
    if ((unsigned)x >= FG_VIS_D || (unsigned)y >= FG_VIS_D) return;
    unsigned x0 = V->xm[x], x1 = V->xm[x + 1], y0 = V->ym[y], y1 = V->ym[y + 1];
    if (x1 == x0) x1++;
    if (y1 == y0) y1++;
    for (unsigned yy = y0; yy < y1; yy++) for (unsigned xx = x0; xx < x1; xx++) { uint8_t *b = V->buf + yy * (V->w >> 1) + (xx >> 1); *b &= (xx & 1u) ? 0xF0u : 0x0Fu; }
}
static void number_z(fg_vis_t *V, unsigned n, int cx, int cy, int s)
{
    unsigned d[3], len = 0;
    do { d[len++] = n % 10u; n /= 10u; } while (n && len < 3);
    for (unsigned i = 0; i < len; i++) {
        int x0 = cx + (int)(2 * i + 1 - len) * s * 2 - 3 * s / 2;
        for (int y = 0; y < 5; y++) for (int x = 0; x < 3; x++) {
            if (!((DIG[d[len - 1 - i]][y] >> (2 - x)) & 1u)) continue;
            for (int a = 0; a < s; a++) for (int c = 0; c < s; c++) pxz(V, x0 + x * s + a, cy + y * s + c);
        }
    }
}
/* PATTERNS: with steps, filled box and dark number; empty, just the border. The playing one has a frame; the queued one blinks */
static void renderPatterns(fg_vis_t *V, const fg_vis_ui_t *ui)
{
    for (uint32_t i = 0, n = (uint32_t)V->w * V->h / 2u; i < n; i++) V->buf[i] = (uint8_t)((V->buf[i] >> 2) & 0x33u);
    int blink = (int)((ui->now_ms / 180u) & 1u);
    for (int i = 0; i < 16; i++) {
        int x = 22 + (i & 3) * 52, y = 14 + (i >> 2) * 44, cur = i == ui->cur, used = (ui->used >> i) & 1u;
        int v = cur || used ? 256 : 110;
        if (i == ui->queued && i != ui->cur && blink) v = used ? 0 : 256;
        if (used && v) for (int yy = 0; yy < 34; yy++) for (int xx = 0; xx < 40; xx++) pxd(V, x + xx, y + yy, v);
        else {
            int e = v ? v : 110;
            for (int xx = 0; xx < 40; xx++) { pxd(V, x + xx, y, e); pxd(V, x + xx, y + 33, e); }
            for (int yy = 0; yy < 34; yy++) { pxd(V, x, y + yy, e); pxd(V, x + 39, y + yy, e); }
        }
        if (cur) {
            for (int xx = -4; xx < 44; xx++) for (int k = 0; k < 2; k++) { pxd(V, x + xx, y - 4 + k, 256); pxd(V, x + xx, y + 36 + k, 256); }
            for (int yy = -4; yy < 38; yy++) for (int k = 0; k < 2; k++) { pxd(V, x - 4 + k, y + yy, 256); pxd(V, x + 42 + k, y + yy, 256); }
        }
        if (used && v) number_z(V, (unsigned)i + 1, x + 20, y + 10, 3);
        else number(V, (unsigned)i + 1, (x + 20) * 16, (y + 10) * 16, v ? v : 110, 3);
    }
}


/* ---- sigils: one per track, strokes drawn every frame at full intensity (so the 1-bit screen shows them solid), moving with the
 * track's level (the morph, 0..256) and a slow phase. Coordinates are design pixels from the centre; the stamps are discs of
 * radius SG_R4 (1/16 px), so the stroke is 4.5 px. Cropped by the screen edges (the "bleed") because the clip is the screen ---- */
#define SG_R4 36
#define SG_CX 120
#define SG_CY 116
/* a full-strength disc of the sigil's strokes: the same pixels as disc(v = 255), but written a row at a time straight into the 4-bit
 * buffer (only when the screen is the 240 × 240 design, so a design pixel is a screen pixel; otherwise the general routine) */
static void sg_disc(fg_vis_t *V, int cx4, int cy4, int r4)
{
    if (V->w != FG_VIS_D || V->h != FG_VIS_D) { disc(V, cx4, cy4, r4, 255); return; }
    int ya = (cy4 - r4 + 15) >> 4, yb = (cy4 + r4) >> 4, r2 = r4 * r4;
    if (ya < 0) ya = 0;
    if (yb > FG_VIS_D - 1) yb = FG_VIS_D - 1;
    for (int y = ya; y <= yb; y++) {
        int dy = y * 16 - cy4, hw = (int)isqrt((uint32_t)(r2 - dy * dy));
        int xa = (cx4 - hw + 15) >> 4, xb = (cx4 + hw) >> 4;
        if (xa < 0) xa = 0;
        if (xb > FG_VIS_D - 1) xb = FG_VIS_D - 1;
        if (xa > xb) continue;
        uint8_t *r = V->buf + (unsigned)y * (FG_VIS_D >> 1);
        int x = xa;
        if (x & 1) { r[x >> 1] |= 15u; x++; }
        for (; x + 1 <= xb; x += 2) r[x >> 1] = 0xFFu;
        if (x <= xb) r[x >> 1] |= 0xF0u;
    }
}
static void sg_pt(int x, int y, int *ox, int *oy) { *ox = (SG_CX + x) * 16; *oy = (SG_CY + y) * 16; }
static void sg_dot(fg_vis_t *V, int x, int y, int r) { int a, b; sg_pt(x, y, &a, &b); sg_disc(V, a, b, r * 16); }
static void sg_line(fg_vis_t *V, int x0, int y0, int x1, int y1)
{
    int ax, ay, bx, by;
    sg_pt(x0, y0, &ax, &ay); sg_pt(x1, y1, &bx, &by);
    int dx = bx - ax, dy = by - ay;
    int len = (int)isqrt((uint32_t)(dx * dx + dy * dy)), n = len / (SG_R4 - 4) + 1;
    for (int i = 0; i <= n; i++) sg_disc(V, ax + dx * i / n, ay + dy * i / n, SG_R4);
}
/* an ellipse arc from phase a0 forward by span (32-bit phases) */
static void sg_arc(fg_vis_t *V, int cx, int cy, int rx, int ry, uint32_t a0, uint32_t span)
{
    int rmax = rx > ry ? rx : ry;
    int n = (int)(((uint64_t)span * (uint32_t)rmax * 6u * 16u) >> 32) / (SG_R4 - 4) + 2;
    for (int i = 0; i <= n; i++) {
        uint32_t a = a0 + (uint32_t)(((uint64_t)span * (uint32_t)i) / (uint32_t)n);
        int ax, ay; sg_pt(cx + (int)((COS(a) * (int64_t)rx) >> 15), cy + (int)((SIN(a) * (int64_t)ry) >> 15), &ax, &ay);
        sg_disc(V, ax, ay, SG_R4);
    }
}
static void sg_ring(fg_vis_t *V, int cx, int cy, int r) { sg_arc(V, cx, cy, r, r, 0, 0xFFFFFFFFu); }
static void sg_rot(int x, int y, uint32_t a, int *ox, int *oy)
{
    int32_t c = COS(a), s = SIN(a);
    *ox = (int)(((int64_t)x * c - (int64_t)y * s) >> 15); *oy = (int)(((int64_t)x * s + (int64_t)y * c) >> 15);
}
static void sg_poly(fg_vis_t *V, const int8_t *p, int n, int closed, uint32_t rot, int px, int py)   /* points relative to (px, py), rotated about it */
{
    int fx = 0, fy = 0, lx = 0, ly = 0;
    for (int i = 0; i < n; i++) {
        int x, y; sg_rot(p[2 * i] - px, p[2 * i + 1] - py, rot, &x, &y); x += px; y += py;
        if (i) sg_line(V, lx, ly, x, y); else { fx = x; fy = y; }
        lx = x; ly = y;
    }
    if (closed) sg_line(V, lx, ly, fx, fy);
}
static void sg_tri(fg_vis_t *V, int r, uint32_t base)
{
    int x[3], y[3];
    for (int k = 0; k < 3; k++) { uint32_t a = base + TURN(3) * (uint32_t)k; x[k] = (int)((COS(a) * (int64_t)r) >> 15); y[k] = (int)((SIN(a) * (int64_t)r) >> 15); }
    for (int k = 0; k < 3; k++) sg_line(V, x[k], y[k], x[(k + 1) % 3], y[(k + 1) % 3]);
}
/* WRAITH: a howling dog's head in profile, facing right. Points are x, y from the centre, y down */
static const int8_t DOG_HEAD[] = {    /* neck back, skull, ear (tip), forehead, muzzle, nose, upper lip, open jaw, throat */
    -64, 88,  -58, 20,  -54, -26,  -46, -84,  -20, -38,  4, -34,  26, -20,  72, -8,  80, 0,  76, 12,  30, 20,
};
static const int8_t DOG_JAW[] = { 36, 28,  72, 34,  70, 48,  26, 52,  -2, 90,  -16, 100 };
static const int8_t DOG_EAR2[] = { -32, -34,  -20, -76,  -2, -34 };
static void sg_dog(fg_vis_t *V, int m, uint32_t ph)
{
    uint32_t tilt = (uint32_t)(-(int32_t)((uint32_t)m * 0x00D00000u));          /* the head tilts up as it howls (up to ~-18 deg... then more) */
    const int px = -40, py = 60;
    sg_poly(V, DOG_HEAD, (int)(sizeof DOG_HEAD / 2), 0, tilt, px, py);
    sg_poly(V, DOG_JAW, (int)(sizeof DOG_JAW / 2), 0, tilt + (uint32_t)(m * 0x00060000u), px, py);   /* the jaw drops a little more */
    sg_poly(V, DOG_EAR2, 3, 0, tilt, px, py);
    int ex, ey; sg_rot(14 - px, -14 - py, tilt, &ex, &ey); sg_dot(V, ex + px, ey + py, 6);     /* the eye */
    sg_rot(78 - px, -4 - py, tilt, &ex, &ey); sg_dot(V, ex + px, ey + py, 7);                  /* the nose */
    if (m > 40) {                                                                    /* the howl: sound arcs in front of the muzzle */
        sg_rot(96 - px, -30 - py, tilt, &ex, &ey);
        for (int k = 0; k < 3; k++) if (m > 40 + k * 60) sg_arc(V, ex + px - 6, ey + py + 6, 26 + k * 20, 26 + k * 20, 0xE0000000u, 0x30000000u);
    }
    (void)ph;
}
static void sg_draw(fg_vis_t *V, unsigned t, int m, uint32_t ph)
{
    switch (t & 7u) {
    case 0:                                                                          /* TOMB: the inverted triangle turns upright with the level */
        sg_tri(V, 74, 0x40000000u + (uint32_t)m * 0x00800000u);
        sg_ring(V, 0, 0, 96); sg_ring(V, 0, 0, 22);
        sg_line(V, -96, 0, -70, 0); sg_line(V, 70, 0, 96, 0);
        break;
    case 1: {                                                                        /* HEX: two triangles, counter-rotating */
        uint32_t a = ph + (uint32_t)m * 0x00200000u;
        sg_tri(V, 84, a); sg_tri(V, 84, 0x80000000u - a);
        sg_ring(V, 0, 0, 98); sg_dot(V, 0, 0, 8);
        break; }
    case 2: {                                                                        /* KNELL: the bell swings, arcs widen with the decay */
        int sw = (int)((SIN(ph * 3u) * (int64_t)m) >> 15) / 8;
        sg_arc(V, 0, -6, 46, 52, 0x80000000u, 0x80000000u);
        sg_line(V, -46, -6, -62, 44); sg_line(V, 46, -6, 62, 44); sg_line(V, -70, 52, 70, 52);
        sg_dot(V, sw, 66, 9); sg_ring(V, 0, -66, 8);
        for (int k = 0; k < 2; k++) {
            int r = 82 + k * 16 + m / 10;
            sg_arc(V, 0, 8, r, r, 0xD2000000u, 0x0A000000u); sg_arc(V, 0, 8, r, r, 0x8C000000u, 0x0A000000u);
        }
        break; }
    case 3: {                                                                        /* RITE: a five-point star with a ring of nodes, counter-rotating */
        uint32_t a = ph;
        int x[5], y[5];
        for (int k = 0; k < 5; k++) { uint32_t q = a + TURN(5) * (uint32_t)k + 0xC0000000u; x[k] = (int)((COS(q) * 80ll) >> 15); y[k] = (int)((SIN(q) * 80ll) >> 15); }
        for (int k = 0; k < 5; k++) sg_line(V, x[k], y[k], x[(k + 2) % 5], y[(k + 2) % 5]);
        int n = 3 + m / 52;
        for (int k = 0; k < n; k++) { uint32_t q = 0x80000000u - a + TURN(n) * (uint32_t)k; sg_dot(V, (int)((COS(q) * 98ll) >> 15), (int)((SIN(q) * 98ll) >> 15), 6); }
        break; }
    case 4: sg_dog(V, m, ph); break;                                                 /* WRAITH: the dog */
    case 5: {                                                                        /* COVEN: three rings that spread apart with the level */
        int d = 24 + m / 8;
        for (int k = 0; k < 3; k++) { uint32_t q = 0x40000000u + TURN(3) * (uint32_t)k + (ph >> 3); sg_ring(V, (int)((COS(q) * (int64_t)d) >> 15), (int)((SIN(q) * (int64_t)d) >> 15), 52); }
        sg_dot(V, 0, 0, 6);
        break; }
    case 6: {                                                                        /* WARD: an eye; it opens and the pupil dilates */
        int h = 34 + m / 8, hw = 92;
        int r = (hw * hw + h * h) / (2 * h), c = r - h;
        int px = -hw, py = 0;
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            px = -hw;
            for (int x = -hw; x <= hw; x += 8) {
                int yy = (int)isqrt((uint32_t)(r * r - x * x)) - c;
                if (x != -hw) sg_line(V, px, py * sgn, x, yy * sgn); else if (0) {}
                px = x; py = yy;
            }
            sg_line(V, px, py * sgn, hw, 0);
        }
        sg_ring(V, 0, 0, 28); sg_dot(V, 0, 0, 8 + m / 24);
        for (int k = -2; k <= 2; k++) sg_line(V, k * 30, -h - 14, k * 36, -h - 36);
        break; }
    default: {                                                                       /* OMEN: the moon, new to crescent with the level */
        uint32_t th = (uint32_t)m * 0x00400000u;
        int rx = (int)((COS(th) * 78ll) >> 15);
        sg_arc(V, 0, 0, 78, 78, 0xC0000000u, 0x80000000u);                           /* the lit rim (right) */
        sg_arc(V, 0, 0, rx < 0 ? -rx : rx, 78, 0xC0000000u, 0x80000000u);            /* the terminator */
        sg_arc(V, 0, 0, 78, 78, 0x40000000u, 0x80000000u);                           /* the dark rim, in the same stroke */
        sg_dot(V, -92, -50, 4); sg_dot(V, -70, 70, 3); sg_dot(V, 92, -80, 3);
        break; }
    }
}

/* ---- API ---- */

uint32_t fg_vis_size(unsigned w, unsigned h, unsigned hist)
{
    uint32_t stride = (w + 7u) / 8u;
    return (uint32_t)w * h / 2u + hist * stride * h + (FG_VIS_BAND + 2u) * w + FG_VIS_BAND * w + w;
}

void fg_vis_init(fg_vis_t *V, void *mem, unsigned w, unsigned h, unsigned hist, uint32_t seed)
{
    fg_zero(V, sizeof *V);
    fg_zero(mem, fg_vis_size(w, h, hist));
    V->w = (uint16_t)w; V->h = (uint16_t)h; V->hist_n = (uint16_t)hist; V->stride = (uint16_t)((w + 7u) / 8u);
    for (unsigned i = 0; i <= FG_VIS_D; i++) { V->xm[i] = (uint16_t)(i * w / FG_VIS_D); V->ym[i] = (uint16_t)(i * h / FG_VIS_D); }
    V->buf = (uint8_t *)mem;
    V->hist = V->buf + (uint32_t)w * h / 2u;
    V->sa = V->hist + (uint32_t)hist * V->stride * h;
    V->sb = V->sa + (FG_VIS_BAND + 2u) * w;
    V->row = V->sb + FG_VIS_BAND * w;
    V->rng = seed ? seed : 1u;
    V->brk = 65536u;
    V->push_slot = V->src_slot = -1;
}

void fg_vis_hit(fg_vis_t *V, unsigned t, unsigned m, unsigned vel, const uint8_t p[8], uint32_t now_ms)
{
    if (((V->mute >> t) & 1u) || (V->solo && !((V->solo >> t) & 1u))) return;
    if (V->nents >= FG_VIS_ENTS) { for (int i = 1; i < V->nents; i++) V->ents[i - 1] = V->ents[i]; V->nents--; }
    fg_vis_ent_t *e = &V->ents[V->nents++];
    e->t = (uint8_t)t; e->m = (uint8_t)m;
    for (int i = 0; i < 8; i++) { e->p[i] = p[i]; e->q[i] = (uint16_t)((p[i] * 256u + 63u) / 127u); }
    e->vq = (uint16_t)(vel * 256u / 127u);
    e->seed = fg_rand(&V->rng); e->born = now_ms;
}
void fg_vis_level(fg_vis_t *V, unsigned t, int32_t peak)
{
    int32_t d = (int32_t)(((int64_t)V->level[t] * 27853) >> 15);
    V->level[t] = peak > d ? peak : d;
}
void fg_vis_frame(fg_vis_t *V, const fg_vis_ui_t *ui)
{
    uint32_t now = ui->now_ms, dt = now - V->last_ms, perf = ui->perf;
    V->last_ms = now; V->mute = ui->mute; V->solo = ui->solo; V->view = ui->view; V->perf = perf;
    for (int k = 0; k < 4; k++) V->kmov[k] = ui->kmov[k];
    V->kph += dt * 6000000u;
    if (ui->anim) V->sph += dt * 400000u;                      /* (the sigil, ~1 turn in 10 s, only while something moves, so a quiet screen stays still and isn't resent) */
    V->beat_ph += dt * ui->bpm * 286331u;                     /* sixteenths: bpm/15000 per ms */

    if (perf & FGP_BRAKE) V->brk = V->brk > 786u ? V->brk - 786u : 0; else V->brk = 65536u;
    uint32_t slow = (perf & FGP_HALF) ? V->brk >> 1 : V->brk;
    if (!(perf & FGP_FREEZE)) {                               /* trails: ×0.86 per frame, slower with HALF TIME / BRAKE */
        uint32_t d8 = exp2neg((14260u * slow) >> 16) >> 8;
        d8 += ((256u - d8) * V->kmov[1] * 3u) >> 10;          /* K2: the trails last longer while it moves */
        if (d8 < 256u) {                                      /* (in 4 bits: random rounding per frame, on average it falls the same as in 8) */
            uint8_t lut[16];
            unsigned bias = R16(V) >> 8;
            for (unsigned k = 0; k < 16u; k++) lut[k] = (uint8_t)((k * d8 + bias) >> 8);
            for (uint32_t i = 0, n = (uint32_t)V->w * V->h / 2u; i < n; i++) { unsigned b = V->buf[i]; V->buf[i] = (uint8_t)(lut[b >> 4] << 4 | lut[b & 15u]); }
        }
    }

    int w = 0;
    for (int i = 0; i < V->nents; i++) {
        const fg_vis_ent_t *e = &V->ents[i];
        uint32_t a16 = (uint32_t)((((uint64_t)(now - e->born) * 4294967u) >> 16) * slow >> 16), L = lifeOf(e);
        if (a16 > L) continue;
        if (ui->view == FG_VIEW_VIS) {
            int32_t lv = V->level[e->t], x = lv * 8 / 5;          /* sqrt(min(1, nivel·1.6)) */
            int sc8 = 90 + (int)((3u * isqrt((uint32_t)(x > 32768 ? 32768 : x) * 2u)) >> 1);
            draw(V, e, a16, (int)(((a16 << 14) / ((L >> 2) | 1u)) >> 8), sc8);
        }
        if (w != i) V->ents[w] = *e;
        w++;
    }
    V->nents = (uint16_t)w;
    if (ui->view == FG_VIEW_VIS) {                /* the selected track's sigil, over the trails */
        int32_t lv = V->level[ui->sel & 7u] * 8 / 5;
        int tgt = ui->morph1 ? (int)ui->morph1 - 1 : (int)((lv > 32768 ? 32768 : lv) >> 7);
        V->mor += (int16_t)((tgt - V->mor) / 3);             /* (it follows, it does not jump) */
        V->clip1 = 0; V->tex = 0;
        sg_draw(V, ui->sel, V->mor < 0 ? 0 : V->mor > 256 ? 256 : V->mor, V->sph);
    }
    if (ui->view == FG_VIEW_MIX) renderMixer(V, ui);
    if (ui->view == FG_VIEW_PAT) renderPatterns(V, ui);

    /* what the bands will do: which frame is stored, which one is read (repeat / stutter / reverse) */
    V->push_slot = V->src_slot = -1;
    V->gate_off = (perf & FGP_GATE) && V->beat_ph >= 0x80000000u;
    V->riser_seed = fg_rand(&V->rng) | 1u;
    if (ui->view != FG_VIEW_VIS || !V->hist_n) return;
    unsigned N = V->hist_n, rep2 = (perf & FGP_STUT32) ? 1 : (perf & FGP_STUT16) ? 2 : (perf & FG_VIS_REP8) ? 4 : (perf & FG_VIS_REP4) ? 8 : 0;
    if (!(rep2 && V->loop_id == rep2)) {                      /* while repeating, the history stays still */
        V->push_slot = (int16_t)V->hp;
        V->hp = (uint16_t)((V->hp + 1u) % N);
        if (V->hn < N) V->hn++;
    }
    unsigned cur = (V->hp + N - 1u) % N;
    if (rep2) {
        if (V->loop_id != rep2) {
            unsigned fr = (rep2 * 450u + ui->bpm / 2u) / ui->bpm;
            V->loop_id = (uint8_t)rep2; V->loop_n = 0;
            V->loop_fr = (uint16_t)(fr < 2 ? 2 : fr > N ? N : fr); V->loop_base = (uint16_t)cur;
        }
        unsigned k = V->loop_fr - 1u - (V->loop_n++ % V->loop_fr);
        if (k > V->hn - 1u) k = V->hn - 1u;
        V->src_slot = (int16_t)((V->loop_base + N - k) % N);
    } else V->loop_id = 0;
    if (perf & FGP_REV) {
        unsigned k = (V->loop_n++ % 60u) * 2u;
        if (k > V->hn - 1u) k = V->hn - 1u;
        V->src_slot = (int16_t)((cur + N - k) % N);
    }
}

static void dither(const uint8_t *src, unsigned w, unsigned y, uint8_t *out)
{
    const uint8_t *th = BAYER + (y & 3u) * 4u;
    for (unsigned x = 0; x < w; x += 8) {
        uint8_t b = 0;
        for (unsigned k = 0; k < 8 && x + k < w; k++) if (src[x + k] > th[(x + k) & 3u]) b |= (uint8_t)(0x80u >> k);
        out[x >> 3] = b;
    }
}

void fg_vis_band(fg_vis_t *V, unsigned y0, unsigned rows, uint8_t *out)
{
    unsigned W = V->w, H = V->h, F = (unsigned)V->stride * H;
    if (y0 >= H) return;
    if (rows > FG_VIS_BAND) rows = FG_VIS_BAND;
    if (y0 + rows > H) rows = H - y0;
    int vis = V->view == FG_VIEW_VIS;
    uint32_t perf = vis ? V->perf : 0;
    if (!vis) { for (unsigned r = 0; r < rows; r++) { unpack(V, y0 + r, V->row); dither(V->row, W, y0 + r, out + r * V->stride); } return; }

    if (V->push_slot >= 0) for (unsigned r = 0; r < rows; r++) { unpack(V, y0 + r, V->row); dither(V->row, W, y0 + r, V->hist + V->push_slot * F + (y0 + r) * V->stride); }
    for (int r = -1; r <= (int)rows; r++) {                   /* the band plus one row above and below (for LOWPASS) */
        int y = (int)y0 + r;
        y = y < 0 ? 0 : y >= (int)H ? (int)H - 1 : y;
        uint8_t *d = V->sa + (unsigned)(r + 1) * W;
        if (V->src_slot >= 0) {
            const uint8_t *b = V->hist + V->src_slot * F + (unsigned)y * V->stride;
            for (unsigned x = 0; x < W; x++) d[x] = (b[x >> 3] >> (7u - (x & 7u))) & 1u ? 255 : 0;
        } else unpack(V, (unsigned)y, d);
    }
    for (unsigned r = 0; r < rows; r++) {
        const uint8_t *c = V->sa + (r + 1) * W, *u = c - W, *dn = c + W;
        uint8_t *o = V->sb + r * W;
        unsigned y = y0 + r;
        if ((perf & FGP_LP) && y >= 1 && y + 1 < H) {
            o[0] = c[0]; o[W - 1] = c[W - 1];
            for (unsigned x = 1; x + 1 < W; x++) o[x] = (uint8_t)(((2u * c[x] + c[x - 1] + c[x + 1] + u[x] + dn[x]) * 34u) >> 8);
        } else fg_copy(o, c, W);
        if (perf & FGP_HP) {
            fg_copy(V->row, o, W);
            for (unsigned x = 2; x < W; x++) { int d = V->row[x] - V->row[x - 2]; d = (d < 0 ? -d : d) * 5 / 2; o[x] = (uint8_t)(d > 255 ? 255 : d); }
        }
    }
    if (perf & FGP_BITS) for (unsigned r = 0; r < rows; r++) {
        unsigned rb = ((y0 + r) & ~7u) - y0;
        uint8_t *o = V->sb + r * W;
        const uint8_t *b = V->sb + rb * W;
        for (unsigned x = W; x-- > 0;) o[x] = b[x & ~7u];
    }
    if (perf & FGP_THROW) {                                   /* ECHO: a copy shifted to the right */
        unsigned dx = 16u * W / FG_VIS_D;
        if (!dx) dx = 1;
        for (unsigned r = 0; r < rows; r++) {
            uint8_t *o = V->sb + r * W;
            fg_copy(V->row, o, W);
            for (unsigned x = dx; x < W; x++) { unsigned v = (V->row[x - dx] * 141u) >> 8; if (o[x] < v) o[x] = (uint8_t)v; }
        }
    }
    if (V->kmov[2] > 8u) for (unsigned r = 0; r < rows; r++) {   /* K3: it pixelates */
        unsigned bk = 1u + V->kmov[2] * 7u / 256u, rb = ((y0 + r) / bk) * bk;
        uint8_t *o = V->sb + r * W;
        const uint8_t *src = rb >= y0 ? V->sb + (rb - y0) * W : o;
        for (unsigned x = W; x-- > 0;) o[x] = src[(x / bk) * bk];
    }
    if (V->kmov[0] > 8u) for (unsigned r = 0; r < rows; r++) {   /* K1: the image undulates from side to side */
        int sh = (SIN((y0 + r) * 9000000u + V->kph) * (int)V->kmov[0]) >> 18;
        if (!sh) continue;
        uint8_t *o = V->sb + r * W;
        fg_copy(V->row, o, W);
        for (unsigned x = 0; x < W; x++) { int s = (int)x - sh; o[x] = s >= 0 && s < (int)W ? V->row[s] : 0; }
    }
    if (V->kmov[3] > 8u) for (unsigned r = 0; r < rows; r++) {   /* K4: brilla */
        uint8_t *o = V->sb + r * W;
        unsigned add = V->kmov[3] / 6u;
        for (unsigned x = 0; x < W; x++) { unsigned y = o[x] + (o[x] ? add : 0u); o[x] = (uint8_t)(y > 255u ? 255u : y); }
    }
    if (V->gate_off) fg_zero(V->sb, rows * W);
    if (perf & FGP_RISER) {                                   /* RISER: sparks that gather at the bottom; the same in all bands */
        uint32_t s = V->riser_seed, n = 600u * W * H / (FG_VIS_D * FG_VIS_D);
        for (uint32_t i = 0; i < n; i++) {
            uint32_t r = fg_rand(&s) >> 16, k = r >> 12, f = r & 0xFFFu;
            uint32_t pw = POW06[k] + (((uint32_t)(POW06[k < 16 ? k + 1 : 16] - POW06[k]) * f) >> 12);
            uint32_t y = H - ((pw * H) >> 16), x = ((fg_rand(&s) >> 16) * W) >> 16, v = 102u + (((fg_rand(&s) >> 16) * 153u) >> 16);
            if (y >= y0 && y < y0 + rows) V->sb[(y - y0) * W + x] = (uint8_t)v;
        }
    }
    for (unsigned r = 0; r < rows; r++) dither(V->sb + r * W, W, y0 + r, out + r * V->stride);
}
