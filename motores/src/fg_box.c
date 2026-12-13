/* La caja en C (ver fg_box.h). La interfaz es la de caja/index.html, función por función: target() dice qué
 * hace cada perilla según la página y lo que esté sostenido; press/release, whitePress/blackPress y encoder()
 * llevan los mismos nombres. Los textos van en mayúsculas (la letra de la pantalla solo tiene mayúsculas). */
#include <stddef.h>
#include "fg_box.h"
#include "fg_dsp.h"
#include "fg_lang.h"

/* la app (fg_box_proto.h, incluido al final) */
static void px_init(void);
static void px_tick(fg_box_t *b);
static int px_take_buf(int user);                          /* (comparte pack_buf con el guardado) */

/* ------------------------------------------------------------------ tablas --- */

static const char *const TN[8] = {"TOMB", "HEX", "KNELL", "RITE", "WRAITH", "COVEN", "WARD", "OMEN"};   /* (los sigilos: iguales en los tres idiomas) */
#define DSAMPLE 2u                                       /* SAMPLE en la percusión (en los sintes: FGY_SAMPLE) */
/* Los motores de cada pista (0.10). Cada uno tiene su lugar en el proyecto (s.model, s.p[t][m]), que no se mueve entre
 * versiones: los de antes siguen donde estaban y los nuevos van después. ALGO los recorre en ORD. Los que salieron
 * (APLAUSO, CUERDAS, TEXTURA) conservan su lugar, pero no se eligen: al abrir un proyecto pasan a GONE.
 * CAND: el motor nuevo de ese lugar (fg_cand.h); CN_OLD es el de siempre de la pista; CN_PLACA, la PLACA en PERC. */
enum { CN_OLD = 255, CN_PLACA = 254 };
static const uint8_t NSTORE[8] = {4, 5, 4, 5, 16, 16, 16, 16};
#define CYN {CN_OLD, CN_OLD, CN_OLD, CN_OLD, CN_OLD, CN_OLD, CN_OLD, CN_OLD, CN_OLD, FGC_CUATRO, FGC_PLIEGUE, FGC_TABLA, FGC_OXIDO, FGC_ENJAMBRE, FGC_FASE, FGC_ORGANO}
static const uint8_t CAND[8][FBX_NM] = {{CN_OLD, CN_OLD, CN_OLD, FGC_IMPACTO}, {CN_OLD, CN_OLD, CN_OLD, FGC_CAJA909, FGC_PALMAS},
                                        {CN_OLD, CN_OLD, CN_OLD, FGC_METALICO}, {CN_OLD, CN_OLD, CN_OLD, FGC_PARCHE, CN_PLACA}, CYN, CYN, CYN, CYN};
static const uint8_t ORD_D[4][5] = {{0, 3, 1, 2}, {0, 3, 4, 2}, {0, 3, 1, 2}, {0, 1, 3, 4, 2}};
static const uint8_t NORD_D[4] = {4, 4, 4, 5};
static const uint8_t ORD_Y[14] = {FGY_SH, FGY_ACIDO, FGY_FM, 9, 13, 14, 10, 11, 12, 15, FGY_DRON, FGY_DUB, FGY_RESONADOR, FGY_SAMPLE};
static unsigned nord(unsigned t) { return t < 4 ? NORD_D[t] : 14u; }
static unsigned ord_at(unsigned t, unsigned k) { return t < 4 ? ORD_D[t][k] : ORD_Y[k]; }
static unsigned ord_of(unsigned t, unsigned m) { for (unsigned k = 0; k < nord(t); k++) if (ord_at(t, k) == m) return k; return 0; }
/* el que reemplaza a uno que salió (255: no salió) */
static unsigned gone(unsigned t, unsigned m)
{
    if (t == 1 && m == 1) return 4;                      /* APLAUSO -> PALMAS */
    if (t >= 4 && (m == FGY_CUERDAS || m == FGY_TEXTURA)) return 11;   /* -> TABLA */
    return 255;
}
static unsigned model_ok(unsigned t, unsigned m) { if (m >= NSTORE[t]) return ord_at(t, 0); unsigned g = gone(t, m); return g != 255 ? g : m; }
/* los nombres de los motores no se traducen: "\1" adelante (fg_lang.c lo quita) */
static const char *const MNAME[4][5] = {{"\1BARRIDO", "\1MEMBRANA", "\1SAMPLE", "\1IMPACTO"}, {"\1CAJA", "\1APLAUSO", "\1SAMPLE", "\1CAJA 909", "\1PALMAS"},
                                        {"\1GRANIZO", "\1PLACA", "\1SAMPLE", "\1METÁLICO"}, {"\1GOTA", "\1CHATARRA", "\1SAMPLE", "\1PARCHE", "\1PLACA"}};
static const char *const YNAME[16] = {"\1SH", "\1ÁCIDO", "\1FM", "\1CUERDAS", "\1TEXTURA", "\1DRON", "\1DUB", "\1RESONADOR", "\1SAMPLE",
                                      "\1CUATRO", "\1PLIEGUE", "\1TABLA", "\1ÓXIDO", "\1ENJAMBRE", "\1FASE", "\1ÓRGANO"};
const char *fbx_model_name(unsigned t, unsigned m) { return t >= 4 ? YNAME[m % 16u] : MNAME[t % 4u][m % NSTORE[t % 4u]]; }
#define SAMPLE_L {"AFINACIÓN", "SAMPLE", "PUNTO INICIO", "CAÍDA", "FILTRO", "DEGRADAR", "MODO"}
static const char *const PLAB_D[4][3][7] = {
    {{"TONO", "BARRIDO", "CAÍDA", "PLEGAR", "SATURACIÓN", "CLIC", "PUNCH"}, {"TONO", "TENSIÓN", "CAÍDA", "MATERIAL", "DUREZA", "SATURACIÓN", "PUNCH"},
     SAMPLE_L},
    {{"TONO", "CUERPO", "RUIDO", "CAÍDA", "BRILLO", "CLIC", "PUNCH"}, {"TONO", "CANTIDAD", "SEPARACIÓN", "CAÍDA", "SALA", "COLOR", "PUNCH"},
     SAMPLE_L},
    {{"GRANOS", "CAÍDA", "BRILLO", "RESONANCIA", "ATAQUE", "TAMAÑO", "PUNCH"}, {"TONO", "CAÍDA", "FORMA", "BRILLO", "DUREZA", "DESAFINA", "PUNCH"}, SAMPLE_L},
    {{"TONO", "DIRECCIÓN", "RESONANCIA", "DUREZA", "REBOTE", "MATERIAL", "PUNCH"}, {"TONO", "CAOS", "RESONADOR", "CAÍDA", "ASPEREZA", "DEGRADAR", "RUIDO"}, SAMPLE_L}};
static const char *const PLAB_Y[FGY_MODELS][7] = {
    {"NOTA", "ONDA", "SUB", "FILTRO", "RESONANCIA", "ENVOLVENTE", "TIPO ADSR"}, {"NOTA", "FILTRO", "RESONANCIA", "ENVOLVENTE", "CAÍDA", "ONDA", "PORTAMENTO"},
    {"NOTA", "RAZÓN", "ÍNDICE", "FEEDBACK", "GOLPE", "CAÍDA", "RUGIDO"}, {"NOTA", "DESAFINACIÓN", "BRILLO", "CORO", "ATAQUE", "LIBERACIÓN", "SUB"},
    {"NOTA", "SAMPLE", "POSICIÓN", "MOVIMIENTO", "BRILLO", "REVERB", "LIBERACIÓN"}, {"NOTA", "BATIMIENTO", "ONDA", "DERIVA", "BRILLO", "CHORUS", "SATURACIÓN"},
    {"NOTA", "ACORDE", "FILTRO", "CAÍDA", "ECO", "TIEMPO", "SUCIEDAD"}, {"NOTA", "MATERIAL", "CAÍDA", "ROCE", "BRILLO", "RETORNO", "VIBRATO"}, SAMPLE_L};

typedef struct { const char *name; uint8_t p[8]; } preset_t;
/* presets de fábrica: 20 por motor, en motores/tools/presets.py (de ahí sale fg_presets.h con el NIVEL ya igualado) */
#include "fg_presets.h"
#define NP_(a) (sizeof(a) / sizeof(a[0]))
/* (los de SAMPLE en el bombo y la caja son los de MUESTRA, que se convierten al leerlos: preset_p) */
static const preset_t *const PR_D[4][3] = {{PR_BARRIDO, PR_MEMB, PR_KMUESTRA}, {PR_CAJA, PR_APLAUSO, PR_SMUESTRA}, {PR_GRANIZO, PR_PLACA, 0}, {PR_GOTA, PR_CHATARRA, 0}};
static const uint8_t PRN_D[4][3] = {{NP_(PR_BARRIDO), NP_(PR_MEMB), NP_(PR_KMUESTRA)}, {NP_(PR_CAJA), NP_(PR_APLAUSO), NP_(PR_SMUESTRA)}, {NP_(PR_GRANIZO), NP_(PR_PLACA), 0},
                                    {NP_(PR_GOTA), NP_(PR_CHATARRA), 0}};
static const preset_t *const PR_Y[FGY_MODELS] = {PR_SH, PR_ACIDO, PR_FM, PR_CUERDAS, PR_TEXTURA, PR_DRON, PR_DUB, PR_RESON, 0};
static const uint8_t PRN_Y[FGY_MODELS] = {NP_(PR_SH), NP_(PR_ACIDO), NP_(PR_FM), NP_(PR_CUERDAS), NP_(PR_TEXTURA), NP_(PR_DRON), NP_(PR_DUB), NP_(PR_RESON), 0};
#define PRC_(a) {a, NP_(a)}
static const struct { const preset_t *p; uint8_t n; } PR_C[FGC_N] = {                /* los motores nuevos (fg_cand), por su FGC_* */
    [FGC_IMPACTO] = PRC_(PR_IMPACTO), [FGC_CAJA909] = PRC_(PR_CAJA909), [FGC_PARCHE] = PRC_(PR_PARCHE), [FGC_PALMAS] = PRC_(PR_PALMAS),
    [FGC_METALICO] = PRC_(PR_METALICO), [FGC_CUATRO] = PRC_(PR_CUATRO), [FGC_PLIEGUE] = PRC_(PR_PLIEGUE), [FGC_TABLA] = PRC_(PR_TABLA),
    [FGC_OXIDO] = PRC_(PR_OXIDO), [FGC_ENJAMBRE] = PRC_(PR_ENJAMBRE), [FGC_FASE] = PRC_(PR_FASE), [FGC_ORGANO] = PRC_(PR_ORGANO)};
/* el banco de sonidos del usuario: los mismos en todos los proyectos (en el FM-1 va a .bss, fuera del pool) */
static fbx_upre_t UB[FBX_UBANK];
static uint8_t UBN, ub_dirty;
#define UB_VER 3u                                        /* 3 (0.9): los sonidos de MUESTRA pasan a SAMPLE */
static int remap_upre_v4(fbx_upre_t *u);

static const char *const MIXL[4] = {"VOLUMEN", "PANEO", "DELAY", "REVERB"};
static const char *const FXL[8] = {"DELAY TIEMPO", "DELAY REPITE", "TONO DELAY", "REVERB TAMAÑO", "TONO REVERB", "FILTRO", "SATURACIÓN", "COMPRESIÓN"};
static const uint8_t FXDEF[8] = {4, 50, 70, 70, 60, 64, 0, 30};
static const uint8_t FXPAGE[2][4] = {{0, 1, 3, 5}, {2, 4, 6, 7}};
static const char *const CONDS[12] = {"SIEMPRE", "1:2", "2:2", "1:3", "2:3", "3:3", "1:4", "2:4", "3:4", "4:4", "FILL", "SIN FILL"};
static const char *const SPEEDS[3] = {"½", "1", "2"};
static const char *const SHAPES[5] = {"SENO", "TRIÁNGULO", "SIERRA", "CUADRADA", "AZAR"};
static const char *const SCALEN[8] = {"CROMÁTICA", "MENOR", "MAYOR", "DÓRICA", "FRIGIA", "PENTA MENOR", "PENTA MAYOR", "ÁRABE"};
static const uint8_t SCALE_N[8] = {12, 7, 7, 7, 7, 5, 5, 7};
static const uint8_t SCALE_I[8][12] = {{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, {0, 2, 3, 5, 7, 8, 10}, {0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 9, 10},
                                       {0, 1, 3, 5, 7, 8, 10}, {0, 3, 5, 7, 10}, {0, 2, 4, 7, 9}, {0, 1, 4, 5, 7, 8, 11}};
/* FX de performance, una por blanca: nombre, bits de la mezcla, bits del secuenciador */
static const struct { const char *name; uint16_t mix; uint8_t seq; } PERF[16] = {
    {"REPITE 1/4", 0, FG_SEQ_REP4}, {"REPITE 1/8", 0, FG_SEQ_REP8}, {"STUTTER 16", FGP_STUT16, 0}, {"STUTTER 32", FGP_STUT32, 0},
    {"REVERSA", FGP_REV, 0}, {"MEDIO TIEMPO", FGP_HALF, 0}, {"FRENO", FGP_BRAKE, 0}, {"GATE", FGP_GATE, 0},
    {"SOLO GRAVES", FGP_LP, 0}, {"SOLO AGUDOS", FGP_HP, 0}, {"BITS", FGP_BITS, 0}, {"ECO", FGP_THROW, 0},
    {"CONGELA", FGP_FREEZE, 0}, {"SOLO BATERÍA", 0, FG_SEQ_SOLOPERC}, {"SIN BOMBO", 0, FG_SEQ_NOKICK}, {"FILL", 0, 0}};   /* (FILL: FBX_PERF_FILL) */
static const char *const NOTES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const FMR[9] = {"×.5", "×1", "×1.41", "×2", "×2.76", "×3", "×3.5", "×5.19", "×7.13"};
static const char *const SHF[4] = {"PLUCK", "BAJO", "LEAD", "PAD"};

/* teclas: F3..G5, el patrón blanca/negra desde F */
static const int8_t KEYW[FBX_KEYS] = {0, -1, 1, -1, 2, -1, 3, 4, -1, 5, -1, 6, 7, -1, 8, -1, 9, -1, 10, 11, -1, 12, -1, 13, 14, -1, 15};
static const int8_t KEYB[FBX_KEYS] = {-1, 0, -1, 1, -1, 2, -1, -1, 3, -1, 4, -1, -1, 5, -1, 6, -1, 7, -1, -1, 8, -1, 9, -1, -1, 10, -1};

/* ------------------------------------------------------------ utilidades --- */

static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
static void scpy(char *d, const char *s, unsigned cap) { unsigned i = 0; while (s && s[i] && i + 1 < cap) { d[i] = s[i]; i++; } d[i] = 0; }
static void scat(char *d, const char *s, unsigned cap) { unsigned n = 0; while (d[n]) n++; scpy(d + n, s, cap > n ? cap - n : 0); }
static void sint(char *d, int v, unsigned cap)
{
    char t[12]; int n = 0; unsigned u = v < 0 ? (unsigned)-v : (unsigned)v;
    do t[n++] = (char)('0' + u % 10u); while ((u /= 10u) && n < 11);
    unsigned k = 0;
    if (v < 0 && k + 1 < cap) d[k++] = '-';
    while (n && k + 1 < cap) d[k++] = t[--n];
    d[k] = 0;
}
static void cati(char *d, int v, unsigned cap) { char t[12]; sint(t, v, sizeof t); scat(d, t, cap); }
static void catsi(char *d, int v, unsigned cap) { if (v > 0) scat(d, "+", cap); cati(d, v, cap); }   /* con signo */
/* un texto que la pantalla no traduce (nombres de sonidos y de samples): uno a la vez */
static const char *raw(const char *s) { static char o[24]; o[0] = 1; scpy(o + 1, s, sizeof o - 1u); return o; }
static uint8_t dev_dirty;                                 /* el idioma cambió: se escribe parado (dev_flush) */
static uint8_t tip_due;                                   /* el aviso de los gestos (una vez, después del arranque) */
static int is_synth(unsigned t) { return t >= 4; }
static fg_track_t *TRK(fg_box_t *b) { return &b->Q.pat[b->s.cur].tr[b->sel]; }
static uint8_t *P(fg_box_t *b, unsigned t) { return b->s.p[t][b->s.model[t]]; }
static int held(const fg_box_t *b, unsigned id) { return (b->down >> id) & 1u; }
static int held_b(const fg_box_t *b, unsigned i) { return (b->bdown >> i) & 1u; }
static const char *MN(const fg_box_t *b, unsigned t) { return fbx_model_name(t, b->s.model[t]); }
static int is_samp(const fg_box_t *b, unsigned t) { return b->s.model[t] == (is_synth(t) ? FGY_SAMPLE : DSAMPLE); }
static const char *PL(const fg_box_t *b, unsigned t, unsigned i)
{
    if (i >= 7) return "AZAR";
    unsigned m = b->s.model[t], c = CAND[t][m % FBX_NM];
    if (c == CN_PLACA) return PLAB_D[2][1][i];
    if (c != CN_OLD) return FGC_LAB[c][i];
    return is_synth(t) ? PLAB_Y[m % FGY_MODELS][i] : PLAB_D[t][m % 3u][i];
}
static void note_name(char *d, int midi, unsigned cap) { scpy(d, NOTES[midi % 12], cap); cati(d, midi / 12 - 1, cap); }
static int midi_of(int v) { return 24 + v * 61 / 128; }
static int semi_of(int v) { return v * 61 / 128; }

/* ------------------------------------------------------ cola de mensajes --- */

enum { M_PARAM = 1, M_MODEL, M_MIX, M_FX, M_PERF, M_PLAY, M_BPM, M_SWING, M_MUTE, M_FILL, M_QUEUE, M_CHAIN, M_AZAR,
       M_LFO, M_TRANSP, M_MUTEQ, M_TRIG, M_CHAINSET, M_MIDI, M_NOTEOFF, M_SCL2, M_LFO2, M_ARPCFG, M_ARPKEY, M_PERFK, M_SAMPOFF, M_ARPCFG2 };
static void post(fg_box_t *b, unsigned type, unsigned t, unsigned a, unsigned bb, int32_t v)
{
    uint16_t w = b->mq_w, n = (uint16_t)((w + 1u) % (sizeof b->mq / sizeof b->mq[0]));
    if (n == b->mq_r) return;                            /* llena: se pierde (no debería: el audio la vacía cada bloque) */
    fbx_msg_t *m = &b->mq[w];
    m->type = (uint8_t)type; m->t = (uint8_t)t; m->a = (uint8_t)a; m->b = (uint8_t)bb; m->v = v;
    __asm__ volatile("" ::: "memory");
    b->mq_w = n;
}

static void arp_key(fg_box_t *b, unsigned s, unsigned key, unsigned lk, int on);
typedef struct { uint8_t v, c, p, r; int8_t u; uint8_t lk[12], au[8]; } fg_step_v2_t;   /* el paso de v1 y v2 */
static void au_set(fg_step_t *st, unsigned i, unsigned v)
{
    if (st->au[0] == i || st->au[0] == FG_NONE) { st->au[0] = (uint8_t)i; st->au[1] = (uint8_t)v; }
    else { st->au[2] = (uint8_t)i; st->au[3] = (uint8_t)v; }
}
static void move_steps(fg_box_t *b, int d);

/* pausar el audio para lo que mueve muchos bytes (copiar un patrón, cargar un proyecto) */
static void pause_audio(fg_box_t *b)
{
    if (!b->ms) return;                                  /* (en la Mac el audio corre en el mismo hilo) */
    b->pause_req = 1;
    uint32_t t0 = b->ms();
    while (!b->pause_ack && b->ms() - t0 < 20u) { }
}
static void resume_audio(fg_box_t *b) { b->pause_req = 0; }

/* ------------------------------------------------------------- lado audio --- */

static void eng_param(fg_box_t *b, unsigned t, unsigned m, unsigned i, unsigned v)
{
    unsigned c = CAND[t][m % FBX_NM];
    if (c == CN_PLACA) { fg_metal_param(&b->MT2, 1, i, v); return; }
    if (c != CN_OLD) { fg_cand_param_m(&b->CA[t], c, i, v); return; }
    switch (t) {
    case 0: fg_kick_param(&b->K, m, i, v); break;
    case 1: fg_snare_param(&b->SN, m, i, v); break;
    case 2: fg_metal_param(&b->MT, m, i, v); break;
    case 3: fg_perc_param(&b->PC, m, i, v); break;
    default: fg_synth_param(&b->SY[t - 4], m, i, v);
    }
}
static void eng_model(fg_box_t *b, unsigned t, unsigned m)
{
    unsigned c0 = CAND[t][b->a_model[t] % FBX_NM];
    b->a_model[t] = (uint8_t)m;
    unsigned c = CAND[t][m % FBX_NM];
    if (c0 != CN_OLD && c0 != CN_PLACA && c0 != c) fg_cand_release(&b->CA[t]);   /* el motor nuevo que sonaba suelta su nota: ya no le llega el fin */
    if (c == CN_PLACA) { fg_metal_model(&b->MT2, 1); return; }
    if (c != CN_OLD) { fg_cand_model(&b->CA[t], c, b->Q.pbase[t][m % FBX_NM]); return; }   /* (sus perillas: las que tiene el secuenciador) */
    switch (t) {
    case 0: fg_kick_model(&b->K, m); break;
    case 1: fg_snare_model(&b->SN, m); break;
    case 2: fg_metal_model(&b->MT, m); break;
    case 3: fg_perc_model(&b->PC, m); break;
    default: fg_synth_model(&b->SY[t - 4], m);
    }
}

static void note_release(fg_box_t *b, unsigned t, unsigned key)
{
    if (t < 4) return;
    fg_synth_release(&b->SY[t - 4], key);
    if (CAND[t][b->a_model[t] % FBX_NM] != CN_OLD) fg_cand_release(&b->CA[t]);   /* (los nuevos son de una voz) */
}
static void usr_off(fg_sampv_t *v) { if (v->on && v->s >= fg_usr && v->s < fg_usr + FGS_USR) v->on = 0; }
static void apply_msg(fg_box_t *b, const fbx_msg_t *m)
{
    fg_seq_t *q = &b->Q;
    switch (m->type) {
    case M_PARAM: eng_param(b, m->t, m->a, m->b, (unsigned)m->v); fg_seq_param(q, m->t, m->a, m->b, (unsigned)m->v); break;
    case M_MODEL: eng_model(b, m->t, m->a); fg_seq_model(q, m->t, m->a); break;
    case M_MIX: fg_mix_strip(&b->MX, m->t, m->a, (unsigned)m->v); if (m->a < 4) fg_seq_mix(q, m->t, m->a, (unsigned)m->v); break;
    case M_SCL2: fg_seq_track2(q, m->t, m->a, (unsigned)m->v); break;
    case M_LFO2: { uint8_t l[4] = {(uint8_t)m->v, (uint8_t)(m->v >> 8), (uint8_t)(m->v >> 16), (uint8_t)(m->v >> 24)}; fg_seq_lfo2(q, m->t, l); break; }
    case M_ARPCFG: if (m->t >= 4) { fbx_arp_t *a = &b->ar[m->t - 4]; a->cfg[0] = (uint8_t)m->v; a->cfg[1] = (uint8_t)(m->v >> 8); a->cfg[2] = (uint8_t)(m->v >> 16); a->cfg[3] = (uint8_t)(m->v >> 24); a->on = m->a; if (!a->on) a->held = 0; if (!a->on || (!a->cfg[3] && !a->held)) { a->n = 0; a->pos = 0; } } break;
    case M_ARPKEY: if (m->t >= 4) arp_key(b, m->t - 4, m->a, m->b, m->v != 0); break;
    case M_ARPCFG2: if (m->t >= 4) { fbx_arp_t *a = &b->ar[m->t - 4]; for (unsigned i = 0; i < 4; i++) a->cfg2[i] = (uint8_t)(m->v >> (8 * i)); } break;
    case M_FX: fg_mix_fx(&b->MX, m->a, (unsigned)m->v); break;
    case M_PERF: fg_mix_perf(&b->MX, (uint32_t)m->v & 0xFFFFu); fg_seq_perf(q, (uint32_t)m->v >> 16); b->perf_seq = (uint32_t)m->v >> 16; break;
    case M_PERFK: fg_mix_perfk(&b->MX, m->t, m->a, (unsigned)m->v); break;
    case M_PLAY:
        fg_seq_play(q, m->v != 0);
        if (m->v) { b->clk_start = b->mclk_out; b->clk_acc = 0; } else { b->clk_stop = b->mclk_out; }
        b->a_playing = (uint8_t)(m->v != 0);
        if (!m->v) for (int t = 0; t < 8; t++) b->pos[t] = -1;
        break;
    case M_BPM: fg_seq_tempo(q, (unsigned)m->v); fg_mix_tempo(&b->MX, fg_seq_step_samples(q)); break;
    case M_SWING: fg_seq_swing(q, (unsigned)m->v); break;
    case M_MUTE: fg_seq_mutes(q, m->a, m->b, m->v); break;
    case M_FILL: fg_seq_fill(q, m->v != 0); break;
    case M_QUEUE: q->nchain = 0; fg_seq_queue(q, (unsigned)m->v); break;
    case M_CHAIN: fg_seq_chain(q, b->chain_buf, (unsigned)m->v); break;
    case M_AZAR: q->azar[m->t] = (uint8_t)m->v; break;
    case M_LFO: { uint8_t l[4] = {(uint8_t)m->v, (uint8_t)(m->v >> 8), (uint8_t)(m->v >> 16), (uint8_t)(m->v >> 24)}; fg_seq_lfo(q, m->t, l); break; }
    case M_TRANSP: q->transp = (int8_t)m->v; break;
    case M_MUTEQ: q->muteq = (uint8_t)(m->v != 0); break;
    case M_TRIG: {                                       /* v: tecla | 0x100 si se sostiene hasta M_NOTEOFF */
        uint8_t lk[8]; for (int i = 0; i < 8; i++) lk[i] = FG_NONE; lk[0] = m->b;
        int hold = (m->v & 0x100) && m->t >= 4;
        fg_seq_audition(q, m->t, m->a, lk, hold ? (unsigned)(m->v & 0xFF) : 255u, hold ? (int32_t)FGY_HOLD : 0);
        break; }
    case M_NOTEOFF:
        if (b->n_noff < sizeof b->noff / sizeof b->noff[0]) { b->noff[b->n_noff][0] = m->t; b->noff[b->n_noff][1] = m->a; b->n_noff++; }
        else note_release(b, m->t, m->a);                /* (muchas a la vez: esta se suelta ya, no se pierde) */
        break;
    case M_CHAINSET: {                                   /* la cadena cambia sin volver al principio */
        unsigned n = (unsigned)m->v > FG_SEQ_CHAIN ? FG_SEQ_CHAIN : (unsigned)m->v;
        q->queued = -1;
        if (n == 0) { q->nchain = 0; break; }
        fg_copy(q->chain, b->chain_buf, n);
        if (!q->nchain || m->a) q->chainpos = (uint8_t)(n - 1u);   /* recién prendida: al terminar el patrón, la fila 1 */
        else if (q->chainpos >= n) q->chainpos = (uint8_t)(n - 1u);
        q->nchain = (uint8_t)(n > 1u ? n : 0u);
        if (n == 1u) fg_seq_queue(q, q->chain[0]);   /* una sola fila: ese patrón en loop */
        break; }
    case M_MIDI: b->mclk_out = m->a; b->mnotes_out = m->b; b->ck_in = (uint8_t)(m->v != 0); if (!b->ck_in) b->ck_on = 0; break;
    case M_SAMPOFF:                                       /* la app va a borrar o escribir TUYOS: lo que suene de ahí se calla */
        for (unsigned k = 0; k < 2u; k++) { usr_off(&b->K.sm[k]); usr_off(&b->SN.sm[k]); usr_off(&b->MT.sm[k]); usr_off(&b->PC.sm[k]); }
        for (unsigned s = 0; s < 4u; s++) for (unsigned k = 0; k < FGY_VOICES; k++) if (b->SY[s].v[k].model == FGY_SAMPLE) { usr_off(&b->SY[s].v[k].smp); b->SY[s].v[k].on = b->SY[s].v[k].smp.on; }
        break;
    }
}

static void apply_ev(fg_box_t *b, const fg_seq_ev_t *e)
{
    unsigned t = e->t;
    switch (e->kind) {
    case FG_EV_TRIG: {
        unsigned c = CAND[t][b->a_model[t] % FBX_NM];
        if (c == CN_PLACA) { fg_metal_trig(&b->MT2, e->vel, e->lk, e->mask); break; }
        if (c != CN_OLD) { fg_cand_trig_lk(&b->CA[t], e->vel, t >= 4 ? (uint32_t)e->len : 1u, e->lk, e->mask); break; }
        switch (t) {
        case 0: fg_kick_trig(&b->K, e->vel, e->lk, e->mask); break;
        case 1: fg_snare_trig(&b->SN, e->vel, e->lk, e->mask); break;
        case 2: fg_metal_trig(&b->MT, e->vel, e->lk, e->mask); break;
        case 3: fg_perc_trig(&b->PC, e->vel, e->lk, e->mask); break;
        default: fg_synth_trig(&b->SY[t - 4], e->vel, e->lk, e->mask, (uint32_t)e->len, (e->flags & FG_EVF_MANUAL) ? e->a : 255u);
        }
        break; }
    case FG_EV_PRE: fg_snare_pre(&b->SN, (uint32_t)e->len); break;
    case FG_EV_PARAM: eng_param(b, t, e->a, e->b, e->v); break;
    case FG_EV_MIX: fg_mix_strip(&b->MX, t, e->b, e->v); break;
    case FG_EV_MUTE:
        for (unsigned k = 0; k < 8; k++) fg_mix_mute(&b->MX, k, (e->a >> k) & 1u, (e->b >> k) & 1u);
        b->a_mute = e->a; b->a_solo = e->b;
        break;
    default: break;
    }
}

enum { G_SYNTH, G_DRUM, G_MIX };
static unsigned group(const fg_seq_ev_t *e)
{
    if (e->kind == FG_EV_MIX || e->kind == FG_EV_MUTE) return G_MIX;
    if (e->kind == FG_EV_TRIG || e->kind == FG_EV_PARAM) return e->t >= 4 ? G_SYNTH : G_DRUM;
    if (e->kind == FG_EV_PRE) return G_DRUM;
    return 3;
}
static void r_drums(fg_box_t *b, unsigned o, unsigned k)
{
    fg_kick_render(&b->K, b->trk[0] + o, k);
    fg_snare_render(&b->SN, b->trk[1] + o, k);
    fg_metal_render(&b->MT, b->trk[2] + o, k);
    fg_perc_render(&b->PC, b->trk[3] + o, k);
    fg_metal_render(&b->MT2, b->trk[3] + o, k);
    for (unsigned t = 0; t < 4; t++) fg_cand_render(&b->CA[t], b->trk[t] + o, k);   /* (callados si no suenan) */
}
static void r_synths(fg_box_t *b, unsigned o, unsigned k)
{
    for (unsigned s = 0; s < 4; s++) { fg_synth_render(&b->SY[s], b->trk[4 + s] + o, k); fg_cand_render(&b->CA[4 + s], b->trk[4 + s] + o, k); }
}
static void r_mix(fg_box_t *b, unsigned o, unsigned k)
{
    int32_t *in[FG_TRACKS];
    for (unsigned t = 0; t < FG_TRACKS; t++) in[t] = b->trk[t] + o;
    fg_mix_render(&b->MX, in, b->outl + o, b->outr + o, k);
    fg_mix_tape(&b->MX, b->outl + o, b->outr + o, k);
}
static void kit_engines(fg_box_t *b, unsigned g, unsigned p);
static void run_group(fg_box_t *b, unsigned g, unsigned n, void (*render)(fg_box_t *, unsigned, unsigned))
{
    unsigned o = 0;
    for (int k = 0; k < b->nev; k++) {
        int kit = b->ev[k].kind == FG_EV_KIT;                /* (el sonido de un patrón: cada grupo pone lo suyo) */
        if (!kit && group(&b->ev[k]) != g) continue;
        unsigned at = b->ev[k].at > n ? n : b->ev[k].at;
        if (at > o) { render(b, o, at - o); o = at; }
        if (kit) kit_engines(b, g, b->ev[k].a); else apply_ev(b, &b->ev[k]);
    }
    if (n > o) render(b, o, n - o);
}
static fg_box_t *job_box;                                /* (el trabajo del otro núcleo solo recibe un entero) */
static void synth_job(uint32_t n)
{
    fg_box_t *b = job_box;
    uint32_t t0 = fg_now();
    for (unsigned t = 4; t < 8; t++) fg_zero(b->trk[t], n * sizeof(int32_t));
    run_group(b, G_SYNTH, n, r_synths);
    b->t_core1 = fg_now() - t0;
}

/* ---- arpegiador (audio): las teclas que se sostienen, en orden de altura o como se tocaron, por octavas ---- */
static void arp_key(fg_box_t *b, unsigned s, unsigned key, unsigned lk, int on)
{
    fbx_arp_t *a = &b->ar[s];
    unsigned i;
    if (on) {
        if (!a->held && a->cfg[3]) a->n = 0;             /* SOSTENER: un acorde nuevo reemplaza al que quedó */
        a->held++;
        for (i = 0; i < a->n && a->keys[i] != key; i++) { }
        if (i == a->n && a->n < 16) { a->keys[a->n] = (uint8_t)key; a->lks[a->n] = (uint8_t)lk; a->n++; }
    } else {
        if (a->held) a->held--;
        if (a->cfg[3]) return;
        for (i = 0; i < a->n && a->keys[i] != key; i++) { }
        if (i < a->n) { for (; i + 1 < a->n; i++) { a->keys[i] = a->keys[i + 1]; a->lks[i] = a->lks[i + 1]; } a->n--; }
    }
    if (!a->n) { a->pos = 0; a->rep = 0; }
}
static unsigned arp_next(fg_box_t *b, fbx_arp_t *a)
{
    uint8_t v[16];
    unsigned n = a->n, oct = a->cfg[2] + 1u, total = n * oct, i, k;
    fg_copy(v, a->lks, n);
    if (a->cfg[0] != 4)                                   /* por altura (menos COMO TOCAS) */
        for (i = 1; i < n; i++) { uint8_t x = v[i]; for (k = i; k > 0 && v[k - 1] > x; k--) v[k] = v[k - 1]; v[k] = x; }
    switch (a->cfg[0]) {
    case 1: i = total - 1u - a->pos % total; break;
    case 2: { unsigned L = total > 1u ? 2u * total - 2u : 1u, p = a->pos % L; i = p < total ? p : L - p; break; }
    case 3: b->rng = b->rng * 1664525u + 1013904223u; i = (b->rng >> 8) % total; break;
    default: i = a->pos % total;
    }
    a->pos++;
    int x = v[i % n] + 12 * (int)(i / n);
    return (unsigned)(x > 127 ? 127 : x);
}
/* REC tocando: la nota del arpegio queda en el paso de la pista donde cae (x: tick de 1/32 del reloj del
 * secuenciador). El último paso decidido empezó en tick+1 − (patTick−1) mod ticks-por-paso; de ahí se cuenta.
 * Una nota por paso: la primera; las de 1/32 que caen a la mitad no caben. */
static const uint8_t SPD_T[3] = {4, 2, 1};
static void arp_rec(fg_box_t *b, unsigned t, fbx_arp_t *a, int32_t x, unsigned note)
{
    fg_seq_t *q = &b->Q;
    fg_track_t *tr = &q->pat[q->cur].tr[t];
    int32_t m = SPD_T[tr->spd < 3 ? tr->spd : 1], len = tr->len ? tr->len : 1;
    if (q->pos[t] < 0 || !q->patTick) return;
    int32_t s0 = (int32_t)q->tick + 1 - (int32_t)((q->patTick - 1u) % (uint32_t)m), d = x - s0;
    int32_t at = s0 + (d >= 0 ? d / m : -((-d + m - 1) / m)) * m;   /* el tick donde empieza su paso */
    if (at + 1 == a->rx) return;
    a->rx = at + 1;
    fg_step_t *st = &tr->st[((q->pos[t] + (at - s0) / m) % len + len) % len];
    if (!st->v) st->v = 1;
    st->lk[0] = (uint8_t)note;
    b->arec = 1;
}
/* largo de cada nota del arpegio en ticks del secuenciador (1/32) en Q8: 1/32 1/16 1/8 1/4 1/16T 1/8T */
static const uint16_t ARP_P[6] = {256, 512, 1024, 2048, 341, 683};
static void run_arp(fg_box_t *b, unsigned n)
{
    fg_seq_t *q = &b->Q;
    uint32_t dt = (q->dt_q[0] + q->dt_q[1]) / 2u;
    if (!dt) return;
    int32_t p0 = b->apos, p1;
    if (q->playing) {                                     /* tocando: amarrado a los ticks del secuenciador */
        p1 = (int32_t)(q->tick * 256u) - (int32_t)(q->tickS - (q->clock + n)) * 256 / (int32_t)dt;   /* (32 bits: la distancia es de pocos ms) */
        if (!b->aplay || p1 - p0 > (int32_t)(4u * 256u) || p1 < p0) p0 = p1 - (int32_t)(n * 256u / dt);
    } else p1 = p0 + (int32_t)(n * 256u / dt);
    b->aplay = q->playing; b->apos = p1;
    if (p1 <= p0) return;
    for (unsigned s = 0; s < 4; s++) {
        fbx_arp_t *a = &b->ar[s];
        if (!a->on || !a->n) continue;
        int32_t P = ARP_P[a->cfg[1] < 6 ? a->cfg[1] : 1];
        uint32_t pct = a->cfg2[0] == 64u ? 100u : 12u + a->cfg2[0] * 176u / 127u;   /* LARGO: 64 = como siempre */
        for (int32_t k = p0 / P + 1; k * P <= p1; k++) {
            uint32_t off = (uint32_t)((k * P - p0) * (int32_t)n / (p1 - p0));
            uint8_t lk[8];
            for (int i = 0; i < 8; i++) lk[i] = FG_NONE;
            if (!a->rep) { a->last = (uint8_t)arp_next(b, a); a->rep = (uint8_t)(a->cfg2[1] + 1u); }   /* REPETIR: cada nota n veces */
            a->rep--;
            lk[0] = a->last;
            unsigned acc = a->cfg2[3] && a->cnt % (a->cfg2[3] + 1u) == 0;   /* ACENTO: la primera de cada 2, 3 o 4 */
            a->cnt++;
            if (a->cfg2[2] < 100u) { b->rng = b->rng * 1664525u + 1013904223u; if ((b->rng >> 8) % 100u >= a->cfg2[2]) continue; }   /* PROBABILIDAD */
            if (b->rec && q->playing) arp_rec(b, 4 + s, a, (k * P + 128) >> 8, lk[0]);
            fg_seq_note_at(q, 4 + s, acc ? 127u : a->cfg2[3] ? 90u : 100u, lk, (int32_t)((uint32_t)P * dt * 6u / 2560u * pct / 100u), q->clock + off);
        }
    }
}

/* notas MIDI de salida: canal = pista, la nota del golpe (percusión: 36 38 42 39), se sueltan solas */
static const uint8_t DRUM_NOTE[4] = {36, 38, 42, 39};
static void mo_push(fg_box_t *b, uint32_t pkt)
{
    uint16_t w = b->mo_w, n = (uint16_t)((w + 1u) % (sizeof b->mo / sizeof b->mo[0]));
    if (n == b->mo_r) return;
    b->mo[w] = pkt;
    __asm__ volatile("" ::: "memory");
    b->mo_w = n;
}
static void note_off(fg_box_t *b, unsigned t)
{
    if (!b->off_note[t]) return;
    mo_push(b, 0x08u | (0x80u | t) << 8 | (uint32_t)b->off_note[t] << 16);
    b->off_note[t] = 0;
}
static void note_out(fg_box_t *b, const fg_seq_ev_t *e)
{
    unsigned t = e->t, note;
    uint8_t p[8];
    if (t < 4) note = DRUM_NOTE[t];
    else { fg_seq_params(&b->Q, t, e->mask, e->lk, p); note = (unsigned)(24 + p[0] * 61 / 128); }
    note_off(b, t);
    mo_push(b, 0x09u | (0x90u | t) << 8 | note << 16 | (uint32_t)(e->vel ? e->vel : 1u) << 24);
    b->off_note[t] = (uint8_t)note;
    b->off_left[t] = t < 4 ? 4410 : (e->len > 64 ? e->len : 64);
}
int fg_box_midi_out(fg_box_t *b, uint32_t *pkt)
{
    if (b->mo_r == b->mo_w) return 0;
    *pkt = b->mo[b->mo_r];
    b->mo_r = (uint16_t)((b->mo_r + 1u) % (sizeof b->mo / sizeof b->mo[0]));
    return 1;
}

/* reloj MIDI de entrada, en el audio con el tiempo de llegada de cada pulso. El tempo es el promedio de los
 * intervalos; la fase se compara en cada corchea (12 pulsos: ahí el swing no mueve el tick) contra el tick que el
 * secuenciador tiene para ese momento, y se corrige un cuarto del desfase (o todo, si pasa de 10 ms) moviendo el
 * siguiente tick. Lo ya agendado (2 ticks adelante) no se mueve: la corrección es de pocas muestras */
void fg_box_clock(fg_box_t *b, uint8_t c, uint32_t age)
{
    fg_seq_t *q = &b->Q;
    fbx_msg_t m;
    if (!b->ck_in) return;
    int32_t te = (int32_t)(q->clock - age);
    if (c == 0xFA || c == 0xFB) {                        /* arranca con el primer pulso: ese es el tick 0 */
        b->ck_on = 1; b->ck_n = 0;
        if (q->playing) { m.type = M_PLAY; m.v = 0; apply_msg(b, &m); }
        return;
    }
    if (c == 0xFC) {
        b->ck_on = 0;
        if (q->playing) { m.type = M_PLAY; m.v = 0; apply_msg(b, &m); b->a_ext_play = 2; }
        return;
    }
    if (c != 0xF8) return;
    if (b->ck_have) {
        int32_t d = te - b->ck_last;
        if (d > 80 && d < 4000) {                        /* (330 .. 27 BPM) */
            b->ck_avg = b->ck_avg ? b->ck_avg + ((int32_t)((uint32_t)d * 256u - b->ck_avg) >> 4) : (uint32_t)d * 256u;
            if (++b->ck_cnt >= 24u) {
                uint32_t bq = (uint32_t)(((uint64_t)q->sr * 163840u + b->ck_avg / 2u) / b->ck_avg), bpm = (bq + 128u) >> 8;   /* BPM en Q8 */
                int32_t dq = (int32_t)bq - (int32_t)q->bpm * 256;
                if (bpm >= 40u && bpm <= 250u && (dq > 154 || dq < -154)) {   /* (0.6 BPM: un 137.5 no brinca entre 137 y 138) */
                    fg_seq_tempo(q, bpm); fg_mix_tempo(&b->MX, fg_seq_step_samples(q));
                }
                b->a_bpm = q->bpm;
                b->ck_cnt = 24;
            }
        } else b->ck_cnt = 0;
    }
    b->ck_last = te; b->ck_have = 1;
    if (!b->ck_on) return;
    uint32_t n = b->ck_n++;
    if (n == 0 && !q->playing) { m.type = M_PLAY; m.v = 1; apply_msg(b, &m); b->a_ext_play = 1; return; }
    if (!q->playing || n % 12u) return;
    uint32_t k = n / 3u, base = q->tick & ~3u;           /* el tick de este pulso; el último múltiplo de 4 */
    int32_t tb = (int32_t)q->tickS;
    for (uint32_t j = q->tick; j > base; j--) tb -= (int32_t)q->dt_q[((j - 1u) >> 1) & 1u];
    int32_t ti = tb + ((int32_t)k - (int32_t)base) / 4 * (int32_t)(2u * (q->dt_q[0] + q->dt_q[1]));
    int32_t e = ti - te, lim = (int32_t)q->sr / 100;
    if (e > 2 * (int32_t)(q->dt_q[0] + q->dt_q[1]) || -e > 2 * (int32_t)(q->dt_q[0] + q->dt_q[1])) return;   /* más de una corchea: no es este */
    int32_t corr = e > lim || -e > lim ? e : e / 4;
    if (corr != e / 4) b->ck_snap++;
    q->tickS -= (uint32_t)corr;
    b->ck_err = e; b->ck_fix++;
}

/* lo que la interfaz ve de cada golpe: para los visuales */
static void push_hit(fg_box_t *b, const fg_seq_ev_t *e)
{
    uint16_t w = b->hq_w, n = (uint16_t)((w + 1u) % (sizeof b->hq / sizeof b->hq[0]));
    if (n == b->hq_r) return;
    fbx_hit_t *h = &b->hq[w];
    h->t = e->t; h->m = b->Q.model[e->t]; h->vel = e->vel;
    fg_seq_params(&b->Q, e->t, e->mask, e->lk, h->p);
    __asm__ volatile("" ::: "memory");
    b->hq_w = n;
}

void fg_box_audio(fg_box_t *b, int32_t *out, unsigned n)
{
    if (n > FG_BLOCK) n = FG_BLOCK;
    if (b->pause_req) {
        b->pause_ack = 1;
        for (unsigned i = 0; i < 2u * n; i++) out[i] = 0;
        return;
    }
    b->pause_ack = 0;
    uint32_t start = fg_now();
    while (b->mq_r != b->mq_w) {
        apply_msg(b, &b->mq[b->mq_r]);
        b->mq_r = (uint16_t)((b->mq_r + 1u) % (sizeof b->mq / sizeof b->mq[0]));
    }
    run_arp(b, n);
    {                                                    /* el eco de DUB, el LAVADO de TEXTURA y el tempo de los sintes */
        int owner = -1;
        for (unsigned s = 0; s < 4; s++) {
            fg_synth_t *y = &b->SY[s];
            if (owner < 0 && y->model == FGY_DUB) owner = (int)s;
            y->eco = (int)s == owner ? &b->eco : 0;
            y->step = fg_seq_step_samples(&b->Q);
            fg_mix_xrev(&b->MX, 4 + s, y->xrev);
        }
    }
    b->nev = fg_seq_process(&b->Q, n, b->ev, (int)(sizeof b->ev / sizeof b->ev[0]));
    for (int k = 0; k < b->nev; k++) {
        const fg_seq_ev_t *e = &b->ev[k];
        if (e->kind == FG_EV_STEP) b->pos[e->t] = e->s;
        else if (e->kind == FG_EV_PAT) { b->a_cur = e->a; b->a_queued = e->b; b->a_chainpos = e->v; }
        else if (e->kind == FG_EV_TRIG) {
            if (e->flags & (FG_EVF_FIRST | FG_EVF_MANUAL)) push_hit(b, e);
            if (b->mnotes_out) note_out(b, e);
        }
    }
    for (unsigned t = 0; t < 8; t++)                     /* las notas que ya duraron lo suyo */
        if (b->off_note[t] && (b->off_left[t] -= (int32_t)n) <= 0) note_off(b, t);
    job_box = b;
    int on1 = fg_core1_run(synth_job, n);
    for (unsigned t = 0; t < 4; t++) fg_zero(b->trk[t], n * sizeof(int32_t));
    for (unsigned i = 0; i < n; i++) { b->outl[i] = 0; b->outr[i] = 0; }
    run_group(b, G_DRUM, n, r_drums);
    uint32_t tw = fg_now();
    if (on1) { if (fg_core1_wait() < 0) synth_job(n); }
    else synth_job(n);
    b->t_wait = on1 ? fg_now() - tw : 0;
    run_group(b, G_MIX, n, r_mix);
    fg_mix_limit(&b->MX, b->outl, b->outr, n);           /* (después de la cinta: también la limita) */
    for (unsigned i = 0; i < n; i++) { out[2 * i] = fg_clamp16(b->outl[i]); out[2 * i + 1] = fg_clamp16(b->outr[i]); }
    for (unsigned k = 0; k < b->n_noff; k++) note_release(b, b->noff[k][0], b->noff[k][1]);
    b->n_noff = 0;
    if ((++b->blocks & 3u) == 0) for (int t = 0; t < 8; t++) b->level[t] = b->MX.st[t].peak;
    /* reloj MIDI: 24 pulsos por negra, parejos desde el arranque (el swing no se manda) */
    if (b->a_playing && b->mclk_out) {
        uint32_t per = ((b->Q.sr * 5u) << 7) / b->Q.bpm;     /* muestras por pulso (sr·60/24/bpm), Q8 */
        b->clk_acc += n << 8;
        while (b->clk_acc >= per) { b->clk_acc -= per; b->clk_pulses++; }
    }
    uint32_t tot = fg_now() - start;
    b->t_total = tot; b->t_core0 = tot - b->t_wait;
    if (tot > b->t_max) b->t_max = tot;
    if (b->t_core0 > b->t_core0_max) b->t_core0_max = b->t_core0;
    if (b->t_core1 > b->t_core1_max) b->t_core1_max = b->t_core1;
    b->t_avg += (int32_t)(tot - b->t_avg) >> 6;              /* promedio de ~64 bloques */
    if (b->blk_ticks) {                                      /* polifonía: el núcleo de los sintes manda cuántas voces caben */
        uint32_t c1 = tot * 100u / b->blk_ticks;              /* el bloque entero: los sintes, la percusión y la mezcla que los espera */
        if (!b->maxv) b->maxv = FGY_VOICES;
        if (c1 > 78u && b->maxv > 1u && b->blocks - b->v_blk > 4u) { b->maxv--; b->v_blk = b->blocks; }        /* ~12 ms */
        else if (c1 < 52u && b->maxv < FGY_VOICES && b->blocks - b->v_blk > 344u) { b->maxv++; b->v_blk = b->blocks; }   /* ~1 s */
        for (unsigned s = 0; s < 4; s++) { b->SY[s].maxv = b->maxv; fg_synth_limit(&b->SY[s], b->maxv); }
    }
    b->t_n++;
}

/* ------------------------------------------------------------ interfaz --- */

/* cuánto dura cada aviso (GLO pág. 3, AVISOS): 0 el de perilla, 1 los nombres de la página, 2 el de pista.
 * CORTOS como hasta la 0.10 beta, LARGOS (el de fábrica) y FIJOS: se quedan hasta que tocas otra cosa */
/* la batería (b->batt: la lectura del ADC que da la plataforma). Felucca dibuja 1 raya desde 531, 2 desde 561 y
 * 3 desde 591; los FM-1 se apagaron con 524–529. Debajo de 500 no puede estar corriendo con batería: es el USB
 * sin batería (o no se sabe), y no se avisa nada */
#define BATT_LOW 545
#define BATT_EMPTY 531
static int batt_level(const fg_box_t *b)                 /* 0 bien, 1 baja, 2 vacía (5 s seguidos debajo) */
{
    if (!b->batt_low_ms || b->now - b->batt_low_ms < 5000u) return 0;
    return b->batt < BATT_EMPTY ? 2 : 1;
}
static int batt_empty(const fg_box_t *b) { return batt_level(b) == 2; }   /* (el autoguardado no escribe: un corte a la mitad lo borraría) */
#define FBX_FIJO 0x40000000u
static uint32_t ov_end(const fg_box_t *b, unsigned kind)
{
    static const uint16_t D[2][3] = {{1300, 1300, 1100}, {2200, 2600, 1800}};
    return b->now + (b->avisos >= 2u ? FBX_FIJO : D[b->avisos ? 1 : 0][kind]);
}
static void show_ov(fg_box_t *b, const char *label, const char *value, int bar)
{
    scpy(b->ov.label, label, sizeof b->ov.label); scpy(b->ov.value, value, sizeof b->ov.value);
    b->ov.bar = (int16_t)bar; b->ov.until = ov_end(b, 0);
    b->names_until = 0; b->big_until = 0;
}
static void show_big(fg_box_t *b) { b->big_until = ov_end(b, 2); b->ov.until = 0; b->names_until = 0; }
static void kit_take(const fbx_song_t *s, fbx_kit_t *k);
static void mark(fg_box_t *b)
{
    b->dirty = 1; b->dirty_ms = b->now; b->u_dirty = 1; b->pdirty = 1;
    kit_take(&b->s, &b->kit[b->s.cur]); b->kit_own |= (uint16_t)(1u << b->s.cur);   /* (lo que se edita es del patrón que se ve) */
}

static int fill_on(const fg_box_t *b) { return (b->perf >> FBX_PERF_FILL) & 1u; }
static void send_perf(fg_box_t *b)
{
    uint32_t mix = 0, seq = 0;
    for (int i = 0; i < 16; i++) if ((b->perf >> i) & 1u) { mix |= PERF[i].mix; seq |= PERF[i].seq; }
    post(b, M_PERF, 0, 0, 0, (int32_t)(mix | seq << 16));
    post(b, M_FILL, 0, 0, 0, fill_on(b));
}
static void send_lfo(fg_box_t *b, unsigned t)
{
    const uint8_t *l = b->s.lfo[t];
    post(b, M_LFO, t, 0, 0, (int32_t)(l[0] | l[1] << 8 | l[2] << 16 | (uint32_t)l[3] << 24));
}
static void send_lfo2(fg_box_t *b, unsigned t)
{
    const uint8_t *l = b->s.lfo2[t];
    post(b, M_LFO2, t, 0, 0, (int32_t)(l[0] | l[1] << 8 | l[2] << 16 | (uint32_t)l[3] << 24));
}
static void send_arp(fg_box_t *b, unsigned t)
{
    const uint8_t *a = b->s.arp[t];
    if (t < 4) return;
    post(b, M_ARPCFG, t, (b->s.arp_on >> t) & 1u, 0, (int32_t)(a[0] | a[1] << 8 | a[2] << 16 | (uint32_t)a[3] << 24));
    a = b->s.arp2[t];
    post(b, M_ARPCFG2, t, 0, 0, (int32_t)(a[0] | a[1] << 8 | a[2] << 16 | (uint32_t)a[3] << 24));
}
static void send_param(fg_box_t *b, unsigned t, unsigned m, unsigned i) { post(b, M_PARAM, t, m, i, b->s.p[t][m][i]); }
static void send_mutes(fg_box_t *b, int now) { post(b, M_MUTE, 0, b->has_pend ? b->pend : b->mute, b->solo, now); }
static void send_midi_cfg(fg_box_t *b) { post(b, M_MIDI, 0, b->s.reloj >> 1 & 1u, (b->s.mnotes & 2u) != 0, b->s.reloj & 1u); }
/* CADENA: las filas llenas de arriba a abajo (una vacía se salta), cada una sus veces; se despliega para el
 * secuenciador */
static unsigned chain_rows(const fg_box_t *b) { unsigned n = 0; for (unsigned r = 0; r < 16; r++) n += b->s.crow[r] < FBX_NP; return n; }
static unsigned chain_expand(fg_box_t *b)
{
    unsigned n = 0;
    if (b->s.chain_on)
        for (unsigned r = 0; r < 16; r++)
            if (b->s.crow[r] < FBX_NP)
                for (unsigned k = 0; k < (b->s.crep[r] ? b->s.crep[r] : 1u) && n < FG_SEQ_CHAIN; k++) b->chain_buf[n++] = b->s.crow[r];
    return n;
}
static void kit_inherit(fg_box_t *b, unsigned p);
static void send_chain(fg_box_t *b, int restart)
{
    unsigned n = chain_expand(b);
    for (unsigned r = 0; r < 16; r++) kit_inherit(b, b->s.crow[r]);
    post(b, M_CHAINSET, 0, restart ? 1u : 0u, 0, (int32_t)n);
}
/* la fila que suena ahora (de la posición desplegada del secuenciador) */
int fg_box_chain_row(const fg_box_t *b)
{
    if (!b->s.chain_on || !b->playing) return -1;
    unsigned k = b->chainpos;
    for (unsigned r = 0; r < 16; r++) {
        if (b->s.crow[r] >= FBX_NP) continue;
        unsigned c = b->s.crep[r] ? b->s.crep[r] : 1u;
        if (k < c) return (int)r;
        k -= c;
    }
    return -1;
}
static void audition(fg_box_t *b, int lock0)
{
    if (!b->playing) post(b, M_TRIG, b->sel, 110, lock0 < 0 ? FG_NONE : (unsigned)lock0, 0);
}
/* todo el estado del proyecto otra vez al audio (al cargar): con el audio en pausa, directo */
static void push_all(fg_box_t *b)
{
    fbx_msg_t m;
    for (unsigned t = 0; t < 8; t++) {
        for (unsigned md = 0; md < NSTORE[t]; md++)
            for (unsigned i = 0; i < 8; i++) { m.type = M_PARAM; m.t = (uint8_t)t; m.a = (uint8_t)md; m.b = (uint8_t)i; m.v = b->s.p[t][md][i]; apply_msg(b, &m); }
        m.type = M_MODEL; m.t = (uint8_t)t; m.a = b->s.model[t]; apply_msg(b, &m);
        for (unsigned i = 0; i < 4; i++) { m.type = M_MIX; m.t = (uint8_t)t; m.a = (uint8_t)i; m.v = b->s.mix[t][i]; apply_msg(b, &m); }
        b->Q.azar[t] = b->s.azar[t];
        fg_seq_lfo(&b->Q, t, b->s.lfo[t]);
        fg_seq_lfo2(&b->Q, t, b->s.lfo2[t]);
        for (unsigned i = 0; i < 4; i++) fg_mix_strip(&b->MX, t, 4 + i, b->s.mix2[t][i]);
        for (unsigned i = 1; i < 4; i++) fg_seq_track2(&b->Q, t, i, b->s.scl2[t][i]);
        if (t >= 4) { fbx_arp_t *a = &b->ar[t - 4]; fg_copy(a->cfg, b->s.arp[t], 4); fg_copy(a->cfg2, b->s.arp2[t], 4); a->on = (b->s.arp_on >> t) & 1u; a->n = 0; a->rep = 0; }
    }
    for (unsigned i = 0; i < 8; i++) fg_mix_fx(&b->MX, i, b->s.fx[i]);
    fg_seq_tempo(&b->Q, b->s.bpm); fg_mix_tempo(&b->MX, fg_seq_step_samples(&b->Q));
    fg_seq_swing(&b->Q, b->s.swing);
    b->Q.transp = b->s.transp; b->Q.muteq = b->s.muteq;
    b->Q.cur = b->s.cur;
    b->mclk_out = b->s.reloj >> 1 & 1u; b->mnotes_out = (b->s.mnotes & 2u) != 0; b->ck_in = b->s.reloj & 1u;
}

/* el patrón por defecto de la caja (seed() de caja/index.html) */
static void seed_pattern(fg_pattern_t *p)
{
    static const uint8_t S[8][16] = {{2,0,0,0,1,0,0,1,0,0,1,0,1,0,0,0}, {0,0,0,0,1,0,0,0,0,0,0,0,1,0,0,0},
                                     {1,0,2,0,1,0,2,0,1,0,2,0,1,0,2,1}, {0,0,1,0,0,0,0,1,0,0,1,0,0,0,0,0},
                                     {2,0,1,1,0,1,2,0,1,0,1,1,0,1,2,0}, {0,0,0,0,0,0,1,0,0,0,0,0,0,0,1,0},
                                     {1,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0}, {1,0,0,1,0,0,1,0,1,0,1,0,0,1,0,0}};
    static const int8_t N4[16] = {9,0,21,9,0,16,9,0,24,0,21,12,0,9,28,0};
    static const uint8_t N7[6][2] = {{0, 0}, {3, 5}, {6, 7}, {8, 3}, {10, 10}, {13, 12}};
    for (unsigned t = 0; t < FG_SEQ_T; t++) {
        fg_seq_clear_track(&p->tr[t]);
        for (unsigned s = 0; s < 16; s++) p->tr[t].st[s].v = S[t][s];
    }
    p->tr[3].st[2].lk[0] = 70; p->tr[3].st[7].lk[0] = 48; p->tr[3].st[10].lk[0] = 86; p->tr[3].st[10].lk[4] = 50;
    for (unsigned s = 0; s < 16; s++) if (S[4][s]) p->tr[4].st[s].lk[0] = (uint8_t)(64 + N4[s] - 9);
    p->tr[5].st[6].lk[0] = 69; p->tr[5].st[14].lk[0] = 72; p->tr[5].st[14].lk[2] = 80;
    p->tr[6].st[0].lk[0] = 66; p->tr[6].st[8].lk[0] = 62;
    for (unsigned k = 0; k < 6; k++) p->tr[7].st[N7[k][0]].lk[0] = (uint8_t)(64 + N7[k][1] - 5);   /* unas notas (antes eran rebanadas) */
    p->tr[1].st[12].lk[11] = 45;
    p->tr[2].st[15].c = 1;
    p->tr[0].st[14].c = FG_COND_FILL;
}

/* INICIAL: los valores de cada motor al encender (los motores se mueven después, así que se copian al iniciar) */
static uint8_t DEF_P[8][FBX_NM8][8];                     /* (los nuevos no: sus de fábrica son FGC_DEF) */
static const uint8_t *defp(unsigned t, unsigned m) { unsigned c = CAND[t][m % FBX_NM]; return c < FGC_N ? FGC_DEF[c] : DEF_P[t][m % FBX_NM8]; }

static uint8_t engine_p(fg_box_t *b, unsigned t, unsigned m, unsigned i)
{
    unsigned c = CAND[t][m % FBX_NM];
    if (c == CN_PLACA) return b->MT2.p[1][i];
    if (c != CN_OLD) return b->CA[t].model == c && b->a_model[t] == m ? b->CA[t].ep[i] : b->Q.pbase[t][m % FBX_NM][i];
    switch (t) {
    case 0: return b->K.p[m][i];
    case 1: return b->SN.p[m][i];
    case 2: return b->MT.p[m][i];
    case 3: return b->PC.p[m][i];
    default: return b->SY[t - 4].p[m][i];
    }
}

/* ---- el sonido de cada patrón (fbx_kit_t) ---- */
static int same(const void *a, const void *c, unsigned n);
static void kit_take(const fbx_song_t *s, fbx_kit_t *k)       /* de la canción al sonido del patrón */
{
    fg_copy(k->model, s->model, 8);
    for (unsigned t = 0; t < 8; t++) fg_copy(k->kp[t], s->p[t][s->model[t] % FBX_NM], 8);
    fg_copy(k->mix, s->mix, 32); fg_copy(k->mix2, s->mix2, 32); fg_copy(k->lfo, s->lfo, 32); fg_copy(k->lfo2, s->lfo2, 32);
    fg_copy(k->scl2, s->scl2, 32); fg_copy(k->azar, s->azar, 8);
    fg_copy(k->arp, s->arp[4], 16); fg_copy(k->arp2, s->arp2[4], 16); k->arp_on = s->arp_on;
}
static void kit_put(fbx_song_t *s, const fbx_kit_t *k)        /* y de regreso */
{
    fg_copy(s->model, k->model, 8);
    for (unsigned t = 0; t < 8; t++) fg_copy(s->p[t][s->model[t] % FBX_NM], k->kp[t], 8);
    fg_copy(s->mix, k->mix, 32); fg_copy(s->mix2, k->mix2, 32); fg_copy(s->lfo, k->lfo, 32); fg_copy(s->lfo2, k->lfo2, 32);
    fg_copy(s->scl2, k->scl2, 32); fg_copy(s->azar, k->azar, 8);
    fg_copy(s->arp[4], k->arp, 16); fg_copy(s->arp2[4], k->arp2, 16); s->arp_on = k->arp_on;
}
/* audio: el secuenciador entra al patrón p (su on_kit, antes de los primeros pasos): lo que él sabe del sonido */
static void kit_seq(void *ctx, unsigned p)
{
    fg_box_t *b = ctx;
    fg_seq_t *q = &b->Q;
    const fbx_kit_t *k = &b->kit[p % FBX_NP];
    for (unsigned t = 0; t < 8; t++) {
        unsigned m = k->model[t];
        if (q->model[t] != m) fg_seq_model(q, t, m);
        for (unsigned i = 0; i < 8; i++) if (q->pbase[t][m][i] != k->kp[t][i]) fg_seq_param(q, t, m, i, k->kp[t][i]);
        for (unsigned i = 0; i < 4; i++) fg_seq_mix(q, t, i, k->mix[t][i]);
        if (!same(q->lfo[t], k->lfo[t], 4)) fg_seq_lfo(q, t, k->lfo[t]);
        if (!same(q->lfo2[t], k->lfo2[t], 4)) fg_seq_lfo2(q, t, k->lfo2[t]);
        for (unsigned i = 1; i < 4; i++) fg_seq_track2(q, t, i, k->scl2[t][i]);
        q->azar[t] = k->azar[t];
    }
}
/* audio: y los motores, la mezcla y el arpegiador, en la muestra en que empieza (FG_EV_KIT, por grupo). Solo
 * cambia lo distinto: un pad que suena con el mismo motor sigue; con otro motor, su voz termina como venía */
static uint8_t engine_p(fg_box_t *b, unsigned t, unsigned m, unsigned i);
static void kit_engines(fg_box_t *b, unsigned g, unsigned p)
{
    const fbx_kit_t *k = &b->kit[p % FBX_NP];
    if (g == G_MIX) {
        for (unsigned t = 0; t < 8; t++) for (unsigned i = 0; i < 4; i++) { fg_mix_strip(&b->MX, t, i, k->mix[t][i]); fg_mix_strip(&b->MX, t, 4 + i, k->mix2[t][i]); }
        for (unsigned s = 0; s < 4; s++) {
            fbx_arp_t *a = &b->ar[s];
            fg_copy(a->cfg, k->arp[s], 4); fg_copy(a->cfg2, k->arp2[s], 4);
            a->on = (k->arp_on >> (4 + s)) & 1u;
            if (!a->on) a->held = 0;
            if (!a->on || (!a->cfg[3] && !a->held)) { a->n = 0; a->pos = 0; a->rep = 0; }
        }
        return;
    }
    if (g != G_DRUM && g != G_SYNTH) return;
    for (unsigned t = g == G_DRUM ? 0u : 4u, e = t + 4u; t < e; t++) {
        unsigned m = k->model[t];
        if (b->a_model[t] != m) eng_model(b, t, m);
        for (unsigned i = 0; i < 8; i++) if (engine_p(b, t, m, i) != k->kp[t][i]) eng_param(b, t, m, i, k->kp[t][i]);
    }
}
/* interfaz: el sonido del patrón que se ve, ya, sin esperar al compás (pegar un patrón encima del que suena) */
static void kit_now(fg_box_t *b)
{
    pause_audio(b);
    kit_seq(b, b->s.cur);
    kit_engines(b, G_DRUM, b->s.cur); kit_engines(b, G_SYNTH, b->s.cur); kit_engines(b, G_MIX, b->s.cur);
    resume_audio(b);
}
static int pat_used(const fg_box_t *b, unsigned p)
{
    for (unsigned t = 0; t < 8; t++) for (unsigned s = 0; s < FG_SEQ_NS; s++) if (b->Q.pat[p].tr[t].st[s].v) return 1;
    return 0;
}
/* un patrón vacío y sin sonido propio empieza con el sonido del que suena */
static void kit_inherit(fg_box_t *b, unsigned p)
{
    if (p >= FBX_NP || p == b->s.cur || ((b->kit_own >> p) & 1u) || pat_used(b, p)) return;
    kit_take(&b->s, &b->kit[p]);
}
static void queue_pat(fg_box_t *b, unsigned p) { kit_inherit(b, p); post(b, M_QUEUE, 0, 0, 0, (int32_t)p); }

static const uint8_t MIX0[8][4] = {{105, 64, 0, 0}, {95, 64, 0, 20}, {80, 82, 0, 0}, {85, 44, 40, 0},
                                   {95, 64, 0, 0}, {80, 40, 50, 30}, {82, 64, 10, 60}, {85, 90, 0, 10}};
static void song_defaults(fg_box_t *b)
{
    static const uint8_t M0[8] = {0, 0, 0, 0, FGY_ACIDO, FGY_SH, FGY_FM, 11};   /* (11: TABLA) */
    fbx_song_t *s = &b->s;
    fg_zero(s, sizeof *s);
    for (unsigned t = 0; t < 8; t++) {
        s->model[t] = M0[t];
        for (unsigned m = 0; m < NSTORE[t]; m++) for (unsigned i = 0; i < 8; i++) s->p[t][m][i] = engine_p(b, t, m, i);
        for (unsigned i = 0; i < 4; i++) s->mix[t][i] = MIX0[t][i];
        s->lfo[t][1] = 40;
    }
    for (unsigned i = 0; i < 8; i++) s->fx[i] = FXDEF[i];
    s->bpm = 124; s->scale = 1;
    for (unsigned r = 0; r < 16; r++) { s->crow[r] = 255; s->crep[r] = 1; }
    s->reloj = 3;
    for (unsigned t = 0; t < 8; t++) {
        s->mix2[t][0] = 64; s->mix2[t][3] = t ? 64 : 0;  /* FILTRO abierto; SIDECHAIN: lo de siempre (el bombo no se baja solo) */
        s->scl2[t][1] = 64; s->scl2[t][3] = 127;          /* sin transponer; DENSIDAD: todos los pasos */
        s->lfo2[t][1] = 40;
        s->arp[t][1] = 1;                                  /* 1/16 */
        s->arp2[t][0] = 64; s->arp2[t][2] = 100;           /* LARGO como siempre, PROBABILIDAD 100 % */
    }
    for (unsigned p = 0; p < FBX_NP; p++) for (unsigned t = 0; t < 8; t++) fg_seq_clear_track(&b->Q.pat[p].tr[t]);
    seed_pattern(&b->Q.pat[0]);
}

void fg_box_init(fg_box_t *b, void *vis_mem, unsigned vis_w, unsigned vis_h, unsigned vis_hist, uint32_t seed)
{
    int (*sw)(unsigned, const void *, uint32_t) = b->store_write;
    int (*sr)(unsigned, void *, uint32_t, uint32_t *) = b->store_read;
    int (*sh)(unsigned) = b->store_has;
    uint32_t (*ms)(void) = b->ms;
    int (*si)(unsigned, uint32_t *, uint32_t *) = b->store_info;
    int (*so)(const uint8_t *, unsigned) = b->sysex_out;
    const fg_usr_io_t *ui = b->usr_io;
    const char *ver = b->version;
    fg_zero(b, sizeof *b);
    b->store_write = sw; b->store_read = sr; b->store_has = sh; b->ms = ms;
    b->store_info = si; b->sysex_out = so; b->usr_io = ui; b->version = ver;
    px_init();
    fg_kick_init(&b->K); fg_snare_init(&b->SN); fg_metal_init(&b->MT); fg_perc_init(&b->PC);
    for (unsigned k = 0; k < 4; k++) fg_synth_init(&b->SY[k], 0, 0);
    for (unsigned t = 0; t < 8; t++) fg_cand_init(&b->CA[t], t < 4 ? CAND[t][3] : FGC_CUATRO);
    fg_metal_init(&b->MT2); fg_metal_model(&b->MT2, 1);
    fg_mix_init(&b->MX);
    fg_seq_init(&b->Q, FG_SR, seed);
    for (unsigned t = 0; t < 8; t++)                     /* INICIAL de los nuevos: el secuenciador guarda sus perillas */
        for (unsigned m = 0; m < NSTORE[t]; m++) if (CAND[t][m] < FGC_N) fg_copy(b->Q.pbase[t][m], FGC_DEF[CAND[t][m]], 8);
    song_defaults(b);
    for (unsigned t = 0; t < 8; t++) fg_copy(DEF_P[t], b->s.p[t], sizeof DEF_P[t]);
    for (unsigned p = 0; p < FBX_NP; p++) kit_take(&b->s, &b->kit[p]);
    b->Q.on_kit = kit_seq; b->Q.kit_ctx = b;
    push_all(b);
    for (int t = 0; t < 8; t++) b->pos[t] = -1;
    b->a_queued = 255;
    b->page = PG_EDIT; b->seqmode = 1; b->queued = 255;
    b->copy_kind = 0;
    fg_vis_init(&b->vis, vis_mem, vis_w, vis_h, vis_hist, seed ^ 0x5f3759dfu);
    b->rng = seed * 2654435761u + 1u;
    b->perf_last = 255;
    for (unsigned i = 0; i < 16; i++) b->pk[i][0] = b->pk[i][1] = 64;
    b->avisos = 1; b->ubic = 1;                          /* (de fábrica: avisos largos y la franja de ubicación) */
}

/* ---- qué hace cada perilla ahora (target() de la caja) ---- */

enum { TK_NONE, TK_ARP, TK_PARAM, TK_AZAR, TK_PLOCK, TK_MIX, TK_MLOCK, TK_FX, TK_SCL, TK_LFO, TK_GLO, TK_GLO2, TK_GLO3, TK_CHAIN, TK_SCL2, TK_LFO2,
       TK_ARPC, TK_PERFK };
typedef struct { uint8_t kind, idx; int16_t min, max; uint16_t step8; const char *label; } tgt_t;

static unsigned held_steps(fg_box_t *b, uint8_t *out)
{
    const fg_track_t *tr = TRK(b);
    unsigned n = 0;
    for (unsigned k = 0; k < b->nhw; k++) { unsigned s = b->sp * 16u + b->hw[k]; if (s < tr->len) out[n++] = (uint8_t)s; }
    return n;
}
static int rel_param(const fg_box_t *b, unsigned t, unsigned i) { (void)b; return is_synth(t) && i == 0; }
/* las páginas que se quedan con las blancas; en las demás son pasos (SEQ) o notas (ARP) */
static int keys_page(const fg_box_t *b) { return b->page == PG_ENV || b->page == PG_CHAIN || b->page == PG_PATS || b->page == PG_SLOTS; }
static int steps_ok(const fg_box_t *b) { return b->seqmode && !keys_page(b) && !held(b, FB_HOME) && !held(b, FB_FX) && !held_b(b, BK_COPY) && !held_b(b, BK_PASTE); }
/* los pasos que se sostienen para un lock: también en ENV (se sostienen antes de tocarlo, y ahí sus blancas no entran como pasos) */
static int locks_ok(const fg_box_t *b) { return steps_ok(b) || (b->seqmode && b->page == PG_ENV && !held(b, FB_HOME) && !held_b(b, BK_COPY) && !held_b(b, BK_PASTE)); }

static int tget(fg_box_t *b, const tgt_t *g);
static void hold_release(fg_box_t *b, unsigned t);
static int target(fg_box_t *b, unsigned k, tgt_t *g)
{
    unsigned t = b->sel;
    uint8_t hs[16];
    unsigned nhs = 0;
    if (locks_ok(b)) nhs = held_steps(b, hs);
    g->step8 = 256; g->min = 0; g->max = 127;
    if (b->page == PG_PASO) {                            /* SEQ otra vez: lo de los pasos que se sostienen */
        static const char *const L[4] = {"CONDICIÓN", "% AZAR", "REDOBLE", "DESFASE"};
        static const int16_t MI[4] = {0, 0, 1, -8}, MA[4] = {11, 100, 4, 7};
        static const uint16_t ST[4] = {128, 256, 96, 128};
        g->label = L[k];
        if (!nhs) return 0;
        g->kind = TK_ARP; g->idx = (uint8_t)k; g->min = MI[k]; g->max = MA[k]; g->step8 = ST[k];
        return 1;
    }
    {                                                    /* un efecto de performance sonando: K1 y K2 son suyos */
        static const char *const L[16][2] = {{0, 0}, {0, 0}, {"TAMAÑO", 0}, {"TAMAÑO", 0}, {"REVERSA VELOCIDAD", 0},
            {"VEL. CINTA", 0}, {"FRENO TIEMPO", 0}, {"GATE VELOCIDAD", "GATE ANCHO"}, {"FILTRO CORTE", "FILTRO RESO"},
            {"FILTRO CORTE", "FILTRO RESO"}, {"BITCRUSH", "CALIDAD"}, {"ECO REPITE", "ECO TONO"}, {"CONGELA TAMAÑO", "CONGELA TONO"},
            {0, 0}, {0, 0}, {0, 0}};
        unsigned e = b->perf_last;
        if (k < 2u && e < 16u && ((b->perf >> e) & 1u) && L[e][k]) {
            g->kind = TK_PERFK; g->idx = (uint8_t)k; g->label = L[e][k]; return 1;
        }
    }
    if (b->page == PG_ARP) {                             /* el arpegiador de la pista (MODO en NO: apagado) */
        static const char *const L[8] = {"MODO", "RITMO", "OCTAVAS", "SOSTENER", "DURACIÓN", "REPETIR", "% AZAR", "ACENTO"};
        static const int16_t MA[8] = {5, 5, 2, 1, 127, 3, 100, 3};
        static const uint16_t ST[8] = {96, 96, 96, 64, 256, 96, 256, 96};
        unsigned i = b->pn * 4u + k;
        g->label = L[i];
        if (!is_synth(t)) return 0;
        g->kind = TK_ARPC; g->idx = (uint8_t)i; g->max = MA[i]; g->step8 = ST[i]; return 1;
    }
    if (held(b, FB_HOME)) return 0;
    switch (b->page) {
    case PG_EDIT: {
        unsigned i = b->pn * 4u + k;
        g->idx = (uint8_t)i; g->label = PL(b, t, i);
        if (i == 7) { g->kind = TK_AZAR; return 1; }
        g->kind = nhs ? TK_PLOCK : TK_PARAM;
        if (is_samp(b, t)) {
            if (i == 0 && !is_synth(t)) { g->min = 40; g->max = 88; }
            if (i == 6) g->step8 = 43u * 256u;                /* un clic, otro MODO */
            if (i == 1) { static char L[24]; static const char *const BK[4] = {"BOMBOS", "SNARES", "TEXTURAS", "TUYOS"};
                          int v = tget(b, g); scpy(L, BK[fg_samp_bank((unsigned)v)], sizeof L); g->label = L; }   /* (el banco: «SAMPLE · …» no cabía) */
        }
        return 1; }
    case PG_ENV:
        if (b->pn) { static const char *const L[4] = {"FILTRO", "ANCHO", "SATURACIÓN", "SIDECHAIN"}; g->idx = (uint8_t)(4 + k); g->label = L[k]; g->kind = TK_MIX; return 1; }
        g->idx = (uint8_t)k; g->label = MIXL[k]; g->kind = nhs ? TK_MLOCK : TK_MIX; return 1;
    case PG_FX: g->idx = FXPAGE[b->pn & 1u][k]; g->label = FXL[g->idx]; g->kind = TK_FX; return 1;
    case PG_SCL: {
        if (b->pn) {
            static const char *const L[4] = {"DESPLAZAR", "TRANSPONER", "HUMANIZAR", "DENSIDAD"};
            static const int16_t MI[4] = {-64, 40, 0, 0}, MA[4] = {64, 88, 127, 127};
            static const uint16_t ST[4] = {256, 128, 256, 256};
            g->kind = TK_SCL2; g->idx = (uint8_t)k; g->label = L[k]; g->min = MI[k]; g->max = MA[k]; g->step8 = ST[k]; return 1;
        }
        static const char *const L[4] = {"PASOS", "VELOCIDAD", "EUCLÍDEO", "GIRAR"};
        static const int16_t MI[4] = {1, 0, 0, 0}, MA[4] = {32, 2, 32, 31};
        static const uint16_t ST[4] = {256, 64, 256, 256};
        g->kind = TK_SCL; g->idx = (uint8_t)k; g->label = L[k]; g->min = MI[k]; g->max = MA[k]; g->step8 = ST[k]; return 1; }
    case PG_LFO: {
        static const char *const L[4] = {"DESTINO", "VELOCIDAD", "PROFUNDIDAD", "FORMA"};
        static const int16_t MA[4] = {6, 127, 127, 4};
        static const uint16_t ST[4] = {96, 256, 256, 96};
        static const char *const L2[4] = {"DESTINO 2", "VELOCIDAD 2", "PROFUNDIDAD 2", "FORMA 2"};
        g->kind = b->pn ? TK_LFO2 : TK_LFO; g->idx = (uint8_t)k; g->label = b->pn ? L2[k] : L[k]; g->max = MA[k]; g->step8 = ST[k]; return 1; }
    case PG_GLO:
        if (b->pn == 0) {
            static const char *const L[4] = {"TEMPO", "SWING", "NOTA BASE", "ESCALA"};
            static const int16_t MI[4] = {60, 0, -12, 0}, MA[4] = {200, 75, 12, 7};
            static const uint16_t ST[4] = {256, 256, 128, 96};
            g->kind = TK_GLO; g->idx = (uint8_t)k; g->label = L[k]; g->min = MI[k]; g->max = MA[k]; g->step8 = ST[k]; return 1;
        }
        if (b->pn == 2) {                                /* pág. 3: la pantalla (del aparato, no del proyecto) */
            static const char *const L[4] = {"INTERFAZ", "UBICACIÓN", "TECLAS", 0};
            static const int16_t MA[4] = {2, 1, 3, 0};
            static const uint16_t ST[4] = {96, 64, 64, 0};
            g->label = L[k] ? L[k] : "–";
            if (!L[k]) return 0;
            g->kind = TK_GLO3; g->idx = (uint8_t)k; g->label = L[k]; g->max = MA[k]; g->step8 = ST[k]; return 1;
        }
        {
            static const char *const L[4] = {"MUTES", "RELOJ", "IDIOMA", "MIDI"};
            static const int16_t MA[4] = {1, 3, FG_LANGS - 1, 3};
            static const uint16_t ST[4] = {64, 96, 96, 96};
            g->kind = TK_GLO2; g->idx = (uint8_t)k; g->label = L[k]; g->max = MA[k]; g->step8 = ST[k]; return 1;
        }
    case PG_CHAIN: {
        static const char *const L[4] = {"PATRÓN", "VECES", 0, "CADENA"};
        static const int16_t MI[4] = {0, 1, 0, 0}, MA[4] = {FBX_NP, 16, 0, 1};
        static const uint16_t ST[4] = {128, 128, 0, 64};
        if (k == 2) return 0;
        g->kind = TK_CHAIN; g->idx = (uint8_t)k; g->label = L[k]; g->min = MI[k]; g->max = MA[k]; g->step8 = ST[k]; return 1; }
    }
    return 0;
}

static int tget(fg_box_t *b, const tgt_t *g)
{
    unsigned t = b->sel;
    fg_track_t *tr = TRK(b);
    uint8_t hs[16];
    unsigned nhs = held_steps(b, hs);
    switch (g->kind) {
    case TK_ARP: { const fg_step_t *st = &tr->st[hs[0]]; return g->idx == 0 ? st->c : g->idx == 1 ? st->p : g->idx == 2 ? st->r : st->u; }
    case TK_PARAM: return P(b, t)[g->idx];
    case TK_AZAR: return b->s.azar[t];
    case TK_PLOCK: { uint8_t v = nhs ? tr->st[hs[0]].lk[g->idx] : FG_NONE; return v != FG_NONE ? v : rel_param(b, t, g->idx) ? 64 : P(b, t)[g->idx]; }
    case TK_MIX: return g->idx < 4 ? b->s.mix[t][g->idx] : b->s.mix2[t][g->idx - 4];
    case TK_SCL2: return g->idx == 0 ? 0 : b->s.scl2[t][g->idx];
    case TK_LFO2: return b->s.lfo2[t][g->idx];
    case TK_ARPC: return g->idx >= 4 ? b->s.arp2[t][g->idx - 4] : g->idx ? b->s.arp[t][g->idx] : ((b->s.arp_on >> t) & 1u) ? b->s.arp[t][0] + 1 : 0;
    case TK_PERFK: return b->perf_last < 16u ? b->pk[b->perf_last][g->idx] : 64;
    case TK_MLOCK: { uint8_t v = nhs ? tr->st[hs[0]].lk[8 + g->idx] : FG_NONE; return v != FG_NONE ? v : b->s.mix[t][g->idx]; }
    case TK_FX: return b->s.fx[g->idx];
    case TK_SCL: return g->idx == 0 ? tr->len : g->idx == 1 ? tr->spd : b->s.eu[b->s.cur][t][g->idx - 2];
    case TK_LFO: return b->s.lfo[t][g->idx];
    case TK_GLO: return g->idx == 0 ? b->s.bpm : g->idx == 1 ? b->s.swing : g->idx == 2 ? b->s.transp : b->s.scale;
    case TK_GLO2: return g->idx == 0 ? b->s.muteq : g->idx == 1 ? b->s.reloj : g->idx == 2 ? fg_lang : b->s.mnotes;
    case TK_GLO3: return g->idx == 0 ? b->avisos : g->idx == 1 ? b->ubic : b->keyled;
    case TK_CHAIN: { unsigned r = b->crow_cur; return g->idx == 0 ? (b->s.crow[r] == 255 ? 0 : b->s.crow[r] + 1) : g->idx == 1 ? b->s.crep[r] : b->s.chain_on; }
    }
    return 0;
}

static void euclid(fg_box_t *b, unsigned t)
{
    fg_track_t *tr = &b->Q.pat[b->s.cur].tr[t];
    unsigned h = b->s.eu[b->s.cur][t][0], r = b->s.eu[b->s.cur][t][1], n = tr->len;
    if (!h) return;
    for (unsigned i = 0; i < n; i++) {
        unsigned j = (i + n - r % n) % n;
        int on = (j * h) % n < h;
        tr->st[i].v = (uint8_t)(on ? (tr->st[i].v == 2 ? 2 : 1) : 0);
    }
}

static void tset(fg_box_t *b, const tgt_t *g, int v)
{
    unsigned t = b->sel, m = b->s.model[t];
    fg_track_t *tr = TRK(b);
    uint8_t hs[16];
    unsigned nhs = held_steps(b, hs);
    switch (g->kind) {
    case TK_ARP:
        for (unsigned k = 0; k < nhs; k++) {
            fg_step_t *st = &tr->st[hs[k]];
            if (g->idx == 0) st->c = (uint8_t)v; else if (g->idx == 1) st->p = (uint8_t)v; else if (g->idx == 2) st->r = (uint8_t)v; else st->u = (int8_t)v;
        }
        break;
    case TK_PARAM:
        P(b, t)[g->idx] = (uint8_t)v; send_param(b, t, m, g->idx);
        if (b->rec && b->playing && b->pos[t] >= 0) au_set(&tr->st[b->pos[t]], g->idx, (unsigned)v);
        break;
    case TK_AZAR: b->s.azar[t] = (uint8_t)v; post(b, M_AZAR, t, 0, 0, v); break;
    case TK_PLOCK: for (unsigned k = 0; k < nhs; k++) tr->st[hs[k]].lk[g->idx] = (uint8_t)v; break;
    case TK_MIX:
        if (g->idx < 4) b->s.mix[t][g->idx] = (uint8_t)v; else b->s.mix2[t][g->idx - 4] = (uint8_t)v;
        post(b, M_MIX, t, g->idx, 0, v); break;
    case TK_SCL2:
        if (g->idx == 0) { move_steps(b, v); break; }
        b->s.scl2[t][g->idx] = (uint8_t)v; post(b, M_SCL2, t, g->idx, 0, v); break;
    case TK_LFO2: b->s.lfo2[t][g->idx] = (uint8_t)v; send_lfo2(b, t); break;
    case TK_ARPC:
        if (g->idx >= 4) b->s.arp2[t][g->idx - 4] = (uint8_t)v;
        else if (g->idx == 0) { if (v) { b->s.arp_on |= (uint8_t)(1u << t); b->s.arp[t][0] = (uint8_t)(v - 1); } else b->s.arp_on &= (uint8_t)~(1u << t); }
        else b->s.arp[t][g->idx] = (uint8_t)v;
        if (g->idx == 3 && !v) hold_release(b, t);
        send_arp(b, t); break;
    case TK_PERFK: {
        unsigned e = b->perf_last, bit = 0;
        if (e >= 16u) break;
        b->pk[e][g->idx] = (uint8_t)v;
        while (bit < 12u && !((PERF[e].mix >> bit) & 1u)) bit++;
        if (bit < 12u) post(b, M_PERFK, bit, g->idx, 0, v);
        break; }
    case TK_MLOCK: for (unsigned k = 0; k < nhs; k++) tr->st[hs[k]].lk[8 + g->idx] = (uint8_t)v; break;
    case TK_FX: b->s.fx[g->idx] = (uint8_t)v; post(b, M_FX, 0, g->idx, 0, v); break;
    case TK_SCL: {
        uint8_t *eu = b->s.eu[b->s.cur][t];
        if (g->idx == 0) { tr->len = (uint8_t)v; if (eu[0] > v) eu[0] = (uint8_t)v; if (b->sp * 16 >= v) b->sp = 0; }
        else if (g->idx == 1) tr->spd = (uint8_t)v;
        else if (g->idx == 2) {
            int nv = v > tr->len ? tr->len : v;
            if (eu[0] == 0 && nv > 0) {                  /* el primer giro guarda lo que hiciste a mano */
                for (unsigned s = 0; s < 32; s++) b->s.hand[b->s.cur][t][s] = tr->st[s].v;
                b->s.has_hand[b->s.cur] |= (uint8_t)(1u << t);
            }
            eu[0] = (uint8_t)nv;
            if (nv == 0 && ((b->s.has_hand[b->s.cur] >> t) & 1u)) {
                for (unsigned s = 0; s < 32; s++) tr->st[s].v = b->s.hand[b->s.cur][t][s];
                b->s.has_hand[b->s.cur] &= (uint8_t)~(1u << t);
            } else euclid(b, t);
        } else { eu[1] = (uint8_t)(v % (tr->len ? tr->len : 1)); euclid(b, t); }
        break; }
    case TK_LFO: b->s.lfo[t][g->idx] = (uint8_t)v; send_lfo(b, t); break;
    case TK_GLO:
        if (g->idx == 0) { b->s.bpm = (uint8_t)v; post(b, M_BPM, 0, 0, 0, v); }
        else if (g->idx == 1) { b->s.swing = (uint8_t)v; post(b, M_SWING, 0, 0, 0, v); }
        else if (g->idx == 2) { b->s.transp = (int8_t)v; post(b, M_TRANSP, 0, 0, 0, v); }
        else b->s.scale = (uint8_t)v;
        break;
    case TK_GLO2:
        if (g->idx == 0) { b->s.muteq = (uint8_t)v; post(b, M_MUTEQ, 0, 0, 0, v); }
        else if (g->idx == 2) { fg_lang = (uint8_t)v; dev_dirty = 1; return; }   /* (del aparato, no del proyecto) */
        else { if (g->idx == 1) b->s.reloj = (uint8_t)v; else b->s.mnotes = (uint8_t)v; send_midi_cfg(b); }
        break;
    case TK_GLO3:                                        /* (del aparato, no del proyecto) */
        if (g->idx == 0) b->avisos = (uint8_t)v; else if (g->idx == 1) b->ubic = (uint8_t)v; else b->keyled = (uint8_t)v;
        dev_dirty = 1;
        return;
    case TK_CHAIN: {
        unsigned r = b->crow_cur;
        int was = b->s.chain_on;
        if (g->idx == 0) {
            b->s.crow[r] = v ? (uint8_t)(v - 1) : 255;
            if (!b->s.crep[r]) b->s.crep[r] = 1;
            if (v && chain_rows(b) >= 2) b->s.chain_on = 1;   /* armar filas ya es armar la cadena */
        } else if (g->idx == 1) b->s.crep[r] = (uint8_t)v;
        else b->s.chain_on = (uint8_t)v;
        send_chain(b, b->s.chain_on && !was);
        break; }
    }
    mark(b);
}

static void fmt_param(fg_box_t *b, unsigned t, unsigned i, int v, int rel, char *o, unsigned cap)
{
    unsigned m = b->s.model[t];
    o[0] = 0;
    if (rel) { int d = v - 64; note_name(o, 24 + clampi(semi_of(P(b, t)[0]) + d, 0, 60), cap); scat(o, " (", cap); catsi(o, d, cap); scat(o, ")", cap); return; }
    if (is_synth(t)) {
        if (i == 0) { note_name(o, midi_of(v), cap); return; }
        if (m == FGY_FM && i == 1) { scpy(o, FMR[v * 9 / 128], cap); return; }
        if (m == FGY_SH && i == 1) { scpy(o, v <= 10 ? "SIERRA" : v < 36 ? "SIERRA·CUAD" : v <= 46 ? "CUADRADA" : v <= 84 ? "PULSO" : "PWM", cap); return; }
        if (m == FGY_SH && i == 2) { if (!v) scpy(o, "SIN SUB", cap); else { scpy(o, v > 95 ? "−2 OCT " : "−1 OCT ", cap); cati(o, v > 95 ? 127 : v * 127 / 95, cap); } return; }
        if (m == FGY_SH && i == 6) { scpy(o, SHF[v >> 5], cap); scat(o, " ", cap); cati(o, (v & 31) * 100 / 31, cap); return; }
    }
    if (is_samp(b, t)) {
        static const char *const MO[3] = {"GOLPE", "LAZO", "REVERSA"};
        const fg_sample_t *sm;
        switch (i) {
        case 0: catsi(o, clampi(v, 40, 88) - 64, cap); scat(o, " ST", cap); return;   /* (en los sintes, la nota: arriba) */
        case 1: sm = fg_samp_at((unsigned)v); scpy(o, sm ? raw(sm->name) : "NO HAY", cap); return;
        case 2: cati(o, v * 100 / 128, cap); scat(o, "%", cap); return;
        case 3: if (v >= 120) scpy(o, "COMPLETO", cap); else cati(o, v, cap); return;
        case 4: if (v >= 63 && v <= 65) scpy(o, "ABIERTO", cap); else { scpy(o, v < 64 ? "GRAVES " : "AGUDOS ", cap); cati(o, v < 64 ? 64 - v : v - 64, cap); } return;
        case 5: if (v) cati(o, v, cap); else scpy(o, "CERO", cap); return;
        case 6: scpy(o, MO[v * 3 / 128], cap); return;
        }
    }
    if (t == 1 && m == 1 && i == 1) { cati(o, 1 + v * 5 / 127, cap); scat(o, " PALMAS", cap); return; }
    if (i == 1 && is_synth(t) && m == FGY_TEXTURA && FG_SMP_TEX_N) { scpy(o, raw(FG_SMP_TEX[(unsigned)v * FG_SMP_TEX_N / 128u].name), cap); return; }   /* MUESTRA: su nombre */
    if (t == 3 && m == 0 && i == 1) { scpy(o, v < 60 ? "CAE" : v > 68 ? "SUBE" : "QUIETA", cap); return; }
    cati(o, v, cap);
}
static void fmt_mix(unsigned i, int v, char *o, unsigned cap)
{
    o[0] = 0;
    if (i == 1) { if (v < 60) { scpy(o, "IZQ ", cap); cati(o, 64 - v, cap); } else if (v > 68) { scpy(o, "DER ", cap); cati(o, v - 64, cap); } else scpy(o, "CENTRO", cap); return; }
    cati(o, v, cap);
}
static void fmt_fx(unsigned i, int v, char *o, unsigned cap)
{
    static const char *const DT[8] = {"1/32", "1/16", "3/32", "1/8", "3/16", "1/4", "3/8", "1/2"};
    o[0] = 0;
    if (i == 0) { scpy(o, DT[v * 8 / 128], cap); return; }
    if (i == 5) { if (v < 61) { scpy(o, "GRAVE ", cap); cati(o, 64 - v, cap); } else if (v > 67) { scpy(o, "AGUDO ", cap); cati(o, v - 64, cap); } else scpy(o, "ABIERTO", cap); return; }
    cati(o, v, cap);
}
static void tfmt(fg_box_t *b, const tgt_t *g, int v, char *o, unsigned cap)
{
    unsigned t = b->sel;
    o[0] = 0;
    switch (g->kind) {
    case TK_ARP:
        if (g->idx == 0) scpy(o, CONDS[clampi(v, 0, 11)], cap);
        else if (g->idx == 1) { cati(o, v, cap); scat(o, "%", cap); }
        else if (g->idx == 2) { scpy(o, "×", cap); cati(o, v, cap); }
        else { catsi(o, v, cap); scat(o, "/16", cap); }
        return;
    case TK_PARAM: fmt_param(b, t, g->idx, v, 0, o, cap); return;
    case TK_PLOCK: fmt_param(b, t, g->idx, v, rel_param(b, t, g->idx), o, cap); return;
    case TK_AZAR: if (v) cati(o, v, cap); else scpy(o, "CERO", cap); return;
    case TK_MIX: case TK_MLOCK:
        if (g->idx == 4) { if (v == 64) scpy(o, "ABIERTO", cap); else { scpy(o, v < 64 ? "GRAVES " : "AGUDOS ", cap); cati(o, v < 64 ? 64 - v : v - 64, cap); } return; }
        if (g->idx > 4) { if (g->idx == 7 && t == 0) { scpy(o, "(MANDA)", cap); return; } if (v) cati(o, v, cap); else scpy(o, "CERO", cap); return; }
        fmt_mix(g->idx, v, o, cap); return;
    case TK_SCL2:
        if (g->idx == 0) scpy(o, "← GIRA →", cap);
        else if (g->idx == 1) { if (v == 64) scpy(o, "CERO", cap); else { catsi(o, v - 64, cap); scat(o, t >= 4 ? " ST" : "", cap); } }
        else if (g->idx == 2) { if (v) cati(o, v, cap); else scpy(o, "CERO", cap); }
        else { if (v >= 127) scpy(o, "TODOS", cap); else { cati(o, v * 100 / 127, cap); scat(o, "%", cap); } }
        return;
    case TK_PERFK: if (v == 64) scpy(o, "COMO SIEMPRE", cap); else { catsi(o, v - 64, cap); } return;
    case TK_ARPC: {
        static const char *const MO[5] = {"ARRIBA", "ABAJO", "SUBE Y BAJA", "AL AZAR", "COMO TOCAS"};
        static const char *const VE[6] = {"1/32", "1/16", "1/8", "1/4", "1/16 TRESILLO", "1/8 TRESILLO"};
        static const char *const AC[4] = {"NO", "CADA 2", "CADA 3", "CADA 4"};
        if (g->idx == 0) scpy(o, v ? MO[clampi(v - 1, 0, 4)] : "NO", cap);
        else if (g->idx == 1) scpy(o, VE[clampi(v, 0, 5)], cap);
        else if (g->idx == 2) { cati(o, v + 1, cap); scat(o, v ? " OCTAVAS" : " OCTAVA", cap); }
        else if (g->idx == 3) scpy(o, v ? "SÍ" : "NO", cap);
        else if (g->idx == 4) { cati(o, v == 64 ? 100 : 12 + v * 176 / 127, cap); scat(o, "%", cap); }
        else if (g->idx == 5) { scpy(o, "×", cap); cati(o, v + 1, cap); }
        else if (g->idx == 6) { cati(o, v, cap); scat(o, "%", cap); }
        else scpy(o, AC[clampi(v, 0, 3)], cap);
        return; }
    case TK_FX: fmt_fx(g->idx, v, o, cap); return;
    case TK_SCL:
        if (g->idx == 0) { cati(o, v, cap); scat(o, " PASOS", cap); }
        else if (g->idx == 1) { scpy(o, SPEEDS[clampi(v, 0, 2)], cap); scat(o, "×", cap); }
        else if (g->idx == 2) { if (v) { cati(o, v, cap); scat(o, " DE ", cap); cati(o, TRK(b)->len, cap); } else scpy(o, "A MANO", cap); }
        else { scpy(o, "+", cap); cati(o, v, cap); }
        return;
    case TK_LFO: case TK_LFO2:
        if (g->idx == 0) scpy(o, PL(b, t, (unsigned)v), cap);
        else if (g->idx == 1) {                          /* 0.05·2^(v·9/127) Hz, con dos decimales */
            uint32_t hz100 = (uint32_t)(((uint64_t)5u * fg_exp2_q16((uint32_t)v * 9u * 65536u / 127u)) >> 16);
            cati(o, (int)(hz100 / 100u), cap); scat(o, ".", cap); if (hz100 % 100u < 10u) scat(o, "0", cap); cati(o, (int)(hz100 % 100u), cap); scat(o, " HZ", cap);
        } else if (g->idx == 3) scpy(o, SHAPES[clampi(v, 0, 4)], cap);
        else cati(o, v, cap);
        return;
    case TK_GLO:
        if (g->idx == 0) { cati(o, v, cap); scat(o, " BPM", cap); }
        else if (g->idx == 1) { cati(o, v, cap); scat(o, "%", cap); }
        else if (g->idx == 2) { catsi(o, v, cap); scat(o, " ST", cap); }
        else scpy(o, SCALEN[clampi(v, 0, 7)], cap);
        return;
    case TK_GLO2:
        if (g->idx == 0) scpy(o, v ? "AL COMPÁS" : "INMEDIATOS", cap);
        else if (g->idx == 1) { static const char *const R[4] = {"NO", "ENTRA", "SALE", "ENTRA Y SALE"}; scpy(o, R[clampi(v, 0, 3)], cap); }
        else if (g->idx == 2) scpy(o, FG_LANG_NAME[clampi(v, 0, FG_LANGS - 1)], cap);
        else { static const char *const N[4] = {"NO", "ENTRAN", "SALEN", "LAS DOS"}; scpy(o, N[clampi(v, 0, 3)], cap); }
        return;
    case TK_GLO3:
        if (g->idx == 0) { static const char *const A[3] = {"1 SEG", "2 SEG", "NO QUITAR"}; scpy(o, A[clampi(v, 0, 2)], cap); }
        else if (g->idx == 2) { static const char *const K[4] = {"SEGÚN ESTADO", "TENUES", "TODAS", "TENUES 1-5-9-13"}; scpy(o, K[clampi(v, 0, 3)], cap); }
        else scpy(o, v ? "SÍ" : "NO", cap);
        return;
    case TK_CHAIN:
        if (g->idx == 0) { if (v) { scpy(o, "PATRÓN ", cap); cati(o, v, cap); } else scpy(o, "– VACÍA", cap); }
        else if (g->idx == 1) { scpy(o, "×", cap); cati(o, v, cap); }
        else scpy(o, v ? "SÍ" : "NO", cap);
        return;
    }
}

static void clear_acc(fg_box_t *b) { for (int k = 0; k < 4; k++) b->acc_key[k] = 0; }

static void turn(fg_box_t *b, unsigned k, int d)
{
    tgt_t g;
    { unsigned a = b->kmov[k] + (unsigned)(d < 0 ? -d : d) * 48u; b->kmov[k] = (uint16_t)(a > 256u ? 256u : a); }   /* el visual siente el giro */
    if (!target(b, k, &g)) {
        if (b->page == PG_PASO) show_ov(b, g.label, "SOSTÉN UN PASO", 0);
        else if (b->page == PG_ARP) show_ov(b, TN[b->sel], "SOLO SINTES", 0);
        else show_ov(b, "LIBRE", "–", 0);
        return;
    }
    if ((g.kind == TK_PARAM || g.kind == TK_PLOCK) && g.idx == 1 && is_samp(b, b->sel)) {   /* SAMPLE: de uno en uno, sin huecos */
        unsigned v = (unsigned)tget(b, &g), w = v;
        for (int s = d < 0 ? -d : d; s > 0; s--) w = fg_samp_step(w, d > 0 ? 1 : -1);
        if (w != v) tset(b, &g, (int)w);
        char val[28];
        target(b, k, &g);                                 /* (el banco del nuevo) */
        tfmt(b, &g, (int)w, val, sizeof val);
        show_ov(b, g.label, val, (int)w * 2);
        return;
    }
    if (g.kind == TK_SCL2 && g.idx == 0) {               /* MOVER: un paso por clic, no una posición */
        move_steps(b, d > 0 ? 1 : -1);
        show_ov(b, "DESPLAZAR", d > 0 ? "→ UN PASO" : "← UN PASO", 128);
        return;
    }
    uint32_t key = 1u + b->page + b->pn * 16u + k * 64u + g.kind * 1024u;
    for (unsigned i = 0; i < b->nhw; i++) key = key * 31u + b->hw[i] + 1u;
    int cur = tget(b, &g);
    if (key != b->acc_key[k]) { b->acc_key[k] = key; b->acc[k] = cur * 256; }
    b->acc[k] = clampi(b->acc[k] + d * (int)g.step8, g.min * 256, g.max * 256);
    int v = (b->acc[k] + 128) >> 8;
    if (v != cur) tset(b, &g, v);
    for (unsigned i = 0; i < b->nhw; i++) b->used_w |= (uint16_t)(1u << b->hw[i]);
    char lab[44], val[28];
    scpy(lab, g.label, sizeof lab);
    uint8_t hs[16];
    unsigned nhs = held_steps(b, hs);
    if ((g.kind == TK_PLOCK || g.kind == TK_MLOCK) && nhs) {
        scat(lab, " · LOCK", sizeof lab);
        for (unsigned i = 0; i < nhs && i < 3; i++) { scat(lab, " ", sizeof lab); cati(lab, hs[i] + 1, sizeof lab); }
    } else if (g.kind == TK_ARP && nhs) { scat(lab, " · PASO ", sizeof lab); cati(lab, hs[0] + 1, sizeof lab); }
    else if (g.kind == TK_CHAIN) { b->ov.until = 0; return; }   /* (la tabla de la CADENA ya lo dice) */
    int nv = tget(b, &g);
    tfmt(b, &g, nv, val, sizeof val);
    int span = g.max - g.min;
    show_ov(b, lab, val, span ? (nv - g.min) * 256 / span : 0);
}

/* ---- perillas de arriba ---- */
static void select_track(fg_box_t *b, unsigned t) { b->sel = (uint8_t)t; b->sp = 0; clear_acc(b); show_big(b); mark(b); }


/* MUESTRA (bombo y caja hasta la 0.8) -> SAMPLE: el mismo sample, la misma altura y el mismo filtro. PEGADA sostenía
 * el golpe (bombo hasta ~1.2 s, caja hasta ~1.2 s) y lo empujaba: el sostén pasa a una CAÍDA que tarda lo mismo en bajar
 * 20 dB, y el empujón y SATURA (más el NIVEL de la caja) al NIVEL, que satura igual.
 * MUESTRA: TONO MUESTRA CAÍDA FILTRO SATURA ARRANQUE PEGADA NIVEL */
static unsigned isqrt(unsigned x) { unsigned r = 0; while ((r + 1u) * (r + 1u) <= x) r++; return r; }
static uint32_t tau_of(unsigned i) { return (uint32_t)((1u << 30) / (uint32_t)((1 << 30) - FG_DECAY[i])); }   /* muestras */
static void muestra_to_sample(unsigned t, const uint8_t *o, uint8_t *p)
{
    unsigned nb = t ? FG_SMP_SNR_N : FG_SMP_KICK_N, k = nb ? o[1] * nb / 128u : 0u;
    const fg_sample_t *s = nb ? (t ? &FG_SMP_SNR[k] : &FG_SMP_KICK[k]) : 0;
    unsigned lo = t ? 50u : 30u, d = lo + o[2] * (100u - lo) / 127u;           /* el índice de FG_DECAY de antes */
    uint32_t hold = t ? o[6] * 400u : o[6] * 17u * 44u, peg = 4096u + o[6] * 4096u * 25u / 10u / 127u;
    uint32_t drive = (4096u + 290u * o[4]) * peg / 4096u;                       /* Q12 */
    if (t) drive = drive * (o[7] * o[7] * 2u) / 32768u;                        /* (la caja también tenía su NIVEL) */
    unsigned st = s && s->len ? o[5] * 10u * 128u / s->len : 0u, c = 127u;
    if (o[2] < 120u) {
        uint32_t tau = tau_of(d) + hold * 10u / 23u;
        for (unsigned i = 30; i <= 110u; i++) if (tau_of(i) >= tau) { c = ((i - 30u) * 127u + 79u) / 80u; break; }
        if (c > 119u) c = 127u;
    }
    p[0] = (uint8_t)(64 + ((int)o[0] - 64) * 12 / 64);
    p[1] = (uint8_t)((t ? FGSB_CAJAS : FGSB_BOMBOS) + k);
    p[2] = (uint8_t)(st > 127u ? 127u : st);
    p[3] = (uint8_t)c;
    p[4] = (uint8_t)(o[3] >= 127u ? 64u : o[3] * 62u / 126u);
    p[5] = 0; p[6] = FGSV_GOLPE;
    unsigned nv = isqrt(drive);
    p[7] = (uint8_t)(nv > 127u ? 127u : nv);
}
static void preset_p(unsigned t, unsigned m, const uint8_t *src, uint8_t *out)
{
    if (t < 2u && m == DSAMPLE) muestra_to_sample(t, src, out); else fg_copy(out, src, 8);
}
/* un lock o una automatización de MUESTRA: qué perilla de SAMPLE es (255: ninguna) y su valor con el resto del sonido.
 * Un lock de MUESTRA lockea las perillas de SAMPLE que salen de esa (PEGADA: CAÍDA y NIVEL) */
static unsigned muestra_idx(unsigned i) { static const uint8_t N[8] = {0, 1, 3, 4, 7, 2, 7, 7}; return i < 8u ? N[i] : i; }
static void muestra_locks(unsigned t, const uint8_t *base, uint8_t *lk)
{
    static const uint8_t DEP[8] = {1u << 0, 1u << 1, 1u << 5 | 1u << 1, 1u << 2 | 1u << 6, 1u << 3, 0, 0, 1u << 4 | 1u << 6 | 1u << 7};
    uint8_t o[8], p[8];
    unsigned has = 0;
    for (unsigned i = 0; i < 8; i++) { o[i] = lk[i] != FG_NONE ? lk[i] : base[i]; if (lk[i] != FG_NONE) has |= 1u << i; }
    if (!has) return;
    muestra_to_sample(t, o, p);
    for (unsigned i = 0; i < 8; i++) lk[i] = has & DEP[i] ? p[i] : FG_NONE;
}

static unsigned presets_of(fg_box_t *b, unsigned t, const preset_t **fac, unsigned *nfac)
{
    unsigned m = b->s.model[t];
    unsigned c = CAND[t][m % FBX_NM];
    if (c == CN_PLACA) { *fac = PR_PLACA; *nfac = NP_(PR_PLACA); }
    else if (c != CN_OLD) { *fac = PR_C[c].p; *nfac = PR_C[c].n; }
    else if (is_synth(t)) { *fac = PR_Y[m % FGY_MODELS]; *nfac = PRN_Y[m % FGY_MODELS]; } else { *fac = PR_D[t][m % 3u]; *nfac = PRN_D[t][m % 3u]; }
    unsigned nu = 0;
    for (unsigned i = 0; i < UBN; i++) if (UB[i].key == t && UB[i].m == m) nu++;
    return nu;
}
/* SAMPLE: cada sample (de fábrica y TUYOS) también es un preset: el sonido de ahora con ese sample en la perilla SAMPLE,
 * así se recorren con PRESET sin perder lo que ya se movió (la perilla SAMPLE sigue en EDIT, para el LFO) */
static unsigned samples_n(const fg_box_t *b, unsigned t)
{
    unsigned n = 0;
    if (is_samp(b, t)) for (unsigned v = 0; v < FGSB_END; v++) n += fg_samp_valid(v);
    return n;
}
/* la lista de PRESETS: [EDITADO], INICIAL, de fábrica, [samples], guardados. Devuelve el nombre y los valores del i-ésimo */
static const char *preset_at(fg_box_t *b, unsigned t, unsigned i, uint8_t *out)
{
    unsigned m = b->s.model[t];
    const preset_t *fac; unsigned nfac;
    presets_of(b, t, &fac, &nfac);
    if (b->s.has_edited[t] & (1u << m)) { if (i == 0) { fg_copy(out, b->s.edited[t][m], 8); return "EDITADO"; } i--; }
    if (i == 0) { fg_copy(out, defp(t, m), 8); return "INICIAL"; }
    i--;
    if (i < nfac) { preset_p(t, m, fac[i].p, out); return fac[i].name; }
    i -= nfac;
    if (is_samp(b, t))
        for (unsigned v = 0; v < FGSB_END; v++) {
            if (!fg_samp_valid(v)) continue;
            if (i == 0) { fg_copy(out, P(b, t), 8); out[1] = (uint8_t)v; return fg_samp_at(v)->name; }
            i--;
        }
    for (unsigned k = 0; k < UBN; k++)
        if (UB[k].key == t && UB[k].m == m) { if (i == 0) { fg_copy(out, UB[k].p, 8); return UB[k].name; } i--; }
    return "";
}
static unsigned preset_count(fg_box_t *b, unsigned t)
{
    const preset_t *fac; unsigned nfac, nu = presets_of(b, t, &fac, &nfac);
    return ((b->s.has_edited[t] >> b->s.model[t]) & 1u) + 1u + nfac + samples_n(b, t) + nu;
}

static int same(const void *a, const void *c, unsigned n) { const uint8_t *x = a, *y = c; while (n--) if (*x++ != *y++) return 0; return 1; }
static int seq(const char *a, const char *c) { while (*a && *a == *c) { a++; c++; } return *a == *c; }
static uint8_t pack_buf[16384];                           /* (en el FM-1 va a .bss: el pool lo llenan la mezcla y el visual) */
/* el banco se escribe parado (borrar la flash detiene el código un momento: tocando, se oiría); si no, al parar */
static void ub_flush(fg_box_t *b)
{
    if (!ub_dirty || !b->store_write || b->playing || !px_take_buf(0)) return;
    pack_buf[0] = 0x80u | UB_VER;                         /* [versión][cuántos][sonidos] */
    pack_buf[1] = UBN;
    fg_copy(pack_buf + 2, UB, UBN * sizeof UB[0]);
    if (!b->store_write(FBX_UBANK_SLOT, pack_buf, 2u + UBN * sizeof UB[0])) ub_dirty = 0;
    else { show_ov(b, "SONIDOS", "NO SE GUARDARON", 0); b->retry_ms = b->now + 30000u; }
}
/* los ajustes del aparato (el idioma): aparte de los proyectos, se escriben parado */
static void dev_flush(fg_box_t *b)
{
    if (!dev_dirty || !b->store_write || b->playing) return;
    uint8_t d[4] = {1, fg_lang, (uint8_t)((b->avisos & 3u) | (b->ubic ? 0u : 4u) | (b->tip_seen ? 8u : 0u)), b->keyled};   /* [versión][idioma][avisos, sin franja, gestos vistos][teclas] */
    if (!b->store_write(FBX_DEV_SLOT, d, sizeof d)) dev_dirty = 0; else b->retry_ms = b->now + 30000u;
}
static void dev_load(fg_box_t *b)
{
    uint8_t d[8]; uint32_t n = 0;
    if (b->store_read && !b->store_read(FBX_DEV_SLOT, d, sizeof d, &n) && n >= 2u && d[0] == 1u && d[1] < FG_LANGS) fg_lang = d[1];
    if (n >= 3u && d[0] == 1u) { b->avisos = (d[2] & 3u) <= 2u ? d[2] & 3u : 1u; b->ubic = !(d[2] & 4u); b->tip_seen = (d[2] & 8u) != 0; }
    if (n >= 4u && d[0] == 1u) b->keyled = d[3] <= 3u ? d[3] : 0u;
}
/* el banco desde un búfer (la flash o la app); 0 = bien */
static int ub_from(const uint8_t *q, uint32_t n)
{
    if (!n) return -1;
    unsigned v1 = !(q[0] & 0x80u), h = v1 ? 1u : 2u, k = q[h - 1u];   /* (v1, 0.7: [cuántos][sonidos]) */
    if (k > FBX_UBANK || h + k * sizeof UB[0] > n || (!v1 && (q[0] & 0x7Fu) > UB_VER)) return -1;
    fg_copy(UB, q + h, k * sizeof UB[0]);
    UBN = (uint8_t)k;
    for (unsigned i = 0; i < UBN; i++) UB[i].name[sizeof UB[0].name - 1u] = 0;
    if (v1) {                                             /* de 0.7: los sintes cambiaron de número */
        unsigned j = 0;
        for (unsigned i = 0; i < UBN; i++) if (remap_upre_v4(&UB[i])) UB[j++] = UB[i];
        UBN = (uint8_t)j; ub_dirty = 1;
    }
    if (v1 || (q[0] & 0x7Fu) < 3u) {                      /* hasta la 0.8: MUESTRA pasa a SAMPLE */
        for (unsigned i = 0; i < UBN; i++)
            if (UB[i].key < 2u && UB[i].m == DSAMPLE) { uint8_t o[8]; fg_copy(o, UB[i].p, 8); muestra_to_sample(UB[i].key, o, UB[i].p); }
        ub_dirty = 1;
    }
    return 0;
}
static void ub_load(fg_box_t *b)
{
    uint32_t n = 0;
    UBN = 0;
    if (!b->store_read || b->store_read(FBX_UBANK_SLOT, pack_buf, sizeof pack_buf, &n) || !n) return;
    ub_from(pack_buf, n);
}
/* los sonidos que traía un proyecto de antes pasan al banco (sin repetir) */
static void ub_merge(fg_box_t *b)
{
    for (unsigned i = 0; i < b->nupre; i++) {
        const fbx_upre_t *u = &b->upre[i];
        int dup = 0;
        for (unsigned k = 0; k < UBN; k++) if (UB[k].key == u->key && UB[k].m == u->m && same(UB[k].p, u->p, 8)) dup = 1;
        if (!dup && UBN < FBX_UBANK) { UB[UBN++] = *u; ub_dirty = 1; }
    }
    b->nupre = 0;
}
/* el sonido tuyo que está a la vista en la lista de PRESETS (su lugar en el banco), o -1 */
static int ub_shown(fg_box_t *b, unsigned t, unsigned m)
{
    const preset_t *fac; unsigned nfac;
    presets_of(b, t, &fac, &nfac);
    int i = (int)b->preset_idx[t][m] - (int)((b->s.has_edited[t] >> m) & 1u) - 1 - (int)nfac;
    if (i < 0) return -1;
    for (unsigned k = 0; k < UBN; k++) if (UB[k].key == t && UB[k].m == m && i-- == 0) return (int)k;
    return -1;
}

/* HOME + SAVE (o HOME + PRESET a la derecha): el sonido de la pista al banco, con el nombre del motor y un número */
static void save_sound(fg_box_t *b)
{
    unsigned t = b->sel, m = b->s.model[t];
    if (UBN >= FBX_UBANK) { show_ov(b, "SONIDOS", "YA NO CABEN", 256); return; }
    char nm[12];
    for (unsigned n = 1;; n++) {                     /* el primer número libre: MOTOR 1, MOTOR 2… */
        char num[6]; num[0] = 0; cati(num, (int)n, sizeof num);
        unsigned nd = 0; while (num[nd]) nd++;
        unsigned j = 0, room = sizeof UB[0].name - 2u - nd; const char *mn = MN(b, t) + 1;   /* (sin la marca "\1") */
        while (mn[j] && j < room) { nm[j] = mn[j]; j++; }
        while (j && (mn[j] & 0xC0) == 0x80) j--;     /* (sin partir una letra con acento) */
        while (j && nm[j - 1] == ' ') j--;
        nm[j] = 0; scat(nm, " ", sizeof nm); scat(nm, num, sizeof nm);
        int used = 0;
        for (unsigned k = 0; k < UBN; k++) if (UB[k].key == t && UB[k].m == m && seq(UB[k].name, nm)) used = 1;
        if (!used) break;
    }
    fbx_upre_t *u = &UB[UBN++];
    u->key = (uint8_t)t; u->m = (uint8_t)m;
    scpy(u->name, nm, sizeof u->name);
    fg_copy(u->p, P(b, t), 8);
    b->preset_idx[t][m] = (uint8_t)(preset_count(b, t) - 1u);   /* queda a la vista: el último de la lista */
    ub_dirty = 1; ub_flush(b);
    show_ov(b, "SONIDO GUARDADO", raw(nm), 256);
}

static void enc_presets(fg_box_t *b, int d)
{
    unsigned t = b->sel, m = b->s.model[t];
    if (held(b, FB_HOME)) {                              /* HOME + derecha: guardar el sonido; + izquierda: borrar el tuyo */
        b->used_btn |= 1u << FB_HOME;
        if (b->saved_preset) return;
        b->saved_preset = 1;
        if (d < 0) {
            int k = ub_shown(b, t, m);
            if (k < 0) { show_ov(b, "BORRAR", "SOLO TUS SONIDOS", 256); return; }
            char nm[12]; scpy(nm, UB[k].name, sizeof nm);
            for (unsigned i = (unsigned)k; i + 1u < UBN; i++) UB[i] = UB[i + 1];
            UBN--; ub_dirty = 1; ub_flush(b);
            if (b->preset_idx[t][m]) b->preset_idx[t][m]--;
            show_ov(b, "SONIDO BORRADO", raw(nm), 256);
            return;
        }
        save_sound(b);
        return;
    }
    uint8_t pv[8];
    unsigned n = preset_count(b, t), cur = b->preset_idx[t][m];
    if (cur >= n) cur = n - 1u;
    preset_at(b, t, cur, pv);
    int differs = 0;
    for (unsigned j = 0; j < 8; j++) if (P(b, t)[j] != pv[j]) differs = 1;
    if (differs) {                                       /* tu versión queda primera en la lista */
        fg_copy(b->s.edited[t][m], P(b, t), 8);
        b->s.has_edited[t] |= (uint16_t)(1u << m);
        n = preset_count(b, t); cur = 0;
    }
    unsigned i = (unsigned)(((int)cur + d + (int)n * 4) % (int)n);
    b->preset_idx[t][m] = (uint8_t)i;
    const char *name = preset_at(b, t, i, pv);
    for (unsigned j = 0; j < 8; j++) { b->s.p[t][m][j] = pv[j]; send_param(b, t, m, j); }
    clear_acc(b);
    char lab[44];
    scpy(lab, TN[t], sizeof lab); scat(lab, " · ", sizeof lab); scat(lab, MN(b, t), sizeof lab);
    scat(lab, " · ", sizeof lab); cati(lab, (int)i + 1, sizeof lab); scat(lab, "/", sizeof lab); cati(lab, (int)n, sizeof lab);
    show_ov(b, lab, i == 0 || (i == 1 && (b->s.has_edited[t] >> m & 1u)) ? name : raw(name), n > 1 ? (int)(i * 256u / (n - 1u)) : 256);
    audition(b, -1); mark(b);
}

/* ---- al azar (HOME + EDIT o SCL: un dado, sin historial; HOME + OCT – deshace) y empezar de cero (mantener 1 s) ---- */
static unsigned rr(fg_box_t *b, unsigned n) { b->rng = b->rng * 1664525u + 1013904223u; return (b->rng >> 8) % n; }

/* un sonido: un preset de fábrica del motor, movido un poco; la NOTA de los sintes y el NIVEL se quedan */
static void rand_sound(fg_box_t *b)
{
    unsigned t = b->sel, m = b->s.model[t];
    uint8_t *p = P(b, t), o[8];
    const preset_t *fac; unsigned nfac;
    presets_of(b, t, &fac, &nfac);
    uint8_t base[8];
    if (nfac) preset_p(t, m, fac[rr(b, nfac)].p, base); else fg_copy(base, defp(t, m), 8);
    for (unsigned j = 0; j < 8; j++) o[j] = (uint8_t)clampi(base[j] + (int)rr(b, 41) - 20, 0, 127);
    o[7] = p[7];
    if (is_synth(t)) o[0] = p[0];
    if (is_samp(b, t)) { o[1] = p[1]; o[6] = p[6]; }        /* SAMPLE: el mismo sample y el mismo MODO */
    for (unsigned j = 0; j < 8; j++) { b->s.p[t][m][j] = o[j]; send_param(b, t, m, j); }
    clear_acc(b);
    char lab[44]; scpy(lab, TN[t], sizeof lab); scat(lab, " · AL AZAR", sizeof lab);
    show_ov(b, lab, "SONIDO", -1);
    audition(b, -1); mark(b);
}

/* un ritmo según la pista: bombo al piso o quebrado, caja en 2 y 4 con fantasmas, metales a contratiempo con
 * dieciseisavos y ratchets, percusión euclidiana con alturas, sintes en la escala con acentos; a veces otro largo */
static void gen_rhythm(fg_box_t *b, fg_track_t *tr, unsigned t)
{
    unsigned len = tr->len, spd = tr->spd;
    if (t >= 3 && rr(b, 4) == 0) { static const uint8_t PL[4] = {12, 14, 15, 10}; len = PL[rr(b, 4)]; }
    fg_seq_clear_track(tr);
    tr->len = (uint8_t)len; tr->spd = (uint8_t)spd;
    fg_step_t *st = tr->st;
    switch (t) {
    case 0:
        if (rr(b, 10) < 7) { for (unsigned s = 0; s < len; s += 4) st[s].v = 1; }
        else { static const uint8_t C[7] = {3, 6, 7, 8, 10, 11, 14}; st[0].v = 1; for (unsigned k = 2 + rr(b, 2); k; k--) { unsigned s = C[rr(b, 7)]; if (s < len) st[s].v = 1; } if (len > 16) for (unsigned s = 16; s < len; s++) st[s].v = st[s - 16].v; }
        st[0].v = 2;
        if (len >= 4 && rr(b, 3) == 0) { unsigned s = 1 + 2 * rr(b, len / 2); if (s < len && !st[s].v) { st[s].v = 1; st[s].p = 60; } }
        break;
    case 1:
        for (unsigned s = 4; s < len; s += 8) st[s].v = 2;
        if (rr(b, 4) == 0 && len > 13) { st[12].v = 0; st[rr(b, 2) ? 13 : 11].v = 2; }
        for (unsigned s = 1; s < len; s += 2) if (rr(b, 6) == 0) { st[s].v = 1; st[s].p = (uint8_t)(50 + rr(b, 30)); }
        if (rr(b, 3) == 0) { st[len - 1].v = 1; st[len - 1].r = (uint8_t)(2 + rr(b, 2)); }
        break;
    case 2: {
        unsigned sty = rr(b, 3);
        for (unsigned s = 0; s < len; s++) {
            if (s % 4 == 2) st[s].v = 2;
            else if (sty == 1 && rr(b, 10) < 6) st[s].v = 1;
            else if (sty == 2 && s % 2 == 0) st[s].v = 1;
        }
        for (unsigned k = rr(b, 3); k; k--) { unsigned s = rr(b, len); st[s].v = st[s].v ? st[s].v : 1; st[s].r = (uint8_t)(2 + rr(b, 2)); }
        break; }
    case 3: {
        unsigned h = 3 + rr(b, 5), r = rr(b, len);
        for (unsigned i = 0; i < len; i++) {
            unsigned j = (i + len - r) % len;
            if ((j * h) % len < h) { st[i].v = rr(b, 4) ? 1 : 2; if (rr(b, 2)) st[i].lk[0] = (uint8_t)(30 + rr(b, 80)); }
        }
        break; }
    default: {
        unsigned sc = b->s.scale & 7u, n = SCALE_N[sc], dens = t == 4 ? 45 : 30;
        for (unsigned s = 0; s < len; s++) {
            if (s == 0 ? rr(b, 10) < 7 : rr(b, 100) >= dens) continue;
            unsigned deg = rr(b, 5) < 2 ? 0 : rr(b, n);
            int oct = rr(b, 4) == 0 ? 12 : rr(b, 6) == 0 ? -12 : 0;
            st[s].v = rr(b, 5) ? 1 : 2;
            st[s].lk[0] = (uint8_t)clampi(64 + SCALE_I[sc][deg] + oct, 0, 127);
            if (rr(b, 10) == 0) st[s].r = 2;
        }
        break; }
    }
}
static uint32_t trk_sum(const fg_track_t *tr)
{
    uint32_t h = 2166136261u;
    const uint8_t *q = (const uint8_t *)tr;
    for (unsigned i = 0; i < sizeof *tr; i++) h = (h ^ q[i]) * 16777619u;
    return h;
}
static void rand_rhythm(fg_box_t *b)
{
    unsigned t = b->sel, key = t | (unsigned)b->s.cur << 3;
    fg_track_t *tr = TRK(b), nt = *tr;
    if (b->rtrk_t != key || b->rtrk_sum != trk_sum(tr)) { b->rtrk_t = (uint8_t)key; b->rtrk_len = tr->len; }
    nt.len = b->rtrk_len;
    gen_rhythm(b, &nt, t);
    pause_audio(b);
    *tr = nt;
    resume_audio(b);
    b->rtrk_sum = trk_sum(tr);
    b->s.eu[b->s.cur][t][0] = 0; b->s.has_hand[b->s.cur] &= (uint8_t)~(1u << t);
    char lab[44]; scpy(lab, TN[t], sizeof lab); scat(lab, " · AL AZAR", sizeof lab);
    show_ov(b, lab, "PATRÓN", -1);
    mark(b);
}

/* EDIT 1 s: el sonido INICIAL del motor (lo que había queda como EDITADO en PRESETS) */
static void init_sound(fg_box_t *b)
{
    unsigned t = b->sel, m = b->s.model[t];
    if (!same(P(b, t), defp(t, m), 8)) { fg_copy(b->s.edited[t][m], P(b, t), 8); b->s.has_edited[t] |= (uint16_t)(1u << m); }
    for (unsigned j = 0; j < 8; j++) { b->s.p[t][m][j] = defp(t, m)[j]; send_param(b, t, m, j); }
    b->preset_idx[t][m] = (uint8_t)((b->s.has_edited[t] >> m) & 1u);
    b->s.azar[t] = 0; post(b, M_AZAR, t, 0, 0, 0);
    b->pn = 0; clear_acc(b);
    char lab[44]; scpy(lab, TN[t], sizeof lab); scat(lab, " · ", sizeof lab); scat(lab, MN(b, t), sizeof lab);
    show_ov(b, lab, "INICIALIZADO", 256);
    audition(b, -1); mark(b);
}
/* SCL 1 s: la pista vacía (su largo y velocidad se quedan); una blanca 1 s en PATRONES: ese patrón vacío (su sonido se queda) */
static void clear_track(fg_box_t *b)
{
    unsigned t = b->sel;
    fg_track_t *tr = TRK(b);
    uint8_t len = tr->len, spd = tr->spd;
    pause_audio(b);
    fg_seq_clear_track(tr);
    tr->len = len; tr->spd = spd;
    resume_audio(b);
    b->s.eu[b->s.cur][t][0] = 0; b->s.has_hand[b->s.cur] &= (uint8_t)~(1u << t);
    char lab[44]; scpy(lab, TN[t], sizeof lab); scat(lab, " · PATRÓN ", sizeof lab); cati(lab, b->s.cur + 1, sizeof lab);
    show_ov(b, lab, "PISTA VACÍA", 0); mark(b);
}
static void clear_pattern(fg_box_t *b, unsigned p)
{
    pause_audio(b);
    for (unsigned t = 0; t < 8; t++) fg_seq_clear_track(&b->Q.pat[p].tr[t]);
    resume_audio(b);
    fg_zero(b->s.eu[p], sizeof b->s.eu[p]); b->s.has_hand[p] = 0;
    char lab[44]; scpy(lab, "PATRÓN ", sizeof lab); cati(lab, (int)p + 1, sizeof lab);
    show_ov(b, lab, "VACÍO", 0); mark(b);
}
/* ENV 1 s: la mezcla de la pista como al empezar (las dos páginas) */
static void reset_mix(fg_box_t *b)
{
    unsigned t = b->sel;
    static const uint8_t M2[4] = {64, 0, 0, 64};               /* FILTRO abierto, sin ANCHO ni SATURA, SIDECHAIN de siempre */
    for (unsigned i = 0; i < 4; i++) { b->s.mix[t][i] = MIX0[t][i]; post(b, M_MIX, t, i, 0, MIX0[t][i]); }
    for (unsigned i = 0; i < 4; i++) { b->s.mix2[t][i] = t == 0 && i == 3 ? 0 : M2[i]; post(b, M_MIX, t, 4 + i, 0, b->s.mix2[t][i]); }
    show_ov(b, TN[t], "MEZCLA INICIAL", 256); mark(b);
}
static void reset_fx(fg_box_t *b)
{
    for (unsigned i = 0; i < 8; i++) { b->s.fx[i] = FXDEF[i]; post(b, M_FX, 0, i, 0, FXDEF[i]); }
    b->perf = b->latch = b->perf_held = 0; send_perf(b);   /* (y los de performance, apagados) */
    show_ov(b, "EFECTOS", "INICIALIZADOS", 256); mark(b);
}
static void reset_lfo(fg_box_t *b)
{
    unsigned t = b->sel;
    b->s.lfo[t][2] = 0; b->s.lfo2[t][2] = 0;
    send_lfo(b, t); send_lfo2(b, t);
    show_ov(b, TN[t], "SIN LFO", 0); mark(b);
}
static void reset_glo(fg_box_t *b)
{
    b->s.swing = 0; post(b, M_SWING, 0, 0, 0, 0);
    b->s.transp = 0; post(b, M_TRANSP, 0, 0, 0, 0);
    b->s.scale = 1;
    show_ov(b, "SWING, NOTA BASE Y ESCALA", "INICIALIZADOS", 256); mark(b);
}
/* SOSTENER sin ARP: lo que se soltó deja de sonar (otra nota, o SOSTENER apagado) */
static void hold_release(fg_box_t *b, unsigned t)
{
    if (!is_synth(t)) return;
    for (unsigned j = 0; j < 16u; j++) if (b->hold_k[t - 4] >> j & 1u) post(b, M_NOTEOFF, t, 128u + j, 0, 0);
    b->hold_k[t - 4] = 0;
}
/* ARP 1 s: el arpegiador de la pista apagado y como al empezar (SOSTENER también: lo sostenido se calla) */
static void reset_arp(fg_box_t *b)
{
    unsigned t = b->sel;
    if (!is_synth(t)) return;
    static const uint8_t A0[4] = {0, 1, 0, 0}, A2[4] = {64, 0, 100, 0};
    b->s.arp_on &= (uint8_t)~(1u << t);
    fg_copy(b->s.arp[t], A0, 4); fg_copy(b->s.arp2[t], A2, 4);
    hold_release(b, t);
    send_arp(b, t);
    show_ov(b, TN[t], "ARP INICIAL", 0); mark(b);
}
/* REC 1 s: la automatización grabada de la pista, fuera */
static void clear_auto(fg_box_t *b)
{
    fg_track_t *tr = TRK(b);
    for (unsigned s = 0; s < 32; s++) for (unsigned i = 0; i < 4; i++) tr->st[s].au[i] = FG_NONE;
    show_ov(b, "AUTOMATIZACIÓN", "BORRADA", 0); mark(b);
}
/* SCL pág. 2, MOVER: los pasos de la pista corridos uno (con todo lo que traen), dentro de su largo */
static void move_steps(fg_box_t *b, int d)
{
    fg_track_t *tr = TRK(b);
    unsigned L = tr->len ? tr->len : 1u;
    fg_step_t tmp;
    pause_audio(b);
    if (d > 0) { tmp = tr->st[L - 1u]; for (unsigned s = L - 1u; s > 0; s--) tr->st[s] = tr->st[s - 1u]; tr->st[0] = tmp; }
    else { tmp = tr->st[0]; for (unsigned s = 0; s + 1u < L; s++) tr->st[s] = tr->st[s + 1u]; tr->st[L - 1u] = tmp; }
    resume_audio(b);
    mark(b);
}

/* ---- deshacer / rehacer: el sonido de las pistas y el patrón que se estaba editando ---- */
#define PACK_MAGIC 0x31424746u                           /* "FGB1" */
#define PACK_VER 9u                                      /* 9 (0.10): 16 motores por pista (los nuevos); 8: el sonido de cada patrón y ARP pág. 2; 7 (0.9): SAMPLE y RELOJ (migrate_v6); 6: golpes sueltos en máscaras, GOLPES a mano solo si hay */
static uint32_t enc_track(const fg_track_t *tr, uint8_t *buf, uint32_t cap);
static int dec_track(fg_track_t *tr, const uint8_t *buf, uint32_t len, uint32_t *n, unsigned ver);
/* (de las perillas de los motores, solo las del motor de cada pista: las de los demás no cambian con lo que se deshace) */
#define SNAP_SOUND(X) X(model) X(mix) X(mix2) X(fx) X(lfo) X(lfo2) X(azar) X(scl2) X(arp) X(arp2)
static uint32_t snap_take(fg_box_t *b, uint8_t *o)
{
    uint32_t n = 0, cap = FBX_UNDO_SZ;
    unsigned p = b->s.cur;
#define PUTF(f) do { if (n + sizeof b->s.f > cap) return 0; fg_copy(o + n, &b->s.f, sizeof b->s.f); n += sizeof b->s.f; } while (0);
    o[n++] = (uint8_t)p; o[n++] = b->s.arp_on;
    SNAP_SOUND(PUTF)
#undef PUTF
    if (n + 64u + 16u > cap) return 0;
    for (unsigned t = 0; t < 8; t++) { fg_copy(o + n, b->s.p[t][b->s.model[t] % FBX_NM], 8); n += 8; }
    fg_copy(o + n, b->s.eu[p], 16); n += 16;
    for (unsigned t = 0; t < 8; t++) { uint32_t k = enc_track(&b->Q.pat[p].tr[t], o + n, cap - n); if (!k) return 0; n += k; }
    return n;
}
static void snap_restore(fg_box_t *b, const uint8_t *o, uint32_t len)
{
    uint32_t n = 2;
    unsigned p = o[0];
    if (p >= FBX_NP) return;
    pause_audio(b);
    kit_take(&b->s, &b->kit[b->s.cur]);
    b->s.arp_on = o[1];
#define GETF(f) do { fg_copy(&b->s.f, o + n, sizeof b->s.f); n += sizeof b->s.f; } while (0);
    SNAP_SOUND(GETF)
#undef GETF
    for (unsigned t = 0; t < 8; t++) { fg_copy(b->s.p[t][b->s.model[t] % FBX_NM], o + n, 8); n += 8; }
    kit_take(&b->s, &b->kit[p]);                          /* (el sonido es del patrón del estado; se ve el de ahora) */
    kit_put(&b->s, &b->kit[b->s.cur]);
    fg_copy(b->s.eu[p], o + n, 16); n += 16;
    for (unsigned t = 0; t < 8; t++) if (dec_track(&b->Q.pat[p].tr[t], o, len, &n, PACK_VER)) break;
    push_all(b);
    resume_audio(b);
    clear_acc(b);
    b->dirty = 1; b->dirty_ms = b->now;
}
static void undo_commit(fg_box_t *b)                        /* lo de ahora queda como un estado (lo que había adelante se va) */
{
    if (b->u_i + 1u < b->u_n) b->u_n = (uint8_t)(b->u_i + 1u);
    if (b->u_n == FBX_UNDO_N) {
        for (unsigned k = 1; k < FBX_UNDO_N; k++) { fg_copy(b->undo[k - 1], b->undo[k], b->u_len[k]); b->u_len[k - 1] = b->u_len[k]; }
        b->u_n--;
    }
    uint32_t n = snap_take(b, b->undo[b->u_n]);
    if (!n) return;                                        /* (no cupo: se queda el anterior) */
    b->u_len[b->u_n] = (uint16_t)n;
    b->u_i = b->u_n++;
    b->u_dirty = 0;
}
static void undo_reset(fg_box_t *b) { b->u_n = 0; b->u_i = 0; undo_commit(b); }
static void undo_step(fg_box_t *b, int redo)
{
    char v[28];
    if (b->u_dirty) undo_commit(b);
    if (redo ? b->u_i + 1u >= b->u_n : b->u_i == 0) { show_ov(b, redo ? "REHACER" : "DESHACER", "NO HAY MÁS", 0); return; }
    b->u_i = (uint8_t)(redo ? b->u_i + 1u : b->u_i - 1u);
    snap_restore(b, b->undo[b->u_i], b->u_len[b->u_i]);
    v[0] = 0; cati(v, b->u_i + 1, sizeof v); scat(v, " DE ", sizeof v); cati(v, b->u_n, sizeof v);
    show_ov(b, redo ? "REHACER" : "DESHACER", v, b->u_n > 1 ? b->u_i * 256 / (b->u_n - 1) : 256);
}

/* ---- botones ----
 * Un toque abre la página del botón encima de lo que haya (ENV también sobre SEQ); otro toque, su segunda página.
 * Mantener 1 s vacía o regresa a como al empezar lo de esa página. HOME + otro botón es su segunda función. */
static const uint8_t PAGES_N[PG_N] = {2, 2, 2, 2, 2, 3, 1, 2, 1, 1, 1};
static int page_of(unsigned id)
{
    switch (id) {
    case FB_EDIT: return PG_EDIT; case FB_ENV: return PG_ENV; case FB_FX: return PG_FX; case FB_SCL: return PG_SCL;
    case FB_LFO: return PG_LFO; case FB_GLO: return PG_GLO; case FB_ARP: return PG_ARP;
    }
    return -1;
}
static void set_page(fg_box_t *b, unsigned pg)
{
    if (b->page == pg && PAGES_N[pg] > 1) b->pn = (uint8_t)((b->pn + 1u) % PAGES_N[pg]);
    else { b->page = (uint8_t)pg; b->pn = 0; }
    b->at_home = 0; b->arm = 0;
    clear_acc(b);
    int any = 0;
    for (unsigned k = 0; k < 4; k++) { tgt_t g; g.label = 0; int ok = target(b, k, &g); any |= ok || (g.label && pg == PG_PASO); scpy(b->names[k], ok || pg == PG_PASO ? g.label : "–", sizeof b->names[k]); }
    b->names_until = any ? ov_end(b, 1) : 0; b->ov.until = 0; b->big_until = 0;
}
/* HOME: al visual (las perillas, a EDIT); otro toque, los PATRONES */
static void go_home(fg_box_t *b)
{
    b->page = PG_EDIT; b->pn = 0; b->at_home = 1; b->arm = 0;
    b->ov.until = 0; b->names_until = 0; b->big_until = 0; clear_acc(b);
}
static void open_view(fg_box_t *b, unsigned pg)
{
    b->page = (uint8_t)pg; b->pn = 0; b->at_home = 0; b->arm = 0;
    b->ov.until = 0; b->names_until = 0; b->big_until = 0; clear_acc(b);
}

static int save_project(fg_box_t *b, unsigned slot);
static void load_project(fg_box_t *b, unsigned slot);
static void auto_save(fg_box_t *b);

/* mantener: lo de cada botón como al empezar (REC: la automatización de la pista). Desde 0.4 s la pantalla dice qué
 * va a pasar con una barra que se llena; soltar antes lo cancela. Lo que borra (pista, sonido, automatización) pide
 * 1.5 s; lo demás, 1 s. Después dice cómo deshacerlo. */
#define LONG_BTNS (1u << FB_EDIT | 1u << FB_SCL | 1u << FB_ENV | 1u << FB_FX | 1u << FB_LFO | 1u << FB_GLO | 1u << FB_ARP | 1u << FB_REC)
#define LONG_WARN 400u
static const uint8_t LONG_ID[8] = {FB_EDIT, FB_SCL, FB_ENV, FB_FX, FB_LFO, FB_GLO, FB_ARP, FB_REC};
static const char *const LONG_WHAT[8] = {"SONIDO INICIAL", "VACIAR PISTA", "MEZCLA INICIAL", "EFECTOS INICIALES", "QUITAR LFO",
                                         "GLOBALES INICIALES", "ARP INICIAL", "BORRAR AUTOMATIZACIÓN"};
static uint32_t long_ms(unsigned id) { return id == FB_SCL || id == FB_EDIT || id == FB_REC ? 1500u : 1000u; }
static int long_ok(const fg_box_t *b, unsigned id)       /* ¿este botón, sostenido así, va a inicializar? */
{
    if (!held(b, id) || ((b->used_btn | b->long_done) >> id & 1u)) return 0;
    if (b->wdown || b->bdown || held(b, FB_HOME)) return 0;   /* (con teclas o HOME apretados es otra cosa) */
    if (id == FB_REC && (b->page == PG_SLOTS || b->page == PG_PATS)) return 0;   /* (ahí REC + blanca borra: sostenerlo no es otra cosa) */
    return 1;
}
static void undo_hint(fg_box_t *b)                       /* el aviso de lo que se inicializó, con cómo deshacerlo */
{
    static const char H[] = "DESHACER: HOME + OCT-";
    unsigned n = 0, h = sizeof H - 1u;
    while (b->ov.label[n]) n++;
    if (n + 5u + h < sizeof b->ov.label) { scat(b->ov.label, " · ", sizeof b->ov.label); scat(b->ov.label, H, sizeof b->ov.label); }
    else scpy(b->ov.label, H, sizeof b->ov.label);
    b->ov.until = ov_end(b, 1);
}
static void long_press(fg_box_t *b)
{
    for (unsigned k = 0; k < 8; k++) {
        unsigned id = LONG_ID[k];
        if (!long_ok(b, id)) continue;
        uint32_t el = b->now - b->press_ms[id], need = long_ms(id);
        if (el < LONG_WARN) continue;
        if (el < need) { show_ov(b, "MANTÉN PARA", LONG_WHAT[k], (int)((el - LONG_WARN) * 256u / (need - LONG_WARN))); continue; }
        b->long_done |= (uint16_t)(1u << id);
        switch (id) {
        case FB_EDIT: init_sound(b); break;
        case FB_SCL: clear_track(b); break;
        case FB_ENV: reset_mix(b); break;
        case FB_FX: reset_fx(b); break;
        case FB_LFO: reset_lfo(b); break;
        case FB_GLO: reset_glo(b); break;
        case FB_ARP: reset_arp(b); break;
        default: clear_auto(b);
        }
        undo_hint(b);
    }
}

void fg_box_enc(fg_box_t *b, unsigned role, int d)
{
    if (!d) return;
    b->idle_ms = b->now; b->intro = 0;
    /* aceleración: girar rápido mueve más (solo perillas de rango largo) */
    uint32_t dt = b->now - b->enc_ms[role];
    b->enc_ms[role] = b->now;
    b->used_btn |= (uint16_t)(b->down & LONG_BTNS);   /* girar con el botón apretado no es mantenerlo */
    unsigned t = b->sel;
    switch (role) {
    case FE_SELECT: select_track(b, (unsigned)((int)t + (d > 0 ? 1 : -1) + 8) % 8u); audition(b, -1); return;
    case FE_ALGO: {
        unsigned n = nord(t), k = (ord_of(t, b->s.model[t]) + (d > 0 ? 1u : n - 1u)) % n;   /* en el orden de ALGO */
        b->s.model[t] = (uint8_t)ord_at(t, k);
        post(b, M_MODEL, t, b->s.model[t], 0, 0);
        clear_acc(b);
        char lab[32]; scpy(lab, TN[t], sizeof lab); scat(lab, " · MOTOR", sizeof lab);
        show_ov(b, lab, MN(b, t), n > 1 ? (int)(k * 256u / (n - 1u)) : 0);
        audition(b, -1); mark(b);
        return; }
    case FE_PRESET:
        enc_presets(b, d > 0 ? 1 : -1);
        return;
    default: {
        unsigned k = role - FE_K1;
        tgt_t g;
        int mult = 1;
        /* rango largo (0..127): 2 por clic despacio y hasta 12 girando rápido (de punta a punta en media vuelta);
         * rango corto (modos, listas): 1 por clic, 2 si va rápido */
        if (target(b, k, &g)) {
            if (g.kind == TK_GLO && g.idx == 0) mult = dt < 45u ? 3 : dt < 90u ? 2 : 1;   /* TEMPO: 1 BPM por clic despacio, 3 como mucho */
            else if (g.max - g.min > 40) mult = dt < 20u ? 12 : dt < 45u ? 7 : dt < 90u ? 3 : 1;   /* 1 por clic despacio; rápido, de punta a punta */
            else mult = dt < 45u ? 2 : 1;
        }
        turn(b, k, d * mult);
        return; }
    }
}

/* HOME + un botón: su segunda función */
static int home_combo(fg_box_t *b, unsigned id)
{
    switch (id) {
    case FB_EDIT: rand_sound(b); break;                  /* sonido al azar */
    case FB_SCL: rand_rhythm(b); break;                  /* ritmo al azar */
    case FB_SAVE: save_sound(b); break;                  /* el sonido de la pista al banco */
    case FB_OCTDN: case FB_OCTUP: undo_step(b, id == FB_OCTUP); break;
    case FB_SEQ:                                         /* la CADENA: las filas como en un tracker */
        if (b->page == PG_CHAIN) go_home(b);
        else { open_view(b, PG_CHAIN); if (!chain_rows(b)) { b->s.crow[0] = b->s.cur; b->s.crep[0] = 1; } }
        break;
    default: return 0;
    }
    b->used_btn |= (uint16_t)(1u << FB_HOME | 1u << id);
    return 1;
}

static void touched(fg_box_t *b, int down)             /* cualquier botón o tecla */
{
    b->intro = 0; b->idle_ms = b->now;
    if (down && b->avisos >= 2u && !b->arm) { b->ov.until = 0; b->names_until = 0; b->big_until = 0; }   /* FIJOS: se quitan al tocar otra cosa */
}
void fg_box_button(fg_box_t *b, unsigned id, int down)
{
    if (id >= FB_NBTN) return;
    touched(b, down);
    if (!down) {
        if (!held(b, id)) return;
        b->down &= (uint16_t)~(1u << id);
        if ((LONG_BTNS >> id & 1u) && !(b->long_done >> id & 1u) && !(b->used_btn >> id & 1u) && b->now - b->press_ms[id] >= 300u) {
            b->used_btn |= (uint16_t)(1u << id); b->ov.until = 0;   /* (lo sostuvo y lo soltó antes de tiempo: nada) */
            if (b->now - b->press_ms[id] >= LONG_WARN && !b->wdown && !b->bdown && !held(b, FB_HOME)) { show_ov(b, "MANTÉN PARA", "CANCELADO", 0); b->ov.until = b->now + 900u; }
        }
        switch (id) {
        case FB_FX:                                      /* FX se abre al soltarlo, si no se usó para un efecto */
            if (!((b->used_btn | b->long_done) & (1u << FB_FX))) set_page(b, PG_FX);
            b->latch |= (uint16_t)(b->perf_held & b->perf);  /* soltar FX antes que la blanca: se queda puesto */
            break;
        case FB_HOME:
            if (b->nhome == 1) {
                if (b->s.chain_on) { b->s.chain_on = 0; send_chain(b, 0); }
                queue_pat(b, b->home_list[0]);
                mark(b);
            } else if (b->nhome > 1) {                   /* la cadena rápida: las blancas en orden quedan en las filas */
                for (unsigned r = 0; r < 16; r++) { b->s.crow[r] = r < b->nhome ? b->home_list[r] : 255; b->s.crep[r] = 1; }
                b->s.chain_on = 1; b->crow_cur = 0;
                send_chain(b, 1);
                mark(b);
            } else if (!(b->used_btn & (1u << FB_HOME))) {
                if (b->page == PG_PATS) go_home(b);
                else if (b->at_home) open_view(b, PG_PATS);
                else go_home(b);
            }
            break;
        case FB_SAVE:                                    /* en las RANURAS, SAVE solo (sin blanca): de regreso */
            if (!b->save_open && !(b->used_btn & (1u << FB_SAVE)) && b->page == PG_SLOTS) go_home(b);
            b->save_open = 0;
            break;
        case FB_REC:
            if (!((b->used_btn | b->long_done) & (1u << FB_REC))) {
                b->rec ^= 1u;
                if (b->rec) {                            /* REC abre TOCAR: las blancas son notas hasta que SEQ las regrese a pasos */
                    if (!b->playing) b->cursor = 0;
                    if (b->seqmode) { b->seqmode = 0; b->oct = 0; b->nhw = 0; }
                    if (keys_page(b) || b->page == PG_PASO) set_page(b, PG_EDIT);
                    show_ov(b, "REC", "TOCAR", -1);
                }
            }
            break;
        }
        b->used_btn &= (uint16_t)~(1u << id);
        b->long_done &= (uint16_t)~(1u << id);
        return;
    }
    b->down |= (uint16_t)(1u << id);
    b->press_ms[id] = b->now;
    b->long_done &= (uint16_t)~(1u << id);
    if (id != FB_HOME && held(b, FB_HOME) && home_combo(b, id)) return;
    int pg = page_of(id);
    if (pg >= 0) {
        uint8_t hs[16];
        unsigned nhs = locks_ok(b) ? held_steps(b, hs) : 0;
        if (nhs && b->page == pg && (pg == PG_EDIT || pg == PG_ENV)) {   /* pasos sostenidos + su página: sin locks */
            fg_track_t *tr = TRK(b);
            unsigned lo = pg == PG_EDIT ? 0 : 8, hi = pg == PG_EDIT ? 8 : 12;
            for (unsigned k = 0; k < nhs; k++) for (unsigned i = lo; i < hi; i++) tr->st[hs[k]].lk[i] = FG_NONE;
            b->used_w |= b->wdown;
            b->used_btn |= (uint16_t)(1u << id);
            show_ov(b, "LOCKS", "BORRADOS", 0); mark(b);
            return;
        }
        if (pg == PG_FX) return;                         /* (FX sostenido + blancas son los efectos: se abre al soltarlo) */
        if (pg == PG_ARP) {                              /* ARP: las blancas son notas */
            if (b->seqmode) { b->seqmode = 0; b->oct = 0; b->nhw = 0; }
        }
        set_page(b, (unsigned)pg);
        if (pg == PG_ARP && !is_synth(b->sel)) show_ov(b, TN[b->sel], "TOCAR", -1);
        return;
    }
    switch (id) {
    case FB_HOME: b->nhome = 0; b->saved_preset = 0; break;
    case FB_SAVE:                                        /* autoguarda y abre las RANURAS; otro toque, de regreso (al soltarlo) */
        b->save_open = b->page != PG_SLOTS;
        if (b->save_open) { open_view(b, PG_SLOTS); auto_save(b); }
        break;
    case FB_SEQ:                                         /* las blancas son pasos; otro toque, lo de cada paso */
        if (b->page == PG_PASO) set_page(b, PG_EDIT);
        else if (b->seqmode && !keys_page(b) && b->page != PG_ARP) set_page(b, PG_PASO);
        else {
            b->seqmode = 1; b->oct = 0;
            if (keys_page(b) || b->page == PG_ARP) set_page(b, PG_EDIT);
            show_ov(b, "SEQ", "PASOS", -1);
        }
        break;
    case FB_PLAY:
        b->playing ^= 1u;
        post(b, M_PLAY, 0, 0, 0, b->playing);
        break;
    case FB_OCTDN: case FB_OCTUP: {
        int d = id == FB_OCTDN ? -1 : 1;
        char v[24];
        if (b->seqmode) {
            int pages = (TRK(b)->len + 15) / 16;
            b->sp = (uint8_t)clampi(b->sp + d, 0, pages - 1);
            v[0] = 0; cati(v, b->sp * 16 + 1, sizeof v); scat(v, "–", sizeof v); cati(v, clampi(b->sp * 16 + 16, 1, TRK(b)->len), sizeof v);
            show_ov(b, "PASOS", v, b->sp * 256);
        } else {
            b->oct = (int8_t)clampi(b->oct + d, -2, 2);
            v[0] = 0; catsi(v, b->oct, sizeof v);
            show_ov(b, "OCTAVA", v, (b->oct + 2) * 64);
        }
        break; }
    }
}

/* ---- teclas ---- */
static void play_note(fg_box_t *b, unsigned i)
{
    unsigned t = b->sel;
    int lk;
    if (is_synth(t)) {
        unsigned sc = b->s.scale & 7u, n = SCALE_N[sc];
        int semi = SCALE_I[sc][i % n] + 12 * (int)(i / n) + 12 * b->oct;
        lk = clampi(64 + semi, 0, 127);
    } else lk = (int)(i * 8u + 4u);
    b->kt[i] = (uint8_t)t;
    b->arp_w &= (uint16_t)~(1u << i);
    if (is_synth(t) && ((b->s.arp_on >> t) & 1u)) { b->arp_w |= (uint16_t)(1u << i); post(b, M_ARPKEY, t, 128u + i, (unsigned)lk, 1); return; }   /* al arpegiador */
    if (is_synth(t) && b->s.arp[t][3] && b->hold_k[t - 4]) {   /* SOSTENER: una nota nueva (sin otra sostenida a mano) suelta las de antes */
        int other = 0;
        for (unsigned j = 0; j < 16u; j++) if (j != i && (b->wdown >> j & 1u) && b->kt[j] == t) other = 1;
        if (!other) hold_release(b, t);
    }
    post(b, M_TRIG, t, 110, (unsigned)lk, is_synth(t) ? (int32_t)(0x100u | (128u + i)) : 0);   /* el sinte suena mientras se sostiene */
    if (b->rec) {
        fg_track_t *tr = TRK(b);
        unsigned s;
        if (b->playing) s = b->pos[t] > 0 ? (unsigned)b->pos[t] : 0u;
        else { s = b->cursor % (tr->len ? tr->len : 1u); b->cursor = (uint8_t)((b->cursor + 1u) % (tr->len ? tr->len : 1u)); }
        tr->st[s].v = tr->st[s].v ? tr->st[s].v : 1u;
        tr->st[s].lk[0] = (uint8_t)lk;
        mark(b);
    }
}
static void toggle_mute(fg_box_t *b, unsigned t)
{
    uint8_t m = (uint8_t)((b->has_pend ? b->pend : b->mute) ^ (1u << t));
    if (b->s.muteq && b->playing) { b->pend = m; b->has_pend = 1; post(b, M_MUTE, 0, m, b->solo, 0); }
    else { b->mute = m; b->has_pend = 0; send_mutes(b, 1); }
    if (b->page != PG_ENV || held_b(b, BK_MUTE)) show_ov(b, TN[t], (m >> t) & 1u ? "SILENCIO" : "SUENA", (m >> t) & 1u ? 0 : 256);
}
static void toggle_solo(fg_box_t *b, unsigned t)
{
    b->solo ^= (uint8_t)(1u << t);
    send_mutes(b, 1);
    show_ov(b, TN[t], (b->solo >> t) & 1u ? "SOLO" : "SIN SOLO", (b->solo >> t) & 1u ? 256 : 0);
}

static void copy_pattern(fg_box_t *b, unsigned from, unsigned to)
{
    if (from == b->s.cur) kit_take(&b->s, &b->kit[from]);
    pause_audio(b);
    fg_copy(&b->Q.pat[to], &b->Q.pat[from], sizeof b->Q.pat[0]);
    fg_copy(b->s.eu[to], b->s.eu[from], sizeof b->s.eu[0]);
    fg_copy(b->s.hand[to], b->s.hand[from], sizeof b->s.hand[0]);
    b->s.has_hand[to] = b->s.has_hand[from];
    resume_audio(b);
    b->kit[to] = b->kit[from];                            /* (con su sonido) */
    b->kit_own |= (uint16_t)(1u << to);
    if (to == b->s.cur) { kit_put(&b->s, &b->kit[to]); kit_now(b); clear_acc(b); }
}

/* FX sostenido + blanca: el efecto suena mientras se sostiene la blanca; si FX se suelta antes, se queda puesto.
 * FX + una blanca que ya está puesta la quita */
static void perf_press(fg_box_t *b, unsigned i)
{
    uint16_t m = (uint16_t)(1u << i);
    b->used_btn |= 1u << FB_FX; b->used_w |= m;
    b->perf_held |= m; b->perf_last = (uint8_t)i;
    if (b->latch & m) { b->latch &= (uint16_t)~m; b->perf &= (uint16_t)~m; show_ov(b, "FX", PERF[i].name, 0); }
    else { b->perf |= m; show_ov(b, "FX", PERF[i].name, 256); }
    send_perf(b);
}
static void perf_release(fg_box_t *b, unsigned i)
{
    uint16_t m = (uint16_t)(1u << i);
    b->perf_held &= (uint16_t)~m;
    if (!(b->latch & m) && (b->perf & m)) { b->perf &= (uint16_t)~m; send_perf(b); }
}

/* lo que pide confirmar: el aviso se queda mientras la blanca siga abajo (y 4 s después de soltarla) */
enum { FBA_NONE, FBA_OPEN, FBA_SAVE, FBA_PASTE, FBA_DEL, FBA_PDEL, FBA_NEW };
static int armed(const fg_box_t *b, unsigned what, unsigned i) { return b->arm == what && b->arm_i == i; }
static void arm_ask(fg_box_t *b, unsigned what, unsigned i, const char *label, const char *value)
{
    show_ov(b, label, value, -1);
    b->arm = (uint8_t)what; b->arm_i = (uint8_t)i; b->arm_up = 0; b->arm_ms = b->now;
    b->ov.until = b->now + FBX_FIJO;                      /* (hasta que se suelte: luego 4 s) */
}
/* deshacer también lo que se hace en otro patrón (vaciar uno que no suena): su estado antes y después */
static void undo_commit(fg_box_t *b);
static void undo_commit_pat(fg_box_t *b, unsigned p)
{
    unsigned cur = b->s.cur;
    if (p == cur) { undo_commit(b); return; }
    uint8_t keep[8][8];                                   /* (las perillas de los motores de p: kit_put las pisa) */
    for (unsigned t = 0; t < 8; t++) fg_copy(keep[t], b->s.p[t][b->kit[p].model[t] % FBX_NM], 8);
    kit_take(&b->s, &b->kit[cur]);
    kit_put(&b->s, &b->kit[p]); b->s.cur = (uint8_t)p;
    undo_commit(b);
    b->s.cur = (uint8_t)cur; kit_put(&b->s, &b->kit[cur]);
    for (unsigned t = 0; t < 8; t++) if (b->kit[p].model[t] != b->kit[cur].model[t]) fg_copy(b->s.p[t][b->kit[p].model[t] % FBX_NM], keep[t], 8);
}
static void clear_pattern(fg_box_t *b, unsigned p);
static void empty_pattern(fg_box_t *b, unsigned p)       /* REC + blanca dos veces: vacío; HOME + OCT − lo regresa */
{
    if (b->u_dirty) undo_commit(b);
    undo_commit_pat(b, p);
    clear_pattern(b, p);
    undo_commit_pat(b, p);
    b->u_dirty = 0;
}

/* PATRONES: tocar = ese patrón (al terminar el que suena); REC + blanca, otra vez = vaciarlo; COPIAR / PEGAR + blanca */
static void pats_press(fg_box_t *b, unsigned i)
{
    char v[24], q[32];
    if (i >= FBX_NP) return;
    v[0] = 0; scpy(v, "PATRÓN ", sizeof v); cati(v, (int)i + 1, sizeof v);
    if (held(b, FB_REC)) {
        b->used_btn |= 1u << FB_REC;
        if (!armed(b, FBA_PDEL, i)) { scpy(q, "VACIAR ", sizeof q); scat(q, v, sizeof q); arm_ask(b, FBA_PDEL, i, q, "PRESIONA DE NUEVO"); return; }
        b->arm = 0;
        empty_pattern(b, i);
        return;
    }
    b->arm = 0;
    if (held_b(b, BK_COPY)) { b->copy_kind = 1; b->copy_idx = (int8_t)i; show_ov(b, "COPIADO", v, 0); return; }
    if (held_b(b, BK_PASTE)) {
        if (b->copy_kind != 1) { show_ov(b, "PEGAR", "COPIA UN PATRÓN", 0); return; }
        copy_pattern(b, (unsigned)b->copy_idx, i); show_ov(b, "PEGADO", v, 256); mark(b);
        return;
    }
    if (b->s.chain_on) { b->s.chain_on = 0; send_chain(b, 0); }
    queue_pat(b, i);
    mark(b);
}

/* RANURAS. SAVE sostenido + blanca: guarda ahí (encima, otra vez). REC sostenido + blanca, otra vez: la borra.
 * COPIAR / PEGAR + blanca: copia una ranura en otra. Tocar una llena, otra vez: la abre. Tocar una vacía no
 * escribe nada: solo dice cómo se guarda. Lo que escribe la flash, tocando, espera a que pares (fl_run) */
static void slot_name(char *v, unsigned cap, const char *pre, unsigned i, const char *post)
{
    scpy(v, pre, cap); scat(v, "RANURA ", cap); cati(v, (int)i + 1, cap); scat(v, post, cap);
}
static int fl_later(fg_box_t *b, unsigned what, unsigned i, unsigned src)
{
    char v[24];
    if (!b->playing) return 0;
    b->fl_pend = (uint8_t)what; b->fl_i = (uint8_t)i; b->fl_src = (uint8_t)src;
    slot_name(v, sizeof v, "", i, "");
    show_ov(b, v, what == FBA_DEL ? "SE BORRARÁ AL PARAR" : "SE GUARDARÁ AL PARAR", -1);
    return 1;
}
static void slot_save(fg_box_t *b, unsigned i)
{
    char v[24];
    if (fl_later(b, FBA_SAVE, i, 0)) return;
    if (save_project(b, i)) return;
    b->proj_slot = (uint8_t)(i + 1u); b->pdirty = 0; b->dirty = 1; b->dirty_ms = b->now;   /* (el autoguardado recuerda la ranura) */
    slot_name(v, sizeof v, "", i, ""); show_ov(b, "GUARDADO EN", v, 256);
}
static void slot_delete(fg_box_t *b, unsigned i)
{
    char v[24];
    if (fl_later(b, FBA_DEL, i, 0)) return;
    if (!b->store_write || !px_take_buf(1) || b->store_write(i, pack_buf, 0)) { show_ov(b, "BORRAR", "NO SE PUDO", 0); return; }
    b->slots &= (uint16_t)~(1u << i);
    if (b->proj_slot == i + 1u) { b->proj_slot = 0; b->dirty = 1; b->dirty_ms = b->now; }
    slot_name(v, sizeof v, "", i, ""); show_ov(b, v, "BORRADA", 0);
}
static void slot_paste(fg_box_t *b, unsigned from, unsigned to)
{
    char v[24];
    uint32_t n = 0;
    if (fl_later(b, FBA_PASTE, to, from)) return;
    if (!b->store_write || !b->store_read || !px_take_buf(1) || b->store_read(from, pack_buf, sizeof pack_buf, &n) || !n ||
        b->store_write(to, pack_buf, n)) { show_ov(b, "PEGAR", "NO SE PUDO", 0); return; }
    b->slots |= (uint16_t)(1u << to);
    if (b->proj_slot == to + 1u) { b->proj_slot = 0; b->dirty = 1; b->dirty_ms = b->now; }   /* (ya no es este proyecto) */
    slot_name(v, sizeof v, "", to, ""); show_ov(b, "PEGADO EN", v, 256);
}
/* al parar: lo que se pidió tocando */
static void fl_run(fg_box_t *b)
{
    unsigned what = b->fl_pend;
    b->fl_pend = 0;
    if (what == FBA_SAVE) slot_save(b, b->fl_i);
    else if (what == FBA_DEL) slot_delete(b, b->fl_i);
    else if (what == FBA_PASTE) slot_paste(b, b->fl_src, b->fl_i);
}
/* SAVE: el autoguardado (tocando, al parar) y la ranura donde estás */
static void auto_save(fg_box_t *b)
{
    char v[24];
    if (b->proj_slot) slot_name(v, sizeof v, "", b->proj_slot - 1u, ""); else scpy(v, "SAVE + BLANCA GUARDA", sizeof v);
    if (b->playing) { show_ov(b, "AUTOGUARDADO AL PARAR", v, -1); return; }
    if (b->dirty && save_project(b, FBX_SLOTS)) return;
    show_ov(b, "AUTOGUARDADO", v, -1);
}
/* una ranura vacía, abierta: el proyecto de cero (lo de fábrica, sin patrones), que va a esa ranura con SAVE + su número.
 * Los sonidos TUYOS se quedan */
static void new_project(fg_box_t *b, unsigned slot)
{
    char v[24];
    pause_audio(b);
    song_defaults(b);
    for (unsigned t = 0; t < 8; t++) fg_seq_clear_track(&b->Q.pat[0].tr[t]);   /* de cero: sin el patrón de muestra */
    for (unsigned t = 0; t < 8; t++) for (unsigned m = 0; m < FBX_NM; m++) fg_copy(b->s.p[t][m], defp(t, m), 8);
    b->kit_own = 0;
    for (unsigned p = 0; p < FBX_NP; p++) kit_take(&b->s, &b->kit[p]);
    b->s.cur = 0; b->Q.nchain = 0;
    kit_put(&b->s, &b->kit[0]);
    push_all(b);
    b->a_cur = 0;
    resume_audio(b);
    clear_acc(b);
    mark(b);
    b->proj_slot = (uint8_t)(slot + 1u); b->pdirty = 1;   /* (no está escrito: SAVE + su número) */
    undo_reset(b);
    v[0] = 0; scpy(v, "RANURA ", sizeof v); cati(v, (int)slot + 1, sizeof v);
    show_ov(b, "PROYECTO NUEVO", v, 256);
}
static void slots_press(fg_box_t *b, unsigned i)
{
    char v[24], q[32];
    unsigned full = (b->slots >> i) & 1u;
    slot_name(v, sizeof v, "", i, "");
    if (held(b, FB_SAVE)) {
        b->used_btn |= 1u << FB_SAVE;
        if (full && !armed(b, FBA_SAVE, i)) { slot_name(q, sizeof q, "GUARDAR ENCIMA DE ", i, ""); arm_ask(b, FBA_SAVE, i, q, "PRESIONA DE NUEVO"); return; }
        b->arm = 0; slot_save(b, i);
        return;
    }
    if (held(b, FB_REC)) {
        b->used_btn |= 1u << FB_REC;
        if (!full) { b->arm = 0; show_ov(b, v, "VACÍA", -1); return; }
        if (!armed(b, FBA_DEL, i)) { slot_name(q, sizeof q, "BORRAR ", i, ""); arm_ask(b, FBA_DEL, i, q, "DE NUEVO PARA BORRAR"); return; }
        b->arm = 0; slot_delete(b, i);
        return;
    }
    if (held_b(b, BK_COPY)) {
        b->arm = 0;
        if (!full) { show_ov(b, v, "VACÍA", -1); return; }
        b->copy_kind = 4; b->copy_idx = (int8_t)i; show_ov(b, "COPIADO", v, 0);
        return;
    }
    if (held_b(b, BK_PASTE)) {
        if (b->copy_kind != 4) { b->arm = 0; show_ov(b, "PEGAR", "COPIA UNA RANURA", 0); return; }
        if ((unsigned)b->copy_idx == i) { b->arm = 0; show_ov(b, v, "ES LA COPIADA", -1); return; }
        if (full && !armed(b, FBA_PASTE, i)) { slot_name(q, sizeof q, "GUARDAR ENCIMA DE ", i, ""); arm_ask(b, FBA_PASTE, i, q, "PRESIONA DE NUEVO"); return; }
        b->arm = 0; slot_paste(b, (unsigned)b->copy_idx, i);
        return;
    }
    if (held(b, FB_HOME)) b->used_btn |= 1u << FB_HOME;  /* (HOME + blanca ya no guarda encima) */
    if (!full) {                                         /* vacía: dos veces, un proyecto de cero */
        if (armed(b, FBA_NEW, i)) { b->arm = 0; new_project(b, i); return; }
        if (b->pdirty) scpy(q, "CAMBIOS SIN GUARDAR", sizeof q); else slot_name(q, sizeof q, "", i, " VACÍA");
        arm_ask(b, FBA_NEW, i, q, "DE NUEVO PARA EMPEZAR");
        return;
    }
    if (armed(b, FBA_OPEN, i)) { b->arm = 0; load_project(b, i); return; }
    if (b->pdirty) scpy(q, "CAMBIOS SIN GUARDAR", sizeof q); else slot_name(q, sizeof q, "ABRIR ", i, "");
    arm_ask(b, FBA_OPEN, i, q, "PRESIONA DE NUEVO");
}

/* un paso: tocar lo prende o lo apaga. Con FILL se ve y se edita el patrón como suena en el fill: lo que se
 * prende ahí suena solo en el fill y lo que se apaga, solo fuera de él */
static void step_tap(fg_box_t *b, unsigned s)
{
    fg_step_t *st = &TRK(b)->st[s];
    int dbl = b->now - b->tap_step[s] < 320u;
    b->tap_step[s] = b->now;
    if (fill_on(b)) {
        if (!st->v) { st->v = 1; st->c = FG_COND_FILL; }
        else if (st->c == FG_COND_NOFILL) st->c = 0;
        else if (st->c == FG_COND_FILL) { st->v = 0; st->c = 0; }
        else st->c = FG_COND_NOFILL;
        b->just_on = 255;
    } else if (st->v && st->c == FG_COND_FILL) { st->c = 0; b->just_on = (uint8_t)s; }   /* (sin FILL se ve apagado: ahora suena siempre) */
    else if (dbl && st->v == 0) st->v = 2;
    else if (dbl && st->v == 1 && b->just_on == s) st->v = 2;
    else if (st->v) { st->v = 0; if (st->c == FG_COND_NOFILL) st->c = 0; b->just_on = 255; }
    else { st->v = 1; b->just_on = (uint8_t)s; }
    mark(b);
}

static void white_press(fg_box_t *b, unsigned i)
{
    b->wdown |= (uint16_t)(1u << i);
    char v[24];
    if (held(b, FB_FX)) { perf_press(b, i); return; }
    if (b->page == PG_SLOTS) { slots_press(b, i); return; }
    if (held(b, FB_HOME)) {                              /* HOME + blancas: ese patrón; varias en orden, la cadena */
        b->used_btn |= 1u << FB_HOME;
        if (i >= FBX_NP) { show_ov(b, "PATRÓN", "NO HAY", 0); return; }
        if (b->nhome < 16) b->home_list[b->nhome++] = (uint8_t)i;
        v[0] = 0;
        for (unsigned k = 0; k < b->nhome; k++) { if (k) scat(v, " › ", sizeof v); cati(v, b->home_list[k] + 1, sizeof v); }
        show_ov(b, b->nhome > 1 ? "CADENA" : "PATRÓN", v, (int)(i * 256u / 15u));
        return;
    }
    switch (b->page) {
    case PG_PATS: pats_press(b, i); return;
    case PG_CHAIN: b->crow_cur = (uint8_t)i; clear_acc(b); return;   /* en la CADENA: la fila */
    case PG_ENV: if (i < 8) { b->mix_armed |= (uint8_t)(1u << i); b->mix_t[i] = b->now; } return;
    }
    if (held_b(b, BK_COPY) || held_b(b, BK_PASTE)) {     /* COPIAR / PEGAR + blanca: un paso */
        fg_track_t *tr = TRK(b);
        unsigned s = b->sp * 16u + i;
        if (s >= tr->len) return;
        v[0] = 0; scpy(v, "PASO ", sizeof v); cati(v, (int)s + 1, sizeof v);
        if (held_b(b, BK_COPY)) { b->copy_kind = 2; b->copy_idx = (int8_t)s; b->copy_st = tr->st[s]; show_ov(b, "COPIADO", v, 0); }
        else if (b->copy_kind != 2) show_ov(b, "PEGAR", "COPIA UN PASO", 0);
        else { tr->st[s] = b->copy_st; show_ov(b, "PEGADO", v, 256); mark(b); }
        return;
    }
    if (!b->seqmode) { b->note_w |= (uint16_t)(1u << i); play_note(b, i); return; }
    if (b->nhw < 16) b->hw[b->nhw++] = (uint8_t)i;
    clear_acc(b);
}
static void white_release(fg_box_t *b, unsigned i)
{
    uint16_t m = (uint16_t)(1u << i);
    b->wdown &= (uint16_t)~m;
    if (b->arm && b->arm_i == i && !b->arm_up) { b->arm_up = 1; b->arm_ms = b->now; b->ov.until = b->now + 4000u; }
    if (b->perf_held & m) { perf_release(b, i); b->used_w &= (uint16_t)~m; return; }
    if (held(b, FB_FX)) { b->used_w &= (uint16_t)~m; return; }
    if (i < 8 && ((b->mix_armed >> i) & 1u)) {
        b->mix_armed &= (uint8_t)~(1u << i);
        if (!((b->used_w >> i) & 1u)) toggle_mute(b, i);
        b->used_w &= (uint16_t)~m;
        return;
    }
    int k = -1;
    for (unsigned j = 0; j < b->nhw; j++) if (b->hw[j] == i) { k = (int)j; break; }
    if (k >= 0) { for (unsigned j = (unsigned)k; j + 1 < b->nhw; j++) b->hw[j] = b->hw[j + 1]; b->nhw--; }
    if (b->note_w & m) {
        b->note_w &= (uint16_t)~m;
        unsigned t = b->kt[i];
        unsigned to_arp = (b->arp_w & m) != 0;           /* el fin va a donde fue la nota, aunque el ARP cambió con la tecla abajo */
        b->arp_w &= (uint16_t)~m;
        if (is_synth(t) && !to_arp && b->s.arp[t][3] && !((b->s.arp_on >> t) & 1u)) b->hold_k[t - 4] |= m;   /* SOSTENER: sigue sonando */
        else if (is_synth(t)) post(b, to_arp ? M_ARPKEY : M_NOTEOFF, t, 128u + i, 0, 0);
        b->used_w &= (uint16_t)~m;
        return;
    }
    if (k >= 0 && !((b->used_w >> i) & 1u) && b->seqmode && !keys_page(b) && !held(b, FB_HOME)) {
        unsigned s = b->sp * 16u + i;
        if (s < TRK(b)->len) step_tap(b, s);
    }
    b->used_w &= (uint16_t)~m;
}
/* negras: las 8 pistas; MUTE, COPIAR y PEGAR se sostienen y cambian lo que hacen las otras */
static void black_press(fg_box_t *b, unsigned i)
{
    b->bdown |= (uint16_t)(1u << i);
    if (i >= 8) return;
    if (held_b(b, BK_MUTE)) { toggle_mute(b, i); return; }
    if (held_b(b, BK_COPY)) { b->copy_kind = 3; b->copy_idx = (int8_t)i; b->copy_pat = b->s.cur; show_ov(b, "COPIADO", TN[i], 0); return; }
    if (held_b(b, BK_PASTE)) {
        if (b->copy_kind != 3) { show_ov(b, "PEGAR", "COPIA UNA PISTA", 0); return; }
        pause_audio(b);
        b->Q.pat[b->s.cur].tr[i] = b->Q.pat[b->copy_pat].tr[b->copy_idx];
        resume_audio(b);
        show_ov(b, "PEGADO", TN[i], 256); mark(b);
        return;
    }
    select_track(b, i);
    audition(b, -1);
}
static void black_release(fg_box_t *b, unsigned i) { b->bdown &= (uint16_t)~(1u << i); }

void fg_box_key(fg_box_t *b, unsigned k, int down)
{
    if (k >= FBX_KEYS) return;
    touched(b, down);
    if (down) b->used_btn |= (uint16_t)(b->down & LONG_BTNS);
    if (KEYW[k] >= 0) { if (down) white_press(b, (unsigned)KEYW[k]); else white_release(b, (unsigned)KEYW[k]); }
    else if (KEYB[k] >= 0) { if (down) black_press(b, (unsigned)KEYB[k]); else black_release(b, (unsigned)KEYB[k]); }
}

void fg_box_tick(fg_box_t *b, uint32_t now)
{
    b->now = now;
    if (b->arec) { b->arec = 0; mark(b); }
    if (b->arm && b->arm_up && now - b->arm_ms > 4000u) b->arm = 0;   /* lo que pedía confirmar caduca 4 s después de soltar */
    if (b->batt >= 500 && b->batt < BATT_LOW) { if (!b->batt_low_ms) b->batt_low_ms = now | 1u; }
    else if (b->batt >= BATT_LOW + 6 || b->batt < 500) b->batt_low_ms = 0;   /* (un poco arriba: que no parpadee en el borde) */
    int bl = batt_level(b);
    if (bl && (now - b->batt_ms > (bl == 2 ? 20000u : 60000u) || bl != b->batt_shown)) { b->batt_ms = now; b->batt_shown = (uint8_t)bl; }   /* el aviso: 4 s cada minuto (vacía: en cuanto se vacía y cada 20 s) */
    if (!bl) b->batt_shown = 0;
    long_press(b);
    /* ENV: mantener la blanca de la pista = solo */
    for (unsigned i = 0; i < 8; i++)
        if (((b->mix_armed >> i) & 1u) && !((b->used_w >> i) & 1u) && now - b->mix_t[i] >= 420u) {
            b->used_w |= (uint16_t)(1u << i);
            toggle_solo(b, i);
        }
    /* lo que el audio cambió */
    if (b->a_ext_play) { b->playing = b->a_ext_play == 1; b->a_ext_play = 0; }
    if (b->a_bpm && b->a_bpm != b->s.bpm && (b->s.reloj & 1u)) b->s.bpm = b->a_bpm;
    if (b->a_cur != b->s.cur && b->a_cur < FBX_NP) {     /* otro patrón: su sonido pasa a la canción (el audio ya lo tiene) */
        kit_take(&b->s, &b->kit[b->s.cur]);
        b->s.cur = b->a_cur;
        kit_put(&b->s, &b->kit[b->s.cur]);
        clear_acc(b);
    }
    b->queued = b->a_queued;
    b->chainpos = b->a_chainpos;
    if (b->a_mute != b->mute && b->has_pend && b->a_mute == b->pend) { b->mute = b->pend; b->has_pend = 0; }
    while (b->hq_r != b->hq_w) {
        const fbx_hit_t *h = &b->hq[b->hq_r];
        fg_vis_hit(&b->vis, h->t, h->m, h->vel, h->p, now);
        if (b->mirror && (uint8_t)(b->mh_w - b->mh_r) < 16u) b->mh[b->mh_w++ & 15u] = *h;
        b->hq_r = (uint16_t)((b->hq_r + 1u) % (sizeof b->hq / sizeof b->hq[0]));
    }
    for (unsigned t = 0; t < 8; t++) fg_vis_level(&b->vis, t, b->level[t]);
    if (!b->intro && !b->playing && now - b->idle_ms > 4000u && b->page != PG_SLOTS && b->page != PG_CHAIN && b->page != PG_PATS && b->page != PG_ENV) {
        if (now - b->rest_ms >= 2000u) {                 /* reposo: cada 2 s un golpe suave de una de tus pistas */
            uint8_t has[8]; unsigned n = 0;
            for (unsigned t = 0; t < 8; t++) { const fg_track_t *tr = &b->Q.pat[b->s.cur].tr[t]; for (unsigned k = 0; k < tr->len; k++) if (tr->st[k].v) { has[n++] = (uint8_t)t; break; } }
            unsigned t = n ? has[(now / 2000u) % n] : (now / 2000u) % 8u;
            b->rest_ms = now;
            fg_vis_hit(&b->vis, t, b->s.model[t], 46, P(b, t), now);
            fg_vis_level(&b->vis, t, 9000);
        }
    }
    if (tip_due && !b->intro && now - b->intro_t0 > 3200u) {   /* una vez (la primera vez que arranca la 0.10): los gestos nuevos */
        tip_due = 0;
        show_ov(b, "SAVE + 1 A 16 PARA GUARDAR", "REC + 1 A 16 PARA BORRAR", -1);
        b->ov.until = now + 6000u;
        b->tip_seen = 1; dev_dirty = 1;
    }
    if (b->intro) {                                      /* el arranque: un compás corto con los visuales de tus pistas */
        static const struct { uint16_t at; uint8_t t; } HIT[8] = {{420, 0}, {520, 2}, {640, 4}, {760, 0}, {860, 3}, {980, 6}, {1100, 0}, {1180, 5}};
        uint32_t it = now - b->intro_t0;
        while (b->intro_k < 8u && it >= HIT[b->intro_k].at) {
            unsigned t = HIT[b->intro_k++].t;
            fg_vis_hit(&b->vis, t, b->s.model[t], 110, P(b, t), now);
        }
        for (unsigned t = 0; t < 8; t++) fg_vis_level(&b->vis, t, 22000);
    }
}

void fg_box_midi_in(fg_box_t *b, uint8_t st, uint8_t d1, uint8_t d2)
{
    unsigned t = st & 0x0Fu, ty = st & 0xF0u;
    char lab[44], val[28];
    if (!(b->s.mnotes & 1u) || t > 7u) return;
    if (ty == 0x90u && d2) b->idle_ms = b->now;         /* (tocar por MIDI tampoco es reposo) */
    if (t >= 4 && (ty == 0x90u || ty == 0x80u)) {        /* el fin de nota va a donde fue la nota (al ARP o al sinte) */
        uint32_t *ma = &b->marp[t - 4][(d1 >> 5) & 3u], bit = 1u << (d1 & 31u);
        unsigned on = ty == 0x90u && d2;
        if (on) { if ((b->s.arp_on >> t) & 1u) *ma |= bit; else *ma &= ~bit; }
        if ((on && ((b->s.arp_on >> t) & 1u)) || (!on && (*ma & bit))) {   /* al arpegiador */
            if (!on) *ma &= ~bit;
            post(b, M_ARPKEY, t, d1 & 127u, (unsigned)clampi(64 + (int)d1 - 60, 0, 127), on);
            return;
        }
    }
    if (ty == 0x90u && d2) {                             /* sinte: suena mientras se sostiene; do 60 = su NOTA */
        post(b, M_TRIG, t, d2, t >= 4 ? (unsigned)clampi(64 + (int)d1 - 60, 0, 127) : FG_NONE, t >= 4 ? (int32_t)(0x100u | (d1 & 127u)) : 0);
        return;
    }
    if (ty == 0x80u || ty == 0x90u) { if (t >= 4) post(b, M_NOTEOFF, t, d1 & 127u, 0, 0); return; }
    if (ty == 0xC0u) {                                   /* program change: el patrón, al terminar el que suena */
        if (d1 >= FBX_NP) return;
        if (b->s.chain_on) { b->s.chain_on = 0; send_chain(b, 0); }
        queue_pat(b, d1);
        scpy(val, "PATRÓN ", sizeof val); cati(val, d1 + 1, sizeof val);
        show_ov(b, "MIDI", val, d1 * 256 / (FBX_NP - 1)); mark(b);
        return;
    }
    if (ty != 0xB0u) return;
    int mx = d1 == 7 ? 0 : d1 == 10 ? 1 : d1 == 12 ? 2 : d1 == 91 ? 3 : -1;
    scpy(lab, TN[t], sizeof lab); scat(lab, " · ", sizeof lab);
    if (d1 >= 16 && d1 <= 23) {                          /* las 8 perillas del motor de la pista */
        unsigned i = d1 - 16u, m = b->s.model[t];
        b->s.p[t][m][i] = d2; send_param(b, t, m, i);
        if (i == 7) scat(lab, "NIVEL", sizeof lab); else scat(lab, PL(b, t, i), sizeof lab);
        if (i == 7) { val[0] = 0; cati(val, d2, sizeof val); } else fmt_param(b, t, i, d2, 0, val, sizeof val);
    } else if (mx >= 0) {
        b->s.mix[t][mx] = d2; post(b, M_MIX, t, (unsigned)mx, 0, d2);
        scat(lab, MIXL[mx], sizeof lab);
        fmt_mix((unsigned)mx, d2, val, sizeof val);
    } else return;
    if (t == b->sel) clear_acc(b);
    show_ov(b, lab, val, d2 * 2);
    mark(b);
}

/* ---- espejo: F0 7D 46 47 tipo … F7 (7 bits). 1 golpe: pista modelo fuerza p0..p7. 2 estado: vista, tempo (2),
 * pista, patrón, en cola, patrones con pasos (3), mutes (2), solos (2), al compás (2), hay (1), efectos (3),
 * niveles (8), mezcla (32) ---- */
unsigned fg_box_mirror(fg_box_t *b, uint8_t *o, int state)
{
    unsigned n = 0;
    o[n++] = 0xF0; o[n++] = 0x7D; o[n++] = 0x46; o[n++] = 0x47;
    if (b->mh_r != b->mh_w) {
        const fbx_hit_t *h = &b->mh[b->mh_r++ & 15u];
        o[n++] = 1; o[n++] = h->t & 7u; o[n++] = h->m & 127u; o[n++] = h->vel & 127u;
        for (unsigned i = 0; i < 8; i++) o[n++] = h->p[i] & 127u;
    } else if (state) {
        const fg_vis_ui_t *u = &b->vui;
        o[n++] = 2; o[n++] = u->view & 127u; o[n++] = (uint8_t)(u->bpm >> 7); o[n++] = u->bpm & 127u;
        o[n++] = u->sel & 127u; o[n++] = u->cur & 127u; o[n++] = u->queued == 255 ? 127u : u->queued & 127u;
        o[n++] = (uint8_t)(u->used >> 14); o[n++] = (u->used >> 7) & 127u; o[n++] = u->used & 127u;
        o[n++] = (uint8_t)(u->mute >> 7); o[n++] = u->mute & 127u; o[n++] = (uint8_t)(u->solo >> 7); o[n++] = u->solo & 127u;
        o[n++] = (uint8_t)(u->pend >> 7); o[n++] = u->pend & 127u; o[n++] = u->has_pend & 1u;
        o[n++] = (uint8_t)(u->perf >> 14) & 127u; o[n++] = (u->perf >> 7) & 127u; o[n++] = u->perf & 127u;
        for (unsigned t = 0; t < 8; t++) { int32_t l = b->level[t] >> 8; o[n++] = (uint8_t)(l > 127 ? 127 : l < 0 ? 0 : l); }
        for (unsigned t = 0; t < 8; t++) for (unsigned i = 0; i < 4; i++) o[n++] = u->mix[t][i] & 127u;
        for (unsigned t = 0; t < 8; t++) { int s = b->pos[t]; o[n++] = (uint8_t)(b->a_playing && s >= 0 && s < 127 ? s : 127); }   /* 0.9: el paso de cada pista */
        o[n++] = b->a_playing ? 1u : 0u;
    } else return 0;
    o[n++] = 0xF7;
    return n;
}

/* ---- luces: prendida = sí, apagada = no; lo único que se mueve es la cabeza del secuenciador ---- */
void fg_box_leds(fg_box_t *b, uint32_t *btn, uint32_t *keys)
{
    const fg_track_t *tr = TRK(b);
    unsigned t = b->sel;
    int pos = b->pos[t];
    uint8_t want = b->has_pend ? b->pend : b->mute;
    uint32_t w = 0, bk = 0, bt = 0;
    int blink = (b->now >> 7) & 1u;
    for (unsigned i = 0; i < 16; i++) {
        unsigned s = b->sp * 16u + i, on = 0;
        if (held(b, FB_FX)) on = (b->perf >> i) & 1u;
        else if (held(b, FB_HOME) && b->page != PG_SLOTS) {
            on = i == b->s.cur || i == b->queued;
            for (unsigned k = 0; k < b->nhome; k++) if (b->home_list[k] == i) on = 1;
            if (b->s.chain_on) for (unsigned r = 0; r < 16; r++) if (b->s.crow[r] == i) on = 1;
        } else switch (b->page) {
        case PG_PATS:                                    /* los patrones con pasos; el que suena parpadea, el de la cola rápido */
            on = i < FBX_NP && pat_used(b, i);
            if (b->arm == FBA_PDEL && b->arm_i == i) on = (b->now >> 6) & 1u;
            else if (i == b->s.cur && blink) on = !on;
            else if (i == b->queued && i != b->s.cur && ((b->now >> 6) & 1u)) on = !on;
            break;
        case PG_SLOTS: on = (b->slots >> i) & 1u; if (b->arm && b->arm_i == i) on = (b->now >> 6) & 1u; break;   /* (lo que pide confirmar: rápido) */
        case PG_CHAIN:                                   /* las filas con patrón; la que suena parpadea */
            on = b->s.crow[i] < FBX_NP;
            if ((int)i == fg_box_chain_row(b) && blink) on = !on;
            break;
        case PG_ENV: if (i < 8) on = !(((want >> i) & 1u) || (b->solo && !((b->solo >> i) & 1u))); break;
        default:
            if (!b->seqmode) {
                if (is_synth(t)) on = i % SCALE_N[b->s.scale & 7u] == 0;
                else on = i == P(b, t)[0] / 8u;          /* percusión: la altura de su TONO */
                if ((b->wdown >> i) & 1u) on = 1;
            } else if (b->page == PG_PASO && !b->nhw) {  /* PASO: los pasos que tienen algo de lo suyo */
                const fg_step_t *st = &tr->st[s];
                on = s < tr->len && (st->c || st->p != 100 || st->r != 1 || st->u);
            } else {                                     /* con FILL, como suena en el fill */
                const fg_step_t *st = &tr->st[s];
                on = s < tr->len && st->v && (fill_on(b) ? st->c != FG_COND_NOFILL : st->c != FG_COND_FILL);
                if (b->playing && (int)s == pos) on = !on;
            }
        }
        if (on) w |= 1u << i;
    }
    for (unsigned i = 0; i < 11; i++) {
        unsigned on;
        if (i < 8) on = held_b(b, BK_MUTE) ? !((want >> i) & 1u) : i == t;
        else on = held_b(b, i);
        if (on) bk |= 1u << i;
    }
    for (unsigned id = 0; id < FB_NBTN; id++) {
        int pg = page_of(id), on = 0;
        if (pg >= 0) on = b->page == pg;
        else if (id == FB_HOME) on = b->page == PG_PATS || b->page == PG_CHAIN;
        else if (id == FB_SAVE) on = b->page == PG_SLOTS;
        else if (id == FB_SEQ) on = b->seqmode;
        else if (id == FB_PLAY) on = b->playing;
        else if (id == FB_REC) on = b->rec;
        if (on) bt |= 1u << id;
    }
    uint32_t km = 0;
    for (unsigned k = 0; k < FBX_KEYS; k++) {
        if (KEYW[k] >= 0 && ((w >> KEYW[k]) & 1u)) km |= 1u << k;
        if (KEYB[k] >= 0 && ((bk >> KEYB[k]) & 1u)) km |= 1u << k;
    }
    if (b->keyled == 2u) km = (1u << FBX_KEYS) - 1u;      /* GLO TECLAS: todas prendidas */
    *btn = bt; *keys = km;
}

/* GLO TECLAS: las teclas que no están prendidas, a media luz (todas, o solo las de 1/5/9/13 para ver los cuatro tiempos) */
uint32_t fg_box_keys_half(const fg_box_t *b, uint32_t keys)
{
    uint32_t h = 0;
    if (b->keyled == 0u || b->keyled == 2u) return 0;
    for (unsigned k = 0; k < FBX_KEYS; k++) {
        if ((keys >> k) & 1u) continue;
        if (b->keyled == 3u && !(KEYW[k] >= 0 && (KEYW[k] & 3) == 0)) continue;
        h |= 1u << k;
    }
    return h;
}

uint32_t fg_box_leds_half(const fg_box_t *b)
{
    uint32_t h = 0;
    for (unsigned id = 0; id < FB_NBTN; id++) { int pg = page_of(id); if (pg >= 0 && b->page != pg) h |= 1u << id; }
    return h;
}

/* ------------------------------------------------------------- guardado --- */
/* v4 -> v5 (0.8): de 11 sintes quedaron 8; PLIEGUE, FASE ROTA, MUELLE y ACORDE pasan a SH (con su NOTA y su NIVEL) */
static const uint8_t SYN_V4[11] = {FGY_SH, FGY_ACIDO, FGY_SH, FGY_SH, FGY_FM, FGY_SH, FGY_CUERDAS, FGY_TEXTURA, FGY_DRON, FGY_DUB, FGY_RESONADOR};
static int syn_v4_kept(unsigned om) { return om == 1u || (om >= 4u && om != 5u); }   /* los que siguen siendo el mismo motor */
static void remap_synths_v4(fg_box_t *b, unsigned ver)
{
    fbx_song_t *s = &b->s;
    for (unsigned t = 4; t < 8; t++) {
        uint8_t p[FBX_NM][8], e[FBX_NM][8];
        uint16_t he = 0;
        unsigned om = s->model[t] < 11u ? s->model[t] : 0u;
        for (unsigned m = 0; m < FBX_NM; m++) fg_copy(p[m], defp(t, m), 8);
        fg_zero(e, sizeof e);
        for (unsigned o = 0; o < 11u; o++) if (syn_v4_kept(o) && (o < 7u || ver == 4u)) {   /* (antes de v4, 7..10 no traían perillas: de fábrica) */
            unsigned m = SYN_V4[o];
            fg_copy(p[m], s->p[t][o], 8); fg_copy(e[m], s->edited[t][o], 8);
            if ((s->has_edited[t] >> o) & 1u) he |= (uint16_t)(1u << m);
        }
        if (!syn_v4_kept(om)) { p[FGY_SH][0] = s->p[t][om][0]; p[FGY_SH][7] = s->p[t][om][7]; }
        fg_copy(s->p[t], p, sizeof p); fg_copy(s->edited[t], e, sizeof e);
        s->has_edited[t] = he; s->model[t] = SYN_V4[om];
    }
}
/* un sonido guardado de antes de la 0.8: el de un motor que ya no está no tiene arreglo (0 = descartarlo) */
static int remap_upre_v4(fbx_upre_t *u)
{
    if (u->key < 4u) return 1;
    if (u->m >= 11u || !syn_v4_kept(u->m)) return 0;
    u->m = SYN_V4[u->m];
    return 1;
}
/* v3 (0.6): la canción con 10 motores de sinte (NUBE, VIENTO, ÓRGANO en 7..9) */
typedef struct {
    uint8_t model[8], p[8][10][8], mix[8][4], fx[8], lfo[8][4], azar[8];
    uint8_t bpm, swing, scale, muteq, cur;
    int8_t transp;
    uint8_t eu[16][8][2], has_hand[16], hand[16][8][32], edited[8][10][8];
    uint16_t has_edited[8];
    uint8_t crow[16], crep[16], chain_on, mclk_in, mclk_out, mnotes, mix2[8][4], scl2[8][4], lfo2[8][4], arp[8][4], arp_on;
} fbx_song_v3_t;

/* v1 -> v2: el TONO del bombo bajó de rango (BARRIDO 20–97 Hz, MEMBRANA 22–120 Hz): el mismo tono, otro número */
static uint8_t kick_tone_v1(unsigned m, unsigned v)
{
    if (v == FG_NONE) return FG_NONE;
    unsigned r = m ? (v * 8172u + 237200u) / 10000u : (v * 7877u + 274800u) / 10000u;
    return (uint8_t)(r > 127u ? 127u : r);
}
/* v6 -> v7 (0.9): RELOJ en un solo ajuste; MUESTRA pasa a SAMPLE (sus valores, sus locks y su automatización si
 * es el motor de la pista, su versión EDITADA y sus sonidos); METAL, PERC y los sintes estrenan SAMPLE de fábrica */
static void migrate_v6(fg_box_t *b)
{
    fbx_song_t *s = &b->s;
    if (s->reloj <= 1u) s->reloj = (uint8_t)(s->reloj | (s->rsv_clk ? 2u : 0u));   /* (arriba de 1: la de fábrica, la v1 no los traía) */
    s->rsv_clk = 0;
    for (unsigned t = 0; t < 2u; t++) {
        uint8_t o[8], e[8];
        fg_copy(o, s->p[t][DSAMPLE], 8); muestra_to_sample(t, o, s->p[t][DSAMPLE]);
        if (s->has_edited[t] >> DSAMPLE & 1u) { fg_copy(e, s->edited[t][DSAMPLE], 8); muestra_to_sample(t, e, s->edited[t][DSAMPLE]); }
        if (s->model[t] != DSAMPLE) continue;
        for (unsigned p = 0; p < FBX_NP; p++)
            for (unsigned i = 0; i < FG_SEQ_NS; i++) {
                fg_step_t *st = &b->Q.pat[p].tr[t].st[i];
                muestra_locks(t, o, st->lk);
                for (unsigned a = 0; a < 4u; a += 2u) {
                    unsigned oi = st->au[a], ni = muestra_idx(oi);
                    if (oi >= 8u) continue;                        /* (FG_NONE o una de la mezcla) */
                    uint8_t l[8];
                    for (unsigned j = 0; j < 8u; j++) l[j] = FG_NONE;
                    l[oi] = st->au[a + 1u];
                    muestra_locks(t, o, l);
                    if (ni < 8u) { st->au[a] = (uint8_t)ni; st->au[a + 1u] = l[ni]; } else st->au[a] = st->au[a + 1u] = FG_NONE;
                }
            }
    }
    for (unsigned t = 2; t < 8u; t++) {
        unsigned m = is_synth(t) ? FGY_SAMPLE : DSAMPLE;
        fg_copy(s->p[t][m], defp(t, m), 8);
        s->has_edited[t] &= (uint16_t)~(1u << m);
    }
    for (unsigned k = 0; k < b->nupre; k++)
        if (b->upre[k].key < 2u && b->upre[k].m == DSAMPLE) { uint8_t o[8]; fg_copy(o, b->upre[k].p, 8); muestra_to_sample(b->upre[k].key, o, b->upre[k].p); }
}
static void migrate_v1(fg_box_t *b)
{
    fbx_song_t *s = &b->s;
    for (unsigned m = 0; m < 2; m++) {
        s->p[0][m][0] = kick_tone_v1(m, s->p[0][m][0]);
        s->edited[0][m][0] = kick_tone_v1(m, s->edited[0][m][0]);
    }
    for (unsigned k = 0; k < b->nupre; k++) if (b->upre[k].key == 0) b->upre[k].p[0] = kick_tone_v1(b->upre[k].m & 1u, b->upre[k].p[0]);
    for (unsigned p = 0; p < FBX_NP; p++)
        for (unsigned i = 0; i < FG_SEQ_NS; i++) {
            fg_step_t *st = &b->Q.pat[p].tr[0].st[i];
            st->lk[0] = kick_tone_v1(s->model[0] & 1u, st->lk[0]);
            if (FG_AU_GET(st, 0) != FG_NONE) au_set(st, 0, kick_tone_v1(s->model[0] & 1u, FG_AU_GET(st, 0)));
        }
}

/* v1 y v2 guardaban la canción tal cual estaba en memoria (6 motores, np patrones, la cadena vieja): se lee campo
 * por campo a la de ahora; lo que no traían queda como en una canción nueva. Devuelve los bytes leídos */
static uint32_t read_old_song(fg_box_t *b, const uint8_t *q0, unsigned ver, unsigned np)
{
    fbx_song_t *s = &b->s;
    const uint8_t *q = q0;
    uint8_t he[8], chain[32], nchain;
#define RD(d, l) do { fg_copy((d), q, (l)); q += (l); } while (0)
#define SKIP(l) (q += (l))
    RD(s->model, 8);
    for (unsigned t = 0; t < 8; t++) for (unsigned m = 0; m < 6; m++) RD(s->p[t][m], 8);
    RD(s->mix, 32); RD(s->fx, 8); RD(s->lfo, 32); RD(s->azar, 8);
    RD(&s->bpm, 1); RD(&s->swing, 1); RD(&s->scale, 1); RD(&s->muteq, 1); RD(&s->cur, 1); RD(&s->transp, 1);
    for (unsigned p = 0; p < np; p++) { if (p < FBX_NP) RD(s->eu[p], 16); else SKIP(16); }
    for (unsigned p = 0; p < np; p++) { if (p < FBX_NP) RD(&s->has_hand[p], 1); else SKIP(1); }
    for (unsigned p = 0; p < np; p++) { if (p < FBX_NP) RD(s->hand[p], 256); else SKIP(256); }
    for (unsigned t = 0; t < 8; t++) for (unsigned m = 0; m < 6; m++) RD(s->edited[t][m], 8);
    RD(he, 8);
    for (unsigned t = 0; t < 8; t++) s->has_edited[t] = he[t];
    RD(chain, 32); RD(&nchain, 1);
    if (ver >= 2) { RD(s->crow, 16); RD(s->crep, 16); RD(&s->chain_on, 1); RD(&s->reloj, 1); RD(&s->rsv_clk, 1); RD(&s->mnotes, 1); }
    else if (nchain > 1 && nchain <= 32) {                  /* v1: la cadena vieja queda en las filas */
        for (unsigned r = 0; r < nchain && r < 16u; r++) s->crow[r] = chain[r] < FBX_NP ? chain[r] : 255;
        s->chain_on = 1;
    }
#undef RD
#undef SKIP
    return (uint32_t)(q - q0);
}
static uint32_t old_song_size(unsigned ver, unsigned np) { return 8 + 384 + 32 + 8 + 32 + 8 + 6 + np * (16 + 1 + 256) + 384 + 8 + 33 + (ver >= 2 ? 36 : 0); }

static int step_default(const fg_step_t *s)
{
    if (s->v || s->c || s->p != 100 || s->r != 1 || s->u) return 0;
    for (int i = 0; i < 12; i++) if (s->lk[i] != FG_NONE) return 0;
    if (s->au[0] != FG_NONE || s->au[2] != FG_NONE) return 0;
    return 1;
}
/* v3: cada paso con algo trae su índice, qué campos trae y solo esos (un paso con solo golpe son 3 bytes, no 26).
 * v6: antes, un byte dice si siguen las máscaras de golpes y de acentos (4 bytes cada una) con los pasos que solo
 * tienen eso: una pista con 32 golpes ocupa 11 bytes y no 98. */
enum { SF_V = 1, SF_C = 2, SF_P = 4, SF_R = 8, SF_U = 16, SF_LK = 32, SF_AU = 64 };
static uint32_t enc_track(const fg_track_t *tr, uint8_t *buf, uint32_t cap)
{
    uint32_t n = 0;
#define PUT1(x) do { if (n >= cap) return 0; buf[n++] = (uint8_t)(x); } while (0)
    PUT1(tr->len); PUT1(tr->spd);
    uint32_t mk[2] = {0, 0};
    for (unsigned s = 0; s < FG_SEQ_NS; s++) {
        const fg_step_t *st = &tr->st[s];
        if (st->v >= 1u && st->v <= 2u) { fg_step_t o = *st; o.v = 0; if (step_default(&o)) mk[st->v - 1u] |= 1u << s; }
    }
    PUT1((mk[0] ? 1u : 0u) | (mk[1] ? 2u : 0u));
    for (unsigned k = 0; k < 2; k++) if (mk[k]) { PUT1(mk[k]); PUT1(mk[k] >> 8); PUT1(mk[k] >> 16); PUT1(mk[k] >> 24); }
    for (unsigned s = 0; s < FG_SEQ_NS; s++) {
        const fg_step_t *st = &tr->st[s];
        if (step_default(st) || ((mk[0] | mk[1]) >> s & 1u)) continue;
        unsigned lk = 0, au = 0, f;
        for (unsigned i = 0; i < 12; i++) if (st->lk[i] != FG_NONE) lk |= 1u << i;
        for (unsigned i = 0; i < 8; i++) if (FG_AU_GET(st, i) != FG_NONE) au |= 1u << i;
        f = (st->v ? SF_V : 0) | (st->c ? SF_C : 0) | (st->p != 100 ? SF_P : 0) | (st->r != 1 ? SF_R : 0) | (st->u ? SF_U : 0) | (lk ? SF_LK : 0) | (au ? SF_AU : 0);
        PUT1(s); PUT1(f);
        if (f & SF_V) PUT1(st->v);
        if (f & SF_C) PUT1(st->c);
        if (f & SF_P) PUT1(st->p);
        if (f & SF_R) PUT1(st->r);
        if (f & SF_U) PUT1(st->u);
        if (lk) { PUT1(lk); PUT1(lk >> 8); for (unsigned i = 0; i < 12; i++) if ((lk >> i) & 1u) PUT1(st->lk[i]); }
        if (au) { PUT1(au); for (unsigned i = 0; i < 8; i++) if ((au >> i) & 1u) PUT1(FG_AU_GET(st, i)); }
    }
    PUT1(0xFF);
#undef PUT1
    return n;
}
/* una pista v3 (v6: con máscaras) desde buf[*n]; avanza *n. 0 = bien */
static int dec_track(fg_track_t *tr, const uint8_t *buf, uint32_t len, uint32_t *np, unsigned ver)
{
    uint32_t n = *np;
#define G1(x) do { if (n >= len) return -1; (x) = buf[n++]; } while (0)
    fg_seq_clear_track(tr);
    if (n + 2u > len) return -1;
    tr->len = buf[n] >= 1 && buf[n] <= 32 ? buf[n] : 16; tr->spd = buf[n + 1] <= 2 ? buf[n + 1] : 1; n += 2;
    if (ver >= 6u) {
        unsigned has; G1(has);
        for (unsigned k = 0; k < 2; k++) {
            if (!((has >> k) & 1u)) continue;
            if (n + 4u > len) return -1;
            uint32_t m = buf[n] | (uint32_t)buf[n + 1] << 8 | (uint32_t)buf[n + 2] << 16 | (uint32_t)buf[n + 3] << 24; n += 4;
            for (unsigned s = 0; s < FG_SEQ_NS; s++) if ((m >> s) & 1u) tr->st[s].v = (uint8_t)(k + 1u);
        }
    }
    for (;;) {
        unsigned si, f;
        G1(si);
        if (si == 0xFF) break;
        if (si >= FG_SEQ_NS) return -1;
        fg_step_t *st = &tr->st[si];
        G1(f);
        unsigned x;                                       /* (cada campo, revisado: el paso está empacado en bits) */
        if (f & SF_V) { G1(x); st->v = x <= 2u ? x : 1u; }
        if (f & SF_C) { G1(x); st->c = x <= FG_COND_NOFILL ? x : 0u; }
        if (f & SF_P) { G1(x); st->p = x <= 100u ? x : 100u; }
        if (f & SF_R) { G1(x); st->r = (int8_t)(x >= 1u && x <= 4u ? x : 1u); }
        if (f & SF_U) { G1(x); int u = (int8_t)(uint8_t)x; st->u = (int8_t)(u < -8 ? -8 : u > 7 ? 7 : u); }
        if (f & SF_LK) { unsigned lo, hi; G1(lo); G1(hi); unsigned lk = lo | hi << 8; for (unsigned i = 0; i < 12; i++) if ((lk >> i) & 1u) G1(st->lk[i]); }
        if (f & SF_AU) { unsigned au, v; G1(au); for (unsigned i = 0; i < 8; i++) if ((au >> i) & 1u) { G1(v); au_set(st, i, v); } }
    }
#undef G1
    *np = n;
    return 0;
}
/* v8: el sonido de cada patrón contra el anterior (el primero, contra el de la canción): 0 igual, 1 un mapa de los
 * bytes que cambian y esos bytes, 2 entero. 16 patrones con el mismo sonido son 16 bytes */
#define KIT_SZ ((unsigned)sizeof(fbx_kit_t))
static uint32_t kit_enc(const fbx_kit_t *ref, const fbx_kit_t *k, uint8_t *o, uint32_t cap)
{
    const uint8_t *a = (const uint8_t *)ref, *c = (const uint8_t *)k;
    unsigned nd = 0, nb = (KIT_SZ + 7u) / 8u;
    for (unsigned i = 0; i < KIT_SZ; i++) nd += a[i] != c[i];
    if (!nd) { if (cap < 1u) return 0; o[0] = 0; return 1; }
    if (nb + nd >= KIT_SZ) { if (cap < 1u + KIT_SZ) return 0; o[0] = 2; fg_copy(o + 1, c, KIT_SZ); return 1u + KIT_SZ; }
    if (cap < 1u + nb + nd) return 0;
    uint32_t n = 1u + nb;
    o[0] = 1; fg_zero(o + 1, nb);
    for (unsigned i = 0; i < KIT_SZ; i++) if (a[i] != c[i]) { o[1 + i / 8u] |= (uint8_t)(1u << (i % 8u)); o[n++] = c[i]; }
    return n;
}
static int kit_dec(fbx_kit_t *k, const fbx_kit_t *ref, const uint8_t *buf, uint32_t len, uint32_t *np)
{
    uint32_t n = *np;
    unsigned nb = (KIT_SZ + 7u) / 8u;
    if (n >= len) return -1;
    unsigned mode = buf[n++];
    *k = *ref;
    uint8_t *c = (uint8_t *)k;
    if (mode == 2u) { if (n + KIT_SZ > len) return -1; fg_copy(c, buf + n, KIT_SZ); n += KIT_SZ; }
    else if (mode == 1u) {
        if (n + nb > len) return -1;
        const uint8_t *m = buf + n; n += nb;
        for (unsigned i = 0; i < KIT_SZ; i++) if ((m[i / 8u] >> (i % 8u)) & 1u) { if (n >= len) return -1; c[i] = buf[n++]; }
    } else if (mode) return -1;
    *np = n;
    return 0;
}
static void kit_sanitize(fbx_kit_t *k)
{
    static const uint8_t LFO_MA[4] = {6, 127, 127, 4}, ARP_MA[4] = {4, 5, 2, 1}, ARP2_MA[4] = {127, 3, 100, 3};
    uint8_t *c = (uint8_t *)k;
    for (unsigned i = 0; i < offsetof(fbx_kit_t, arp_on); i++) if (c[i] > 127u) c[i] = 127;   /* (arp_on es una máscara) */
    for (unsigned t = 0; t < 8; t++) {
        k->model[t] = (uint8_t)model_ok(t, k->model[t]);
        for (unsigned i = 0; i < 4; i++) {
            if (k->lfo[t][i] > LFO_MA[i]) k->lfo[t][i] = LFO_MA[i];
            if (k->lfo2[t][i] > LFO_MA[i]) k->lfo2[t][i] = LFO_MA[i];
            if (t < 4) { if (k->arp[t][i] > ARP_MA[i]) k->arp[t][i] = ARP_MA[i]; if (k->arp2[t][i] > ARP2_MA[i]) k->arp2[t][i] = ARP2_MA[i]; }
        }
    }
    k->arp_on &= 0xF0u;
}

uint32_t fg_box_pack(fg_box_t *b, uint8_t *buf, uint32_t cap)
{
    uint32_t n = 0;
#define PUT(p, len) do { if (n + (len) > cap) return 0; fg_copy(buf + n, (p), (len)); n += (len); } while (0)
    uint32_t hdr[2] = {PACK_MAGIC, PACK_VER | (uint32_t)FBX_NP << 8 | (uint32_t)sizeof(fbx_song_t) << 16};
    PUT(hdr, sizeof hdr);
    /* la canción sin hand[] (casi siempre ceros: 4 KB); después, solo las pistas con pasos a mano */
    PUT(&b->s, offsetof(fbx_song_t, hand));
    PUT(&b->s.edited, sizeof b->s - offsetof(fbx_song_t, edited));
    for (unsigned p = 0; p < FBX_NP; p++) for (unsigned t = 0; t < 8; t++) if ((b->s.has_hand[p] >> t) & 1u) PUT(b->s.hand[p][t], 32);
    PUT(&b->nupre, 1);
    PUT(b->upre, b->nupre * sizeof b->upre[0]);
    for (unsigned p = 0; p < FBX_NP; p++)
        for (unsigned t = 0; t < 8; t++) {
            uint32_t k = enc_track(&b->Q.pat[p].tr[t], buf + n, cap - n);
            if (!k) return 0;
            n += k;
        }
    kit_take(&b->s, &b->kit[b->s.cur]);
    { uint8_t own[2] = {(uint8_t)b->kit_own, (uint8_t)(b->kit_own >> 8)}; PUT(own, 2); }
    static fbx_kit_t ref FG_POOL;                         /* (se llena antes de usarse) */
    kit_take(&b->s, &ref);
    for (unsigned p = 0; p < FBX_NP; p++) {
        uint32_t k = kit_enc(&ref, &b->kit[p], buf + n, cap - n);
        if (!k) return 0;
        n += k; ref = b->kit[p];
    }
    if (n + 3u <= cap) { buf[n++] = 0xA5u; buf[n++] = b->proj_slot; buf[n++] = b->pdirty; }   /* (0.10: la ranura donde estás; si no cabe, no va) */
#undef PUT
    return n;
}
/* lo que se lee de la flash se acota: el CRC protege de la corrupción, no de un proyecto de otra versión */
static void lim(uint8_t *a, unsigned n, unsigned hi) { while (n--) { if (*a > hi) *a = (uint8_t)hi; a++; } }
static void song_sanitize(fbx_song_t *s)
{
    static const uint8_t LFO_MA[4] = {6, 127, 127, 4}, ARP_MA[4] = {4, 5, 2, 1}, ARP2_MA[4] = {127, 3, 100, 3};
    for (unsigned t = 0; t < 8; t++) {
        s->model[t] = (uint8_t)model_ok(t, s->model[t]);
        for (unsigned i = 0; i < 4; i++) {
            if (s->lfo[t][i] > LFO_MA[i]) s->lfo[t][i] = LFO_MA[i];
            if (s->lfo2[t][i] > LFO_MA[i]) s->lfo2[t][i] = LFO_MA[i];
            if (s->arp[t][i] > ARP_MA[i]) s->arp[t][i] = ARP_MA[i];
            if (s->arp2[t][i] > ARP2_MA[i]) s->arp2[t][i] = ARP2_MA[i];
        }
    }
    lim(&s->p[0][0][0], sizeof s->p, 127); lim(&s->edited[0][0][0], sizeof s->edited, 127);
    lim(&s->mix[0][0], sizeof s->mix, 127); lim(&s->mix2[0][0], sizeof s->mix2, 127); lim(&s->scl2[0][0], sizeof s->scl2, 127);
    lim(s->fx, sizeof s->fx, 127); lim(s->azar, sizeof s->azar, 127);
    s->arp_on &= 0xF0u;                                   /* (solo los sintes) */
    if (s->bpm < 40u || s->bpm > 250u) s->bpm = 120;
    lim(&s->swing, 1, 75); lim(&s->scale, 1, 7);
    if (s->transp < -12 || s->transp > 12) s->transp = 0;
    for (unsigned p = 0; p < FBX_NP; p++) for (unsigned t = 0; t < 8; t++) { lim(&s->eu[p][t][0], 1, 32); lim(&s->eu[p][t][1], 1, 31); }
    for (unsigned r = 0; r < 16; r++) {
        if (s->crow[r] >= FBX_NP) s->crow[r] = 255;
        if (!s->crep[r] || s->crep[r] > 16u) s->crep[r] = 1;
    }
}
static void song_defaults(fg_box_t *b);
/* la canción de la v4 a la v8 (11 motores por pista) a la de ahora. a: desde el principio hasta hand; z: desde edited
 * hasta el final (sin arp2 hasta la v7). Lo de en medio es igual en las dos */
static void song_from_v8(fbx_song_t *s, const uint8_t *a, const uint8_t *z, unsigned ver)
{
    fg_copy(s->model, a + offsetof(fbx_song_v8_t, model), 8);
    for (unsigned t = 0; t < 8; t++) for (unsigned m = 0; m < FBX_NM8; m++) {
        fg_copy(s->p[t][m], a + offsetof(fbx_song_v8_t, p) + (t * FBX_NM8 + m) * 8u, 8);
        fg_copy(s->edited[t][m], z + (t * FBX_NM8 + m) * 8u, 8);
    }
    fg_copy(&s->mix, a + offsetof(fbx_song_v8_t, mix), offsetof(fbx_song_v8_t, hand) - offsetof(fbx_song_v8_t, mix));
    uint32_t e = offsetof(fbx_song_v8_t, has_edited) - offsetof(fbx_song_v8_t, edited);
    uint32_t end = (ver >= 8u ? sizeof(fbx_song_v8_t) : FBX_SONG_V7) - offsetof(fbx_song_v8_t, edited);
    fg_copy(&s->has_edited, z + e, end - e);
}
int fg_box_unpack(fg_box_t *b, const uint8_t *buf, uint32_t len)
{
    uint32_t n = 0, hdr[2];
    if (len < sizeof hdr) return -1;
    fg_copy(hdr, buf, sizeof hdr); n = sizeof hdr;
    unsigned ver = hdr[1] & 0xFFu, np = (hdr[1] >> 8) & 0xFFu, ss = hdr[1] >> 16;
    if (hdr[0] != PACK_MAGIC || !np || np > 64u) return -2;
    if (ver == PACK_VER ? (ss != sizeof(fbx_song_t) || np != FBX_NP) : ver == 8u ? (ss != sizeof(fbx_song_v8_t) || np != FBX_NP) :
        ver == 7u || ver == 6u || ver == 5u || ver == 4u ? (ss != FBX_SONG_V7 || np != FBX_NP) :
        ver == 3u ? (ss != sizeof(fbx_song_v3_t) || np != 16u) : (ver < 1u || ver > 2u || ss != old_song_size(ver, np))) return -2;
    if (ver < 6u && n + ss + 1u > len) return -1;          /* (la v6 y la v7 se revisan por partes) */
    pause_audio(b);
    song_defaults(b);                                     /* (también vacía los patrones) */
    for (unsigned t = 0; t < 8; t++) for (unsigned m = 0; m < FBX_NM; m++) fg_copy(b->s.p[t][m], defp(t, m), 8);
    if (ver >= 6u) {                                      /* sin hand[]: va después (ss sigue siendo la canción entera) */
        uint32_t a = ver >= 9u ? offsetof(fbx_song_t, hand) : offsetof(fbx_song_v8_t, hand);
        uint32_t z = ver >= 9u ? sizeof b->s - offsetof(fbx_song_t, edited) : (ver >= 8u ? sizeof(fbx_song_v8_t) : FBX_SONG_V7) - offsetof(fbx_song_v8_t, edited);
        if (n + a + z + 1u > len) { resume_audio(b); return -1; }
        if (ver >= 9u) { fg_copy(&b->s, buf + n, a); fg_copy(&b->s.edited, buf + n + a, z); }
        else song_from_v8(&b->s, buf + n, buf + n + a, ver);
        fg_zero(b->s.hand, sizeof b->s.hand);
        n += a + z;
        for (unsigned p = 0; p < FBX_NP; p++) for (unsigned t = 0; t < 8; t++) if ((b->s.has_hand[p] >> t) & 1u) {
            if (n + 32u > len) { resume_audio(b); return -1; }
            fg_copy(b->s.hand[p][t], buf + n, 32); n += 32;
        }
        ss = 0;
    } else if (ver == 5u || ver == 4u) {
        song_from_v8(&b->s, buf + n, buf + n + offsetof(fbx_song_v8_t, edited), ver);
        fg_copy(b->s.hand, buf + n + offsetof(fbx_song_v8_t, hand), sizeof b->s.hand);
    }
    else if (ver == 3u) {                                 /* 0.6: los motores 7..9 cambiaron (sus perillas quedan de fábrica) */
        static fbx_song_v3_t o;
        fbx_song_t *s = &b->s;
        fg_copy(&o, buf + n, ss);
        fg_copy(s->model, o.model, 8);
        for (unsigned t = 0; t < 8; t++) for (unsigned m = 0; m < 7; m++) { fg_copy(s->p[t][m], o.p[t][m], 8); fg_copy(s->edited[t][m], o.edited[t][m], 8); }
        for (unsigned t = 0; t < 8; t++) s->has_edited[t] = o.has_edited[t] & 0x7Fu;
        fg_copy(s->mix, o.mix, 32); fg_copy(s->fx, o.fx, 8); fg_copy(s->lfo, o.lfo, 32); fg_copy(s->azar, o.azar, 8);
        s->bpm = o.bpm; s->swing = o.swing; s->scale = o.scale; s->muteq = o.muteq; s->cur = o.cur; s->transp = o.transp;
        fg_copy(s->eu, o.eu, sizeof o.eu); fg_copy(s->has_hand, o.has_hand, 16); fg_copy(s->hand, o.hand, sizeof o.hand);
        fg_copy(s->crow, o.crow, 16); fg_copy(s->crep, o.crep, 16);
        s->chain_on = o.chain_on; s->reloj = o.mclk_in; s->rsv_clk = o.mclk_out; s->mnotes = o.mnotes;
        fg_copy(s->mix2, o.mix2, 32); for (unsigned t = 0; t < 8; t++) s->mix2[t][1] = 0;   /* (RESO pasó a ser ANCHO) */
        fg_copy(s->scl2, o.scl2, 32); fg_copy(s->lfo2, o.lfo2, 32); fg_copy(s->arp, o.arp, 32); s->arp_on = o.arp_on;
    } else read_old_song(b, buf + n, ver, np);
    if (ver < 8u) for (unsigned t = 0; t < 8; t++) { static const uint8_t A2[4] = {64, 0, 100, 0}; fg_copy(b->s.arp2[t], A2, 4); }   /* (no la traían) */
    song_sanitize(&b->s);
    n += ss;
    uint8_t nu = buf[n++];
    if (nu > FBX_UPRE || n + nu * sizeof b->upre[0] > len) { resume_audio(b); return -1; }
    fg_copy(b->upre, buf + n, nu * sizeof b->upre[0]); n += nu * sizeof b->upre[0];
    b->nupre = nu;
#define NEED(k) do { if (n + (k) > len) { resume_audio(b); return -1; } } while (0)
    for (unsigned p = 0; p < np; p++)
        for (unsigned t = 0; t < 8; t++) {
            static fg_track_t dummy;                      /* (patrones de más: se leen y se tiran) */
            fg_track_t *tr = p < FBX_NP ? &b->Q.pat[p].tr[t] : &dummy;
            if (ver >= 3u) { if (dec_track(tr, buf, len, &n, ver)) { resume_audio(b); return -1; } continue; }
            fg_seq_clear_track(tr);
            NEED(2);
            tr->len = buf[n] >= 1 && buf[n] <= 32 ? buf[n] : 16; tr->spd = buf[n + 1] <= 2 ? buf[n + 1] : 1; n += 2;
            for (;;) {                                    /* v1, v2: el paso entero */
                NEED(1);
                uint8_t si = buf[n++];
                if (si == 0xFF) break;
                if (si >= FG_SEQ_NS) { resume_audio(b); return -1; }
                fg_step_v2_t o;                           /* (su automatización tenía las 8 perillas: quedan las 2 primeras) */
                NEED(sizeof o); fg_copy(&o, buf + n, sizeof o); n += sizeof o;
                fg_step_t *st = &tr->st[si];
                st->v = o.v; st->c = o.c; st->p = o.p; st->r = o.r; st->u = o.u; fg_copy(st->lk, o.lk, 12);
                for (unsigned i = 0; i < 8; i++) if (o.au[i] != FG_NONE) au_set(st, i, o.au[i]);
            }
        }
#undef NEED
    if (ver >= 8u) {                                      /* el sonido de cada patrón */
        if (n + 2u > len) { resume_audio(b); return -1; }
        b->kit_own = (uint16_t)(buf[n] | buf[n + 1] << 8); n += 2;
        static fbx_kit_t ref FG_POOL;                         /* (se llena antes de usarse) */
        kit_take(&b->s, &ref);
        for (unsigned p = 0; p < FBX_NP; p++) {
            if (kit_dec(&b->kit[p], &ref, buf, len, &n)) { resume_audio(b); return -1; }
            kit_sanitize(&b->kit[p]);
            ref = b->kit[p];
        }
    }
    if (ver == 1u) migrate_v1(b);
    if (ver < 5u) {
        remap_synths_v4(b, ver);
        unsigned k = 0;
        for (unsigned i = 0; i < b->nupre; i++) if (remap_upre_v4(&b->upre[i])) b->upre[k++] = b->upre[i];
        b->nupre = (uint8_t)k;
    }
    if (ver < 7u) migrate_v6(b);
    if (ver < 8u) {                                       /* hasta la 0.9 había un solo sonido: es el de todos los patrones */
        b->kit_own = 0;
        for (unsigned p = 0; p < FBX_NP; p++) { kit_take(&b->s, &b->kit[p]); if (pat_used(b, p)) b->kit_own |= (uint16_t)(1u << p); }
    }
    b->proj_slot = 0; b->pdirty = 0;
    if (ver >= 8u && n + 3u <= len && buf[n] == 0xA5u && buf[n + 1] <= FBX_SLOTS) { b->proj_slot = buf[n + 1]; b->pdirty = buf[n + 2] != 0; }
    ub_merge(b);
    if (b->s.cur >= FBX_NP) b->s.cur = 0;
    b->Q.nchain = 0;
    unsigned nc = chain_expand(b);
    if (nc == 1) b->s.cur = b->chain_buf[0];
    kit_put(&b->s, &b->kit[b->s.cur]);
    push_all(b);
    if (nc > 1) fg_seq_chain(&b->Q, b->chain_buf, nc);
    b->a_cur = b->s.cur;
    resume_audio(b);
    clear_acc(b);
    return 0;
}

/* 0 = guardado; si no, ya dijo por qué en la pantalla */
static int save_project(fg_box_t *b, unsigned slot)
{
    if (!b->store_write) { show_ov(b, "GUARDAR", "SIN MEMORIA", 0); return -1; }
    if (!px_take_buf(slot < FBX_SLOTS)) return -1;       /* (el autoguardado espera a que la app termine) */
    uint32_t n = fg_box_pack(b, pack_buf, slot < FBX_SLOTS ? FBX_PROJ_MAX : FBX_AUTO_MAX);
    if (!n) { show_ov(b, "BORRA PASOS O PATRONES", "NO CABE", 0); b->retry_ms = b->now + 30000u; return -1; }
    if (b->store_write(slot, pack_buf, n)) { show_ov(b, "GUARDAR", "FALLÓ", 0); b->retry_ms = b->now + 30000u; return -1; }
    if (slot < FBX_SLOTS) b->slots |= (uint16_t)(1u << slot);
    if (slot == FBX_SLOTS) b->dirty = 0;
    return 0;
}
static void load_project(fg_box_t *b, unsigned slot)
{
    uint32_t n = 0;
    char v[24];
    px_take_buf(1);
    if (!b->store_read || b->store_read(slot, pack_buf, sizeof pack_buf, &n) || fg_box_unpack(b, pack_buf, n)) { show_ov(b, "ABRIR", "NO SE PUDO", 0); return; }
    if (slot < FBX_SLOTS) { v[0] = 0; scpy(v, "RANURA ", sizeof v); cati(v, (int)slot + 1, sizeof v); show_ov(b, "ABIERTO", v, 256); }
    mark(b);
    if (slot < FBX_SLOTS) { b->proj_slot = (uint8_t)(slot + 1u); b->pdirty = 0; }
    undo_reset(b);
}

void fg_box_boot(fg_box_t *b)
{
    uint32_t n = 0;
    fg_usr_init(b->usr_io);
    if (b->store_has) for (unsigned i = 0; i < FBX_SLOTS; i++) if (b->store_has(i)) b->slots |= (uint16_t)(1u << i);
    dev_load(b);
    ub_load(b);
    if (b->store_read && !b->store_read(FBX_SLOTS, pack_buf, sizeof pack_buf, &n)) fg_box_unpack(b, pack_buf, n);
    b->dirty = 0;
    undo_reset(b);
    b->ov.until = 0;
    b->intro = 1; b->intro_t0 = b->now; b->intro_k = 0;
    b->idle_ms = b->now;
    tip_due = b->store_write && !b->tip_seen;
}

void fg_box_note(fg_box_t *b, const char *label, const char *value)   /* después del arranque, unos segundos */
{
    show_ov(b, label, value, 0);
    b->ov.until = b->now + 2800u + 4000u;
}

void fg_box_idle(fg_box_t *b)
{
    px_tick(b);                                          /* la app: avisos y traslados que se quedaron abiertos */
    if (b->fl_pend && !b->playing && !b->wdown && !b->down) fl_run(b);   /* lo que se pidió tocando: ya paró */
    /* deshacer: una ráfaga de cambios que lleva 0.7 s quieta queda como un estado */
    if (b->u_dirty && b->now - b->dirty_ms > 700u && !b->down && !b->wdown && !b->bdown) undo_commit(b);
    /* autoguardado: parado, con cambios, y 3 s sin tocar nada */
    /* (si una escritura falló, se espera retry_ms: reintentar en cada vuelta borraría la flash sin parar) */
    if ((int32_t)(b->now - b->retry_ms) < 0 || !b->store_write) return;
    if (b->dirty && !b->playing && b->now - b->dirty_ms > 3000u && !b->down && !b->wdown && !b->bdown && !batt_empty(b)) save_project(b, FBX_SLOTS);
    if (ub_dirty && !b->playing && !b->down && !b->wdown && !b->bdown) ub_flush(b);   /* un sonido guardado tocando: al parar */
    if (dev_dirty && !b->playing && !b->down && !b->wdown && !b->bdown && b->now - b->dirty_ms > 1000u) dev_flush(b);
}

#include "fg_box_proto.h"
