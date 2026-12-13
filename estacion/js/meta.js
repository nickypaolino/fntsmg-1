// What each knob does on each page (the same as target() and tfmt() in fg_box.c, with the PROTOCOLO v7
// numbering): name, range, where it lives in the project and how the value is read. The interface and the demo
// device use it, so both move the same bytes. With the device connected, META's names replace these.
import D from './meta-datos.js';
import { F, off, NS } from './proyecto.js';
import { PAG } from './proto.js';

export const esSinte = t => t >= 4;
export const SAMPLE_M = t => esSinte(t) ? 8 : 2;
/* rev. 2: TUNING is 0 (on synths, the note) and SAMPLE is 1; the 8th of p is LEVEL and the 8th of EDIT is RANDOM (azar[]) */
const SAMPLE_K = ['AFINACIÓN', 'SAMPLE', 'PUNTO INICIO', 'CAÍDA', 'FILTRO', 'DEGRADAR', 'MODO', 'AZAR'];
/* where each bank starts on the SAMPLE knob: KICKS 0–23, SNARES 24–47, TEXTURES 48–95, YOURS 96–127 */
export const LUGAR0 = [0, 24, 48, 96];
export const BANCOS = ['BOMBOS', 'SNARES', 'TEXTURAS', 'TUYOS'];
/* the bank of a place on the SAMPLE knob: it's what the knob says instead of "SAMPLE" */
export const bancoDe = v => BANCOS[LUGAR0.filter(l => l <= v).length - 1];
const NOTAS = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const FMR = ['×.5', '×1', '×1.41', '×2', '×2.76', '×3', '×3.5', '×5.19', '×7.13'];
const SHF = ['PLUCK', 'BAJO', 'LEAD', 'PAD'];
const DT = ['1/32', '1/16', '3/32', '1/8', '3/16', '1/4', '3/8', '1/2'];
const ARPM = ['ARRIBA', 'ABAJO', 'SUBE Y BAJA', 'AL AZAR', 'COMO TOCAS'], ARPV = ['1/32', '1/16', '1/8', '1/4', '1/16 TRESILLO', '1/8 TRESILLO'];
const RELOJ = ['NO', 'ENTRA', 'SALE', 'ENTRA Y SALE'], NOTASCC = ['NO', 'ENTRAN', 'SALEN', 'LAS DOS'], IDIOMAS = ['ESPAÑOL', 'ENGLISH', 'PORTUGUÊS'];
const cl = (v, a, b) => v < a ? a : v > b ? b : v;
const sg = v => (v > 0 ? '+' : v < 0 ? '−' : '') + Math.abs(v);

/* what the device answers with META: here it starts with the local table and is overwritten by what arrives */
export const meta = {
  pistas: [...D.pistas],
  modelos: D.modelos.map(l => [...l]),             /* by place (the model index); the ones that were removed, empty */
  orden: D.orden.map(l => [...l]),                 /* the order in which ENGINE walks through them (PROTOCOLO 6.2, v9) */
  condiciones: [...D.condiciones], escalas: [...D.escalas], formas: [...D.formas], performance: [...D.performance],
  samples: D.samples.map((l, b) => l.map((nombre, i) => ({ lugar: LUGAR0[b] + i, nombre }))).concat([[]]),   /* per bank: {place, name} */
  perillasDe: {},                                  /* 't,m' -> 8 names, from META type 2 */
  rangosDe: {},                                    /* 't,m' -> 8 [minimum, maximum] */
};
export function perillasMotor(t, m) {
  const k = meta.perillasDe[t + ',' + m];
  if (k) return k;
  if (m === SAMPLE_M(t)) return SAMPLE_K;
  const l = D.perillas[t]?.[m];
  return l ? [...l, 'AZAR'] : SAMPLE_K;
}
export function presets(t, m) {
  if (m === SAMPLE_M(t)) return [];
  return (esSinte(t) ? D.presetsSinte[m] : D.presetsPerc[t][m]) || [];
}
/* the engines that can be chosen, in the device's order: [place, name] */
export const motoresEnOrden = t => meta.orden[t].filter(m => meta.modelos[t][m]).map(m => [m, meta.modelos[t][m]]);
/* rev. 8: CLAP, STRINGS and TEXTURE were removed; the device replaces each one with its replacement (PROTOCOLO 6.2, v9) */
export const reemplazo = (t, m) => t === 1 && m === 1 ? 4 : esSinte(t) && (m === 3 || m === 4) ? 11 : m;
export const todosLosSamples = () => meta.samples.flat();
/* the sample of a place; if it's empty, the nearest one below (like the device), otherwise above */
export function sampleEn(v) { const l = todosLosSamples().sort((a, b) => a.lugar - b.lugar); return [...l].reverse().find(x => x.lugar <= v) || l[0] || null; }
export function rangoMotor(t, m, i) { const r = meta.rangosDe[t + ',' + m]?.[i]; if (r) return r; return m === SAMPLE_M(t) && i === 0 && !esSinte(t) ? [40, 88] : [0, 127]; }

export function nota(v) { const m = 24 + (v * 61 >> 7); return NOTAS[m % 12] + (Math.floor(m / 12) - 1); }
/* the value of an engine knob, as the screen writes it (rel: a NOTE lock, 64 = unmoved) */
export function fmtMotor(t, m, i, v, rel = false) {
  if (i === 7) return String(v);                  /* LEVEL (a lock of the 8th); EDIT's RANDOM has its own text */
  if (m === SAMPLE_M(t)) {
    if (i === 0) return esSinte(t) ? (rel ? (v === 64 ? '0 ST' : sg(v - 64) + ' ST') : nota(v)) : (v === 64 ? '0 ST' : sg(v - 64) + ' ST');
    if (i === 1) { const x = sampleEn(v); return x ? x.nombre : 'NO HAY'; }
    if (i === 2) return (v * 100 >> 7) + '%';
    if (i === 3 && v >= 120) return 'COMPLETO';
    if (i === 4) return v >= 63 && v <= 65 ? 'ABIERTO' : (v < 64 ? 'GRAVES ' + (64 - v) : 'AGUDOS ' + (v - 64));
    if (i === 5) return v ? String(v) : 'CERO';
    if (i === 6) return v <= 42 ? 'GOLPE' : v <= 85 ? 'LAZO' : 'REVERSA';
    return String(v);
  }
  if (esSinte(t)) {
    if (i === 0) return rel ? (v === 64 ? '0 ST' : sg(v - 64) + ' ST') : nota(v);
    if (m === 2 && i === 1) return FMR[v * 9 >> 7];
    if (m === 0 && i === 6) return SHF[v * 4 >> 7];
  }
  if (t === 3 && m === 0 && i === 1) return v < 60 ? 'CAE' : v > 68 ? 'SUBE' : 'QUIETA';
  return String(v);
}
const fmtMix = (t, i, v) => {
  if (i === 1) return v < 60 ? 'IZQ ' + (64 - v) : v > 68 ? 'DER ' + (v - 64) : 'CENTRO';
  if (i === 4) return v === 64 ? 'ABIERTO' : (v < 64 ? 'GRAVES ' + (64 - v) : 'AGUDOS ' + (v - 64));
  if (i > 4) return i === 7 && t === 0 ? '(MANDA)' : v ? String(v) : 'CERO';
  return String(v);
};
const fmtFx = (i, v) => i === 0 ? DT[v * 8 >> 7] : i === 5 ? (v < 61 ? 'GRAVE ' + (64 - v) : v > 67 ? 'AGUDO ' + (v - 64) : 'ABIERTO') : String(v);
const hz = v => (0.05 * 2 ** (v * 9 / 127)).toFixed(2) + ' HZ';

/* current track of the pattern that's playing */
const trk = (pr, t) => pr.pats[pr.song[F.cur] % 16][t];
const byte = (o, mi = 0, ma = 127, fmt = String) => ({ min: mi, max: ma, get: pr => pr.song[o], set: (pr, v) => { pr.song[o] = v; }, fmt });
const sbyte = (o, mi, ma, fmt) => ({ min: mi, max: ma, get: pr => { const v = pr.song[o]; return v > 127 ? v - 256 : v; }, set: (pr, v) => { pr.song[o] = v & 255; }, fmt });

/* knob k (0..3) of page pag, subpage sub, with track t chosen; k = 4 ENGINE (model), 5 PRESET */
export function objetivo(t, pag, sub, k, ajustes = { idioma: 0 }) {
  let g = null;
  const S = s => s;
  switch (pag) {
    case PAG.EDIT: {
      if (k === 4) return { nombre: 'MODELO', min: 0, max: meta.modelos[t].length - 1, get: pr => pr.song[F.model + t], set: (pr, v) => { pr.song[F.model + t] = v; }, fmt: v => meta.modelos[t][v] || '–' };
      if (k === 5) return { nombre: 'PRESET', min: 0, max: 127, accion: true, get: () => 0, set: (pr, v) => { const m = pr.song[F.model + t], l = presets(t, m)[v]; if (l) l.p.forEach((x, i) => pr.song[off.p(t, m, i)] = x); }, fmt: v => '' + v };
      const i = sub * 4 + k;
      if (i === 7) return { nombre: 'AZAR', ...byte(F.azar + t), fmt: v => v ? String(v) : 'CERO' };
      g = { nombre: null, i, min: 0, max: 127, rangoDe: pr => rangoMotor(t, pr.song[F.model + t], i),
        get: pr => pr.song[off.p(t, pr.song[F.model + t], i)], set: (pr, v) => { pr.song[off.p(t, pr.song[F.model + t], i)] = v; } };
      g.nombreDe = pr => { const m = pr.song[F.model + t], n = perillasMotor(t, m)[i]; return m === SAMPLE_M(t) && i === 1 && (n === 'SAMPLE' || BANCOS.includes(n)) ? bancoDe(g.get(pr)) : n; };
      g.fmtDe = pr => v => fmtMotor(t, pr.song[F.model + t], i, v);
      return g;
    }
    case PAG.ENV: {
      const L = sub ? ['FILTRO', 'ANCHO', 'SATURACIÓN', 'SIDECHAIN'] : D.mezcla;
      return { nombre: L[k], ...byte(sub ? off.mix2(t, k) : off.mix(t, k)), fmt: v => fmtMix(t, sub * 4 + k, v) };
    }
    case PAG.FX: { const i = D.fxPagina[sub & 1][k]; return { nombre: D.fx[i], global: true, ...byte(F.fx + i), fmt: v => fmtFx(i, v) }; }
    case PAG.SCL:
      if (sub) {
        const L = ['DESPLAZAR', 'TRANSPONER', 'HUMANIZAR', 'DENSIDAD'], MI = [-64, 40, 0, 0], MA = [64, 88, 127, 127];
        if (k === 0) return { nombre: L[0], min: MI[0], max: MA[0], accion: true, get: () => 0,
          set: (pr, v) => { const tr = trk(pr, t), n = tr.len, a = tr.st.slice(0, n); for (let s = 0; s < n; s++) tr.st[((s + v) % n + n) % n] = a[s]; }, fmt: () => '← GIRA →' };
        return { nombre: L[k], min: MI[k], max: MA[k], ...{ get: pr => pr.song[off.scl2(t, k)], set: (pr, v) => { pr.song[off.scl2(t, k)] = v; } },
          fmt: k === 1 ? v => v === 64 ? 'CERO' : sg(v - 64) + (esSinte(t) ? ' ST' : '') : k === 2 ? v => v ? String(v) : 'CERO' : v => v >= 127 ? 'TODOS' : (v * 100 / 127 | 0) + '%' };
      } else {
        const L = ['PASOS', 'VELOCIDAD', 'EUCLÍDEO', 'GIRAR'];
        if (k === 0) return { nombre: L[0], min: 1, max: NS, get: pr => trk(pr, t).len, set: (pr, v) => { trk(pr, t).len = v; }, fmt: v => v + ' PASOS' };
        if (k === 1) return { nombre: L[1], min: 0, max: 2, get: pr => trk(pr, t).spd, set: (pr, v) => { trk(pr, t).spd = v; }, fmt: v => ['½', '1', '2'][v] + '×' };
        const cur = pr => pr.song[F.cur] % 16;
        return { nombre: L[k], min: 0, max: k === 2 ? 32 : 31, get: pr => pr.song[off.eu(cur(pr), t, k - 2)], set: (pr, v) => { pr.song[off.eu(cur(pr), t, k - 2)] = v; euclides(pr, t); },
          fmt: k === 2 ? v => v ? v + ' DE ?' : 'A MANO' : v => '+' + v, fmtDe: k === 2 ? pr => v => v ? v + ' DE ' + trk(pr, t).len : 'A MANO' : undefined };
      }
    case PAG.LFO: {
      const MA = [6, 127, 127, 4], o = sub ? off.lfo2(t, k) : off.lfo(t, k);
      const L = ['DESTINO', 'VELOCIDAD', 'PROFUNDIDAD', 'FORMA'].map(x => sub ? x + ' 2' : x);
      g = { nombre: L[k], ...byte(o, 0, MA[k]) };
      if (k === 0) { g.fmtDe = pr => v => perillasMotor(t, pr.song[F.model + t])[v]; g.fmt = String; }
      else g.fmt = k === 1 ? hz : k === 3 ? v => D.formas[cl(v, 0, 4)] : String;
      return g;
    }
    case PAG.GLO:
      if (!sub) {
        if (k === 0) return { nombre: 'TEMPO', global: true, ...byte(F.bpm, 60, 200), fmt: v => v + ' BPM' };
        if (k === 1) return { nombre: 'SWING', global: true, ...byte(F.swing, 0, 75), fmt: v => v + '%' };
        if (k === 2) return { nombre: 'NOTA BASE', global: true, ...sbyte(F.transp, -12, 12), fmt: v => sg(v) + ' ST' };
        return { nombre: 'ESCALA', global: true, ...byte(F.scale, 0, 7), fmt: v => D.escalas[cl(v, 0, 7)] };
      }
      if (k === 0) return { nombre: 'MUTES', global: true, ...byte(F.muteq, 0, 1), fmt: v => v ? 'AL COMPÁS' : 'AL INSTANTE' };
      if (k === 1) return { nombre: 'RELOJ', global: true, ...byte(F.reloj, 0, 3), fmt: v => RELOJ[cl(v, 0, 3)] };
      if (k === 2) return { nombre: 'IDIOMA', global: true, ajuste: true, min: 0, max: 2, get: () => ajustes.idioma, set: (pr, v) => { ajustes.idioma = v; }, fmt: v => IDIOMAS[v] };
      return { nombre: 'MIDI', global: true, ...byte(F.mnotes, 0, 3), fmt: v => NOTASCC[cl(v, 0, 3)] };
    case PAG.CADENA: {
      const r = t;
      if (k === 0) return { nombre: 'PATRÓN', global: true, min: 0, max: 16, get: pr => { const v = pr.song[F.crow + r]; return v === 255 ? 0 : v + 1; }, set: (pr, v) => { pr.song[F.crow + r] = v ? v - 1 : 255; }, fmt: v => v ? 'PATRÓN ' + v : '– VACÍA' };
      if (k === 1) return { nombre: 'VECES', global: true, ...byte(F.crep + r, 1, 16), fmt: v => '×' + v };
      if (k === 3) return { nombre: 'CADENA', global: true, ...byte(F.chain_on, 0, 1), fmt: v => v ? 'SÍ' : 'NO' };
      return null;
    }
    case PAG.ARP: {
      if (!esSinte(t)) return null;
      if (sub) {                                   /* 0.10: GATE, REPEAT, PROBABILITY, ACCENT (arp2) */
        const MA = [127, 3, 100, 3], L = ['DURACIÓN', 'REPETIR', '% AZAR', 'ACENTO'];
        return { nombre: L[k], ...byte(off.arp2(t, k), 0, MA[k]),
          fmt: k === 0 ? v => (v === 64 ? 100 : 12 + (v * 176 / 127 | 0)) + '%' : k === 1 ? v => '×' + (v + 1) : k === 2 ? v => v + '%' : v => v ? 'CADA ' + (v + 1) : 'NO' };
      }
      if (k === 0) {
        /* in 0.10 MODE 0 is OFF (the arpeggiator off) and 1..5 the modes; in the project they stay arp[t][0] 0..4 and the arp_on bit */
        const v8 = pr => pr.ver >= 8;
        return { nombre: 'MODO', min: 0, max: 5, rangoDe: pr => v8(pr) ? [0, 5] : [0, 4],
          get: pr => v8(pr) ? (pr.song[F.arp_on] >> t & 1 ? pr.song[off.arp(t, 0)] + 1 : 0) : pr.song[off.arp(t, 0)],
          set: (pr, v) => { if (!v8(pr)) { pr.song[off.arp(t, 0)] = v; return; } if (v) { pr.song[off.arp(t, 0)] = v - 1; pr.song[F.arp_on] |= 1 << t; } else pr.song[F.arp_on] &= ~(1 << t); },
          fmtDe: pr => v => v8(pr) ? (v ? ARPM[v - 1] : 'NO') : ARPM[v], fmt: v => ARPM[v] };
      }
      const MA = [4, 5, 2, 1], L = ['MODO', 'RITMO', 'OCTAVAS', 'SOSTENER'];
      return { nombre: L[k], ...byte(off.arp(t, k), 0, MA[k]), fmt: k === 1 ? v => ARPV[v] : k === 2 ? v => (v + 1) + (v ? ' OCTAVAS' : ' OCTAVA') : v => v ? 'SÍ' : 'NO' };
    }
  }
  return S(g);
}
/* a knob's names and texts already resolved against the project */
export function resolver(g, pr) {
  if (!g) return null;
  const r = g.rangoDe?.(pr);
  return { ...g, nombre: g.nombreDe ? g.nombreDe(pr) : g.nombre, fmt: g.fmtDe ? g.fmtDe(pr) : g.fmt, ...(r ? { min: r[0], max: r[1] } : {}) };
}

/* EUCLIDEAN > 0: the steps are distributed by Bjorklund (like the device: the locks of the remaining steps are respected) */
export function euclides(pr, t) {
  const p = pr.song[F.cur] % 16, n = pr.song[off.eu(p, t, 0)], rot = pr.song[off.eu(p, t, 1)], tr = pr.pats[p][t];
  if (!n) return;
  const L = tr.len;
  const k = Math.min(n, L);
  for (let i = 0; i < L; i++) { const s = tr.st[(i + rot) % L]; s.v = (i * k) % L < k ? (s.v || 1) : 0; }
}

/* what each step lock stores: 0..7 engine knobs, 8..11 mix */
export function nombreLock(pr, t, i) { return i === 7 ? 'NIVEL' : i < 8 ? perillasMotor(t, pr.song[F.model + t])[i] : D.mezcla[i - 8]; }
export function fmtLock(pr, t, i, v) { return i < 8 ? fmtMotor(t, pr.song[F.model + t], i, v, esSinte(t) && i === 0) : fmtMix(t, i - 8, v); }
export function baseLock(pr, t, i) { return i < 8 ? (esSinte(t) && i === 0 ? 64 : pr.song[off.p(t, pr.song[F.model + t], i)]) : pr.song[off.mix(t, i - 8)]; }

export const D_ = D;
