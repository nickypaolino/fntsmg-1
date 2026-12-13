#include "fg_mix.h"

static const uint16_t COMB[4] = {1116, 1188, 1277, 1356}, AP[2] = {556, 441};
/* DELAY TIME: 8 divisions, in half sixteenths: 1/32 1/16 3/32 1/8 3/16 1/4 3/8 1/2 */
static const uint8_t DIV[8] = {1, 2, 3, 4, 6, 8, 12, 16};

void fg_mix_init(fg_mix_t *m)
{
    fg_zero(m, sizeof *m);
    for (int t = 0; t < FG_TRACKS; t++) { m->st[t].v[FGX_VOL] = 100; m->st[t].v[FGX_PAN] = 64; m->st[t].v[FGX_FILT] = 64; m->st[t].v[FGX_DUCK] = 64; }
    for (int c = 0; c < 4; c++) { m->cl[c].len = COMB[c] / FG_REV_DIV; m->cr[c].len = (uint16_t)((COMB[c] + 23u) / FG_REV_DIV); }
    for (int a = 0; a < 2; a++) { m->al[a].len = AP[a] / FG_REV_DIV; m->ar[a].len = (uint16_t)((AP[a] + 23u) / FG_REV_DIV); }
    static const uint8_t FX0[FGF_N] = {4, 50, 70, 70, 60, 64, 0, 30};
    for (int i = 0; i < FGF_N; i++) m->fx[i] = FX0[i];
    m->comp_gain = 4096;
    for (int i = 0; i < 12; i++) m->pk[i][0] = m->pk[i][1] = 64;
    m->seed = 0xfacade1u;
    fg_mix_tempo(m, 5337);
}

void fg_mix_xrev(fg_mix_t *m, unsigned t, int32_t v) { if (t < FG_TRACKS) m->st[t].xrev = v; }
void fg_mix_perfk(fg_mix_t *m, unsigned bit, unsigned i, unsigned v)
{
    if (bit < 12u && i < 2u) m->pk[bit][i] = (uint8_t)(v > 127u ? 127u : v);
    if (bit == 3u) m->gate_len = m->step * (m->pk[3][0] < 43u ? 2u : m->pk[3][0] < 86u ? 1u : 0u) + (m->pk[3][0] >= 86u ? m->step / 2u : 0u);
}
void fg_mix_strip(fg_mix_t *m, unsigned t, unsigned which, unsigned v)
{
    if (t >= FG_TRACKS || which >= FGX_STRIP) return;
    fg_strip_t *s = &m->st[t];
    s->v[which] = (uint8_t)(v > 127u ? 127u : v);
    if (which == FGX_FILT) {                                /* below 64: lows (18 kHz .. 60 Hz); above: highs (20 Hz .. 8 kHz) */
        unsigned f = s->v[FGX_FILT];
        uint32_t hz = f < 64u ? (uint32_t)(((uint64_t)60u * fg_exp2_q16(f * 65536u * 82u / 640u)) >> 16)
                              : (uint32_t)(((uint64_t)20u * fg_exp2_q16((f - 64u) * 65536u * 86u / 630u)) >> 16);
        if (hz > 15000u) hz = 15000u;
        s->ff_t = (uint16_t)fg_svf2_f(hz);
        if (!s->ff) s->ff = s->ff_t;
        s->fq = 30000;                                      /* (a little fixed resonance: the knob is WIDTH) */
    }
}
void fg_mix_mute(fg_mix_t *m, unsigned t, unsigned mute, unsigned solo)
{
    if (t < FG_TRACKS) { m->st[t].mute = (uint8_t)mute; m->st[t].solo = (uint8_t)solo; }
}
void fg_mix_fx(fg_mix_t *m, unsigned which, unsigned v)
{
    if (which >= FGF_N) return;
    m->fx[which] = (uint8_t)(v > 127u ? 127u : v);
    if (which == FGF_DTIME) fg_mix_tempo(m, m->step);
}
void fg_mix_tempo(fg_mix_t *m, uint32_t step)
{
    m->step = step;
    uint32_t d = step * DIV[m->fx[FGF_DTIME] * 8u / 128u] / 2u;
    uint32_t top = (FG_DLEN - 1u) << FG_DLY_HALF;               /* (dlen is still in 44 kHz samples) */
    m->dlen_t = d >= top ? top : d < 16u ? 16u : d;
    if (!m->dlen) m->dlen = m->dlen_t;                          /* (at the start, all at once; then it glides like tape) */
    m->gate_len = step;
    fg_mix_perfk(m, 3, 0, m->pk[3][0]);
}
void fg_mix_perf(fg_mix_t *m, uint32_t flags)
{
    if ((flags & FGP_RISER) && !(m->perf & FGP_RISER)) { m->riser_t = 0; m->rs.lo = m->rs.bp = 0; }
    if ((flags & (FGP_LP | FGP_HP)) && !(m->perf & (FGP_LP | FGP_HP))) m->fsweep = 0;
    if ((flags & FGP_FREEZE) && !(m->perf & FGP_FREEZE)) m->frz_t = 0;
    m->perf = flags;
}

static int32_t comb(fg_comb_t *c, int32_t x, int32_t fb, int32_t damp)
{
    int32_t y = c->buf[c->pos];
    c->lp = y + fg_mul15(c->lp - y, damp);
    c->buf[c->pos] = (int16_t)fg_clamp16(x + fg_mul15(c->lp, fb));
    if (++c->pos >= c->len) c->pos = 0;
    return y;
}
/* a comb with the read point moved: d8 = delay in Q8 samples (interpolated); writes over its whole buffer */
static int32_t comb_mod(fg_comb_t *c, int32_t x, int32_t fb, int32_t damp, uint32_t d8)
{
    const unsigned N = sizeof c->buf / sizeof c->buf[0];
    unsigned di = d8 >> 8, f = d8 & 255u;
    unsigned r0 = c->pos >= di ? c->pos - di : c->pos + N - di, r1 = r0 ? r0 - 1u : N - 1u;
    int32_t y = c->buf[r0] + (((c->buf[r1] - c->buf[r0]) * (int32_t)f) >> 8);
    c->lp = y + fg_mul15(c->lp - y, damp);
    c->buf[c->pos] = (int16_t)fg_clamp16(x + fg_mul15(c->lp, fb));
    if (++c->pos >= N) c->pos = 0;
    return y;
}
static int32_t allpass(fg_ap_t *a, int32_t x)
{
    int32_t b = a->buf[a->pos];
    a->buf[a->pos] = (int16_t)fg_clamp16(x + (b >> 1));
    if (++a->pos >= a->len) a->pos = 0;
    return b - x;
}

/* DJ filter: 64 nothing; below low-pass from 18 kHz to 140 Hz; above high-pass from 20 Hz to 5 kHz */
static void dj_coef(fg_mix_t *m)
{
    int32_t v = m->fx[FGF_FILT], q = 23000;
    if (m->perf & FGP_LP) { if (m->fsweep < 127) m->fsweep += 2; v = m->pk[0][0] != 64u ? m->pk[0][0] / 2 : 64 - m->fsweep / 2; q = 36000 - m->pk[0][1] * 260; }
    if (m->perf & FGP_HP) { if (m->fsweep < 127) m->fsweep += 2; v = m->pk[1][0] != 64u ? 64 + m->pk[1][0] / 2 : 64 + m->fsweep / 2; q = 36000 - m->pk[1][1] * 260; }
    if (v > 60 && v < 68) { m->fmode = 0; return; }
    uint32_t fc;
    if (v <= 60) { m->fmode = -1; fc = (uint32_t)(((uint64_t)140u * fg_exp2_q16((uint32_t)(v * 7 * 65536 / 60))) >> 16); }
    else { m->fmode = 1; fc = (uint32_t)(((uint64_t)20u * fg_exp2_q16((uint32_t)((v - 68) * 8 * 65536 / 59))) >> 16); }
    m->ff = fg_svf2_f(fc > 15000u ? 15000u : fc);
    m->fq = q < 3000 ? 3000 : q;
}

void fg_mix_render(fg_mix_t *m, int32_t *const in[FG_TRACKS], int32_t *outl, int32_t *outr, unsigned n)
{
    int32_t L[FG_BLOCK], R[FG_BLOCK], ds[FG_BLOCK], rs[FG_BLOCK];
    fg_zero(L, n * 4u); fg_zero(R, n * 4u); fg_zero(ds, n * 4u); fg_zero(rs, n * 4u);
    unsigned any_solo = 0;
    for (int t = 0; t < FG_TRACKS; t++) any_solo |= m->st[t].solo;
    /* the kick leads: the other tracks sit 3 dB down and its hit ducks them ~4 dB (immediate attack, ~120 ms return) */
    int32_t duck[FG_BLOCK];
    unsigned pump = !(m->st[0].mute || (any_solo && !m->st[0].solo));
    if (pump) {
        int32_t e = m->pump_env;
        for (unsigned i = 0; i < n; i++) {
            int32_t a = in[0][i] < 0 ? -in[0][i] : in[0][i];
            if (a > e) e = a; else e -= (e >> 12) + 1;
            if (e < 0) e = 0;
            int32_t d = e * 3; if (d > 32767) d = 32767;
            duck[i] = d;
        }
        m->pump_env = e;
    }

    /* tracks: volume without jumps, constant-power pan, post-fader sends */
    for (int t = 0; t < FG_TRACKS; t++) {
        fg_strip_t *s = &m->st[t];
        int32_t target = fg_amount(s->v[FGX_VOL], 32767), mtarget = (s->mute || (any_solo && !s->solo)) ? 0 : 32767;
        int32_t g = s->gain, step = (target - g) / (int32_t)n, mg = s->mgain, mstep = (mtarget - mg) / (int32_t)n;
        uint32_t th = (uint32_t)s->v[FGX_PAN] * (0x40000000u / 127u);
        int32_t gl = fg_sin(th + 0x40000000u), gr = fg_sin(th);
        int32_t sd = fg_amount(s->v[FGX_DLY], 32767), sr = fg_amount(s->v[FGX_REV], 32767) + s->xrev, pk = 0;
        if (sr > 32767) sr = 32767;
        unsigned wid = s->v[FGX_WIDTH], wdel = 20u + wid * 7u / 4u;   /* WIDTH: 0.5 .. 5.5 ms on the other side */
        int32_t wg = (int32_t)wid * 200;
        if (s->ff && s->ff != s->ff_t) s->ff += (s->ff_t - s->ff + (s->ff_t > s->ff ? 1 : -1)) / 2;   /* (by half per block) */
        unsigned filt = s->v[FGX_FILT] != 64u && s->ff, sat = s->v[FGX_SAT];
        int32_t drive = 4096 + (int32_t)sat * 150, dk = (int32_t)s->v[FGX_DUCK] * 195;   /* SIDECHAIN 64 = the usual ~4 dB */
        int32_t *x = in[t];
        int32_t cl = s->pgl, cr = s->pgr, csd = s->psd, csr = s->psr;   /* pan and sends: from the previous block to this one */
        int32_t sl_ = (gl - cl) / (int32_t)n, sr_ = (gr - cr) / (int32_t)n, sds = (sd - csd) / (int32_t)n, srs = (sr - csr) / (int32_t)n;
        unsigned mfull = mg == 32767 && mtarget == 32767;   /* playing: the track passes through untouched */
        for (unsigned i = 0; i < n; i++) {
            g += step; mg += mstep; cl += sl_; cr += sr_; csd += sds; csr += srs;
            int32_t y = mfull ? x[i] : (x[i] = fg_mul15(x[i], mg));   /* the silenced track also comes out silent over USB */
            if (filt) { fg_svf2(&s->sv, y, s->ff, s->fq); y = s->v[FGX_FILT] < 64u ? s->sv.lo : s->sv.hi; }
            if (sat) y = fg_soft((int32_t)(((int64_t)y * drive) >> 12));
            y = fg_mul15(y, g);
            if (t > 0) y = fg_mul15(pump && dk ? y - fg_mul15(y, fg_mul15(duck[i], dk)) : y, 23170);
            if (wid) {                                          /* the side that gets delayed opens up, the other stays */
                s->wd[s->ww & (FGX_WD - 1u)] = (int16_t)fg_clamp16(y);
                int32_t dly = s->wd[(uint8_t)(s->ww - wdel)];
                s->ww++;
                L[i] += fg_mul15(y, cl); R[i] += fg_mul15(y - fg_mul15(y, wg) + fg_mul15(dly, wg), cr);
            } else { L[i] += fg_mul15(y, cl); R[i] += fg_mul15(y, cr); }
            if (csd) ds[i] += fg_mul15(y, csd);
            if (csr) rs[i] += fg_mul15(y, csr);
            int32_t a = y < 0 ? -y : y; if (a > pk) pk = a;
        }
        s->gain = target; s->mgain = mtarget; s->peak = pk; s->pgl = gl; s->pgr = gr; s->psd = sd; s->psr = sr;
    }

    /* ping-pong delay synced to the tempo */
    int32_t fb = (int32_t)m->fx[FGF_DFB] * 245, tone = 30000 - (int32_t)m->fx[FGF_DTONE] * 220;
    if (m->perf & FGP_THROW) {                                  /* K1 how much it repeats, K2 its tone */
        int32_t f2 = 18000 + m->pk[4][0] * 115;
        if (fb < f2) fb = f2;
        if (m->pk[4][1] != 64u) tone = 30000 - (int32_t)m->pk[4][1] * 220;
    }
    /* reverb: 4 combs + 2 all-pass per side */
    int32_t rfb = 22937 + (int32_t)m->fx[FGF_RSIZE] * 72, damp = 26000 - (int32_t)m->fx[FGF_RTONE] * 180;
    unsigned freeze = (m->perf & FGP_FREEZE) != 0;
    if (freeze) { rfb = 32767 - (127 - (int32_t)m->pk[5][0]) / 4; damp = m->pk[5][1] < 64u ? (64 - (int32_t)m->pk[5][1]) * 300 : 0; }   /* K1 size, K2 tone */
    if (FG_REV_HALF) damp = fg_mul15(damp, damp);               /* the same cutoff with half the steps */
    int32_t dla = 32767 - tone;                                 /* delay tone: at half rate, 1 - (1 - a)^2 */
    if (FG_DLY_HALF) dla = 2 * dla - fg_mul15(dla, dla);
    (void)dla;
    dj_coef(m);
    unsigned pdl = 1u + (unsigned)m->fx[FGF_RSIZE] * 440u / 127u;   /* (SIZE: the pre-delay grows with the room) */
    (void)pdl;
    for (unsigned i = 0; i < n; i++) {
        int32_t din = ds[i];
        if (m->perf & FGP_THROW) din += (L[i] + R[i]) >> 1;
#if FG_DLY_HALF
        /* one step every two samples with the average of the two, the output interpolates (like the reverb) */
        int32_t yl, yr;
        m->dacc += din;
        if (m->dph) {
            if (m->dlen != m->dlen_t) m->dlen += m->dlen < m->dlen_t ? 1u : (uint32_t)-1;   /* another tempo: the length glides (1 per step) */
            uint32_t rp = (m->dpos - (m->dlen >> 1)) & (FG_DLEN - 1u);
            int32_t sl = m->dl[rp], sr = m->dr[rp];
            if (m->dlen & 1u) { uint32_t rq = (rp - 1u) & (FG_DLEN - 1u); sl = (sl + m->dl[rq]) >> 1; sr = (sr + m->dr[rq]) >> 1; }   /* medio paso a 22 kHz: interpola */
            m->dlpl += fg_mul15(sl - m->dlpl, dla); m->dlpr += fg_mul15(sr - m->dlpr, dla);
            int32_t fbl = fg_mul15(m->dlpr, fb), fbr = fg_mul15(m->dlpl, fb);
            m->dhl += fg_mul15(fbl - m->dhl, 934); m->dhr += fg_mul15(fbr - m->dhr, 934);   /* high-pass ~100 Hz: no mud in the lows */
            m->dl[m->dpos] = (int16_t)fg_clamp16(fg_soft((m->dacc >> 1) + fbl - m->dhl));   /* and saturates softly, doesn't clip */
            m->dr[m->dpos] = (int16_t)fg_clamp16(fg_soft(fbr - m->dhr));
            m->dpos = (m->dpos + 1u) & (FG_DLEN - 1u);
            m->dacc = 0;
            m->dpl = m->dcl; m->dpr = m->dcr; m->dcl = sl; m->dcr = sr;
            yl = m->dpl; yr = m->dpr;
        } else {
            yl = (m->dpl + m->dcl) >> 1; yr = (m->dpr + m->dcr) >> 1;
        }
        m->dph ^= 1u;
#else
        if (m->dlen != m->dlen_t) m->dlen += m->dlen < m->dlen_t ? 1u : (uint32_t)-1;
        uint32_t rp = (m->dpos - m->dlen) & (FG_DLEN - 1u);
        int32_t yl = m->dl[rp], yr = m->dr[rp];
        m->dlpl += fg_mul15(yl - m->dlpl, 32767 - tone); m->dlpr += fg_mul15(yr - m->dlpr, 32767 - tone);
        m->dl[m->dpos] = (int16_t)fg_clamp16(din + fg_mul15(m->dlpr, fb));
        m->dr[m->dpos] = (int16_t)fg_clamp16(fg_mul15(m->dlpl, fb));
        m->dpos = (m->dpos + 1u) & (FG_DLEN - 1u);
#endif
        /* FREEZE: what's sounding when it's turned on (the whole mix, ~90 ms) goes into the reverb, which no longer lets go of anything:
         * it keeps sounding like a pad, on top of what follows */
        int32_t rin = freeze ? (m->frz_t < 4096u ? (L[i] + R[i]) >> 3 : 0) : rs[i] >> 3, wl = 0, wr = 0;
        if (freeze) m->frz_t++;
#if FG_REV_HALF
        /* one reverb step every two samples with the average of the two; the output interpolates between the last two
         * steps (1.5 samples of delay) */
        m->racc += rin;
        if (m->rph) {
            int32_t x = m->racc >> 1;
            m->racc = 0;
            m->rpd[m->rpdw] = (int16_t)fg_clamp16(x);                          /* pre-delay: 0..20 ms with SIZE */
            x = m->rpd[(m->rpdw - pdl) & 511u]; m->rpdw = (uint16_t)((m->rpdw + 1u) & 511u);
            m->rlfo += 85000u;                                                 /* ~0.4 Hz */
            int32_t mo = fg_sin(m->rlfo) * 6, mo2 = fg_sin(m->rlfo + 0x40000000u) * 6;   /* ±6 muestras */
            wl += comb_mod(&m->cl[0], x, rfb, damp, ((uint32_t)m->cl[0].len << 8) + (uint32_t)(mo >> 7));
            wr += comb_mod(&m->cr[0], x, rfb, damp, ((uint32_t)m->cr[0].len << 8) + (uint32_t)(mo2 >> 7));
            for (int c = 1; c < 4; c++) { wl += comb(&m->cl[c], x, rfb, damp); wr += comb(&m->cr[c], x, rfb, damp); }
            for (int a = 0; a < 2; a++) { wl = allpass(&m->al[a], wl); wr = allpass(&m->ar[a], wr); }
            m->rpl = m->rcl; m->rpr = m->rcr; m->rcl = wl; m->rcr = wr;
            wl = m->rpl; wr = m->rpr;
        } else {
            wl = (m->rpl + m->rcl) >> 1; wr = (m->rpr + m->rcr) >> 1;
        }
        m->rph ^= 1u;
#else
        for (int c = 0; c < 4; c++) { wl += comb(&m->cl[c], rin, rfb, damp); wr += comb(&m->cr[c], rin, rfb, damp); }
        for (int a = 0; a < 2; a++) { wl = allpass(&m->al[a], wl); wr = allpass(&m->ar[a], wr); }
#endif
        if (freeze) { L[i] += yl + wl + (wl >> 1); R[i] += yr + wr + (wr >> 1); }   /* (frozen, louder) */
        else { L[i] += yl + (wl >> 1); R[i] += yr + (wr >> 1); }
    }

    /* riser: noise through a band that rises from 300 Hz to 9 kHz over 3 s */
    if (m->perf & FGP_RISER) {
        for (unsigned i = 0; i < n; i++) {
            if ((i & 15u) == 0) {
                uint32_t t = m->riser_t < 132354u ? m->riser_t : 132354u;
                uint32_t fc = (uint32_t)(((uint64_t)300u * fg_exp2_q16((uint32_t)(((uint64_t)t * 5u * 65536u) / 132354u))) >> 16);
                m->riser_amp = (int32_t)(t / 6u);
                m->riser_f = fg_svf2_f(fc);
                m->riser_t += 4u + m->pk[6][0] / 5u;                 /* K1: faster or slower */
            }
            fg_svf2(&m->rs, fg_noise(&m->seed), m->riser_f, 12000 - (int32_t)m->pk[6][1] * 80);
            int32_t r = fg_mul15(m->rs.bp, m->riser_amp > 22000 ? 22000 : m->riser_amp);
            L[i] += r; R[i] += r;
        }
    }

    /* bus maestro: filtro DJ, drive, bits, gate, compresor, limitador */
    int32_t drive_t = 4096 + (int32_t)m->fx[FGF_DRIVE] * 160;
    int32_t drive = m->drv ? m->drv : drive_t, dstep = (drive_t - drive) / (int32_t)n;   /* DRIVE: from the previous block to this one */
    m->drv = drive_t;
    int32_t pk = 0;
    for (unsigned i = 0; i < n; i++) {
        int32_t l = L[i], r = R[i];
        if (m->fmode) {
            fg_svf2(&m->fl, l, m->ff, m->fq); fg_svf2(&m->fr, r, m->ff, m->fq);
            l = m->fmode < 0 ? m->fl.lo : m->fl.hi; r = m->fmode < 0 ? m->fr.lo : m->fr.hi;
        }
        drive += dstep;
        if (m->fx[FGF_DRIVE] || drive != drive_t) {
            l = fg_soft((int32_t)(((int64_t)l * drive) >> 12)); r = fg_soft((int32_t)(((int64_t)r * drive) >> 12));
        }
        if (m->perf & FGP_BITS) {
            unsigned rate = 1u + m->pk[2][1] * 10u / 127u, bits = 6u + m->pk[2][0] * 8u / 127u;   /* K1 how many bits go, K2 rate */
            int32_t keep = ~(int32_t)((1u << bits) - 1u);
            if (m->crush_cnt++ % rate == 0) { int32_t h = (~keep + 1) >> 1; m->crush_l = (l + h) & keep; m->crush_r = (r + h) & keep; }
            l = m->crush_l; r = m->crush_r;
        }
        if (m->perf & FGP_GATE) {
            if (++m->gate_pos >= m->gate_len) m->gate_pos = 0;
            unsigned w = m->pk[3][1] < 16u ? 16u : m->pk[3][1] > 112u ? 112u : m->pk[3][1];   /* K2: how much it sounds (64 = half) */
            if (m->gate_pos >= (uint32_t)(((uint64_t)m->gate_len * w) >> 7)) { l = 0; r = 0; }
        }
        int32_t a = l < 0 ? -l : l, b = r < 0 ? -r : r;
        if (b > a) a = b;
        if (a > pk) pk = a;
        L[i] = l; R[i] = r;
    }
    /* per-block compressor: immediate attack, ~150 ms return */
    if (pk > m->comp_env) m->comp_env = pk; else m->comp_env -= (m->comp_env >> 4);
    int32_t thr = (int32_t)(((int64_t)32767 << 16) / (int64_t)fg_exp2_q16(m->fx[FGF_COMP] * 4u * 65536u / 127u));   /* 0 .. -24 dB */
    int32_t want = m->comp_env > thr ? (int32_t)(((int64_t)thr << 12) / m->comp_env) : 4096;
    int32_t makeup = (int32_t)((fg_exp2_q16(m->fx[FGF_COMP] * 2u * 65536u / 127u)) >> 4);   /* hasta +12 dB, Q12 */
    int32_t g0 = m->comp_gain, gstep = (want - g0) / (int32_t)n;
    for (unsigned i = 0; i < n; i++) {
        g0 += gstep;
        int32_t gm = (int32_t)(((int64_t)g0 * makeup) >> 12);
        int32_t l = (int32_t)(((int64_t)L[i] * gm) >> 12), r = (int32_t)(((int64_t)R[i] * gm) >> 12);
        l = l * 2 / 3; r = r * 2 / 3;
        m->dc_l += (l * 256 - m->dc_l) >> 10; m->dc_r += (r * 256 - m->dc_r) >> 10;   /* removes DC (~7 Hz) before the clipping */
        outl[i] += fg_soft(l - (m->dc_l >> 8)); outr[i] += fg_soft(r - (m->dc_r >> 8));
    }
    m->comp_gain = want;
}

/* Tape: what sounds is always recorded; the tape FX read it in a loop (stutter), backwards (reverse),
 * at half speed (half time) or braking to a stop. They combine: stutter + reverse = backwards loop. */
void fg_mix_tape(fg_mix_t *m, int32_t *outl, int32_t *outr, unsigned n)
{
    uint32_t tape = m->perf & FGP_TAPE;
    if (tape && !m->tape_prev) {
        m->anchor = m->capw; m->rpos = 0; m->speed = 65536;
        if (tape & (FGP_HALF | FGP_BRAKE)) m->rpos = (uint64_t)(-((int64_t)(m->step * 4u) << 32));   /* starts a while back */
    }
    if ((tape & (FGP_STUT16 | FGP_STUT32)) != (m->tape_prev & (FGP_STUT16 | FGP_STUT32))) {
        m->loop_len = (tape & FGP_STUT32) ? m->step / 2u : m->step;
        { unsigned k = (tape & FGP_STUT32) ? m->pk[8][0] : m->pk[7][0];    /* K1: from a quarter to twice the piece */
          m->loop_len = k < 32u ? m->loop_len / 4u : k < 56u ? m->loop_len / 2u : k < 80u ? m->loop_len : m->loop_len * 2u; }
        m->anchor = m->capw; m->rpos = 0;
    }
    m->tape_prev = tape;
    for (unsigned i = 0; i < n; i++) {
        if (m->capw & 1u) {                                     /* each pair: its average, at 22 kHz (half the memory) */
            uint32_t k = (m->capw >> 1) & (FG_CAP / 2u - 1u);
            m->capl[k] = (int16_t)fg_clamp16((m->cpl + outl[i]) >> 1);
            m->capr[k] = (int16_t)fg_clamp16((m->cpr + outr[i]) >> 1);
        } else { m->cpl = outl[i]; m->cpr = outr[i]; }
        m->capw++;
        int32_t target = tape ? 32767 : 0;
        m->xf += (target - m->xf) >> 6;                        /* ~3 ms crossfade: no clicks */
        if (m->xf < 8 && !tape) continue;
        /* speed: half time at half; the brake falls from 1 to 0 in ~1 s */
        int32_t sp = 65536;
        if (tape & FGP_HALF) sp = 16384 + (int32_t)m->pk[10][0] * 258;     /* K1: from a quarter to three quarters */
        if (tape & FGP_REV) sp = 32768 + (int32_t)m->pk[9][0] * 516;       /* K1: reversa a media .. doble velocidad */
        if (tape & FGP_BRAKE) { if (m->speed > 0) m->speed -= 1 + (127 - (int32_t)m->pk[11][0]) / 16; if (m->speed < 0) m->speed = 0; sp = (int32_t)(((int64_t)sp * m->speed) >> 16); }
        else m->speed = 65536;
        int64_t step = (int64_t)sp << 16;                       /* Q32.32 */
        int64_t rp = (int64_t)m->rpos;
        if (tape & FGP_REV) rp -= step; else rp += step;
        uint32_t back;
        if (tape & (FGP_STUT16 | FGP_STUT32)) {                 /* loop of the last piece */
            int64_t L = (int64_t)m->loop_len << 32;
            while (rp >= 0) rp -= L;
            while (rp < -L) rp += L;
        } else {
            int64_t lim = -((int64_t)(FG_CAP - 256u) << 32);
            if (rp > -(int64_t)(1LL << 32) && !(tape & FGP_REV) && sp >= 65536) rp = -(int64_t)(1LL << 32);
            if (rp < lim) rp = lim;
        }
        back = (uint32_t)(-(rp >> 32));
        if (m->capw - (m->anchor - back) > FG_CAP - 256u) {    /* the read point ended up further back than what the tape holds */
            m->anchor += FG_CAP / 2u;                           /* (medio tiempo, freno): salta media cinta adelante */
        }
        m->rpos = (uint64_t)rp;
        uint32_t fr = (uint32_t)((uint64_t)rp >> 16) & 0xFFFFu;
        uint32_t pos = m->anchor - back - 2u;                   /* (two back: the head's pair may not be complete) */
        fr = ((pos & 1u) << 15) + (fr >> 1);
        uint32_t i0 = (pos >> 1) & (FG_CAP / 2u - 1u), i1 = (i0 + 1u) & (FG_CAP / 2u - 1u);
        int32_t l = m->capl[i0] + (int32_t)(((int64_t)(m->capl[i1] - m->capl[i0]) * (int32_t)fr) >> 16);
        int32_t r = m->capr[i0] + (int32_t)(((int64_t)(m->capr[i1] - m->capr[i0]) * (int32_t)fr) >> 16);
        if (tape & FGP_BRAKE) { l = fg_mul15(l, m->speed >> 1); r = fg_mul15(r, m->speed >> 1); }   /* the tape turns off when it stops */
        outl[i] += fg_mul15(l - outl[i], m->xf);
        outr[i] += fg_mul15(r - outr[i], m->xf);
    }
}

#define LIM_CEIL 31500                                          /* −0.34 dBFS: the highest it lets through */
static int32_t lim_need(int32_t pk) { return pk > LIM_CEIL ? (int32_t)(((int64_t)LIM_CEIL << 15) / pk) : 32768; }
void fg_mix_limit(fg_mix_t *m, int32_t *outl, int32_t *outr, unsigned n)
{
    int32_t pk = 0;
    for (unsigned i = 0; i < n; i++) {
        int32_t a = outl[i] < 0 ? -outl[i] : outl[i], b = outr[i] < 0 ? -outr[i] : outr[i];
        if (a > pk) pk = a;
        if (b > pk) pk = b;
    }
    if (!m->lim_g) m->lim_g = 32768;
    int32_t want = lim_need(pk), w2 = lim_need(m->lim_pk);
    if (w2 < want) want = w2;                                   /* what comes out now (the previous block) and what's coming */
    if (want > m->lim_g) want = m->lim_g + ((want - m->lim_g) >> 4);   /* sube despacio (~50 ms) */
    if (want > 32768 - 16) want = 32768;
    int32_t g = m->lim_g, step = (want - g) / (int32_t)n;
    for (unsigned i = 0; i < n; i++) {
        unsigned k = (m->lim_w + i) & (FG_BLOCK - 1u);
        int32_t l = m->lim_l[k], r = m->lim_r[k];
        m->lim_l[k] = outl[i]; m->lim_r[k] = outr[i];
        g += step;
        if (g == 32768) { outl[i] = l; outr[i] = r; }
        else { outl[i] = (int32_t)(((int64_t)l * g) >> 15); outr[i] = (int32_t)(((int64_t)r * g) >> 15); }
    }
    m->lim_w = (uint16_t)((m->lim_w + n) & (FG_BLOCK - 1u));
    m->lim_g = want; m->lim_pk = pk;
}
