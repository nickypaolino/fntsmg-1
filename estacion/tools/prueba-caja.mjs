// The Station's client against the real fg_box (the firmware's C, through tools/puente.c), without a device.
// Usage: estacion/tools/puente.sh  (builds the bridge and runs this)   or   node prueba-caja.mjs <bridge>
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
import { Cliente, OBJ, PAG } from '../js/proto.js';
import { unpack, pack, registro, pasoVacio, unpackPista, F } from '../js/proyecto.js';
import { codificar } from '../js/adpcm.js';
import { Esc } from '../js/proto.js';
import D from '../js/meta-datos.js';

const bin = process.argv[2];
if (!bin) { console.error('the bridge is missing'); process.exit(2); }
const p = spawn(bin, [], { stdio: ['pipe', 'pipe', 'inherit'] });
const tr = { onMensaje: () => {}, enviar: b => p.stdin.write(Buffer.from(b).toString('hex') + '\n') };
createInterface({ input: p.stdout }).on('line', l => { if (l !== '--' && l) tr.onMensaje(Uint8Array.from(Buffer.from(l, 'hex'))); });
const c = new Cliente(tr);
let n = 0;
const ok = (x, m) => { assert.ok(x, m); n++; console.log('  ok:', m); };

const info = await c.info();
ok(info.protocolo === 1 && info.formato === 9 && info.tamRanura === 8180 && info.trozo === 512, `INFO ${info.version}, slot ${info.tamRanura}, YOURS ${info.zona}`);
const pistas = await c.meta(0); ok(pistas.length === 8, 'META pistas: ' + pistas.join(' · '));
const mod = await c.meta(1, 0); ok(mod.includes('SAMPLE'), 'META models of the kick: ' + mod.join(' · '));
{ const cj = await c.meta(1, 1), sy = await c.meta(1, 4);
  ok(cj.length === 5 && cj[1] === '' && sy.length === 16 && sy[3] === '' && sy[4] === '', 'META models by place: ' + cj.join(' · ') + ' / ' + sy.filter(Boolean).length + ' synths'); }
ok((await c.meta(5, 2)).length === 0, 'TEXTURES empty');
{ const m4 = await c.perilla(4, PAG.EDIT, 0, 4, 3), m1 = await c.perilla(1, PAG.EDIT, 0, 4, 1);
  ok(m4 === 11 && m1 === 4, `ALGO with a place that was removed: STRINGS → ${m4}, CLAP → ${m1}`);
  const pn = await c.meta(2, 4, PAG.EDIT, 0); ok(pn.map(x => x.nombre).join() === D.perillas[4][11].slice(0, 4).join(), 'knobs of TABLE as in the Estación table: ' + pn.map(x => x.nombre).join(' · '));
  await c.perilla(4, PAG.EDIT, 0, 4, 0); await c.perilla(1, PAG.EDIT, 0, 4, 0); }
const per = await c.meta(2, 4, PAG.EDIT, 0); ok(per.length === 4 && per[0].nombre, 'META knobs of synth A: ' + per.map(x => `${x.nombre}[${x.min}..${x.max}]`).join(' '));
ok(typeof await c.meta(3, 0, PAG.GLO, 0, 0, 120) === 'string', 'META value');
const pre = await c.meta(4, 4, 0); ok(pre.length > 3, `META presets (${pre.length}): ${pre.slice(0, 4).join(' · ')}…`);
const smp = await c.meta(5, 0); ok(smp.length && typeof smp[0].lugar === 'number', `META samples KICKS: ${smp.length}, first ${smp[0].lugar} ${smp[0].nombre}`);
ok((await c.meta(6, 1)).length === 8, 'META scales');
ok((await c.meta(6, 3, 4)).length >= 1, 'META LFO targets with track');
ok((await c.perilla(0, PAG.ENV, 0, 0, 999)) === 127, 'PERILLA clamps');
ok((await c.perillas(0, PAG.ENV, 0)).length === 4, 'PERILLAS');

/* the real project: read it, open it with proyecto.js and have it come back identical */
const b = await c.leerObjeto(OBJ.PROYECTO, 0);
const pr = unpack(b);
ok(pack(pr).every((v, i) => v === b[i]) && pack(pr).length === b.length, `real project (${b.length} B) round trip byte by byte`);
/* two transfers requested at once (re-reading the project while Sound reads the bank): one waits for the other, without BUSY */
const [d1, d2] = await Promise.all([c.leerObjeto(OBJ.PROYECTO, 0), c.leerObjeto(OBJ.BANCO, 0)]);
ok(d1.length === b.length && d2[0] === 0x83, 'two transfers at once: queued, without OCUPADO');
/* the person turns a knob on the device: a CHANGE (not our own) arrives with bit 0 */
let cam = null; const offc = c.onAviso((cmd, d, propio) => { if (cmd === 0x12 && !propio) cam = d; });
await c.escucha(2); p.stdin.write('k 3 4\n'); await new Promise(r => setTimeout(r, 400)); offc();
ok(cam && cam.que & 1 && cam.contador > 0, `CAMBIO when turning a knob on the device: counter ${cam?.contador}, what ${cam?.que}`);
/* HOLD = each synth's HOLD (ARP, knob 4), also with the ARP off */
ok((await c.perilla(4, PAG.ARP, 0, 3, 1)) === 1 && (await c.perillas(4, PAG.ARP, 0))[3] === 1, 'HOLD: HOLD of synth A turned on');
ok((await c.meta(2, 4, PAG.ARP, 0))[3].nombre === 'HOLD', 'META: the knob is called HOLD');
await c.perilla(4, PAG.ARP, 0, 3, 0);
/* 0.10: the sound belongs to each pattern. The kick's volume is changed in pattern 4, and pattern 1 keeps its own */
const correr = ms => new Promise(r => { p.stdin.write(`t ${ms}\n`); setTimeout(r, 120); });   /* let the device's audio process the change */
await c.perilla(0, PAG.ENV, 0, 0, 100);
await c.transporte(1, 3); await correr(60); await c.perilla(0, PAG.ENV, 0, 0, 30); await correr(60);
await c.transporte(1, 0); await correr(60); const v1 = (await c.perillas(0, PAG.ENV, 0))[0];
await c.transporte(1, 3); await correr(60); const v4 = (await c.perillas(0, PAG.ENV, 0))[0];
ok(v1 === 100 && v4 === 30, `sound per pattern: kick volume ${v1} in 1 and ${v4} in 4`);
const pk = unpack(await c.leerObjeto(OBJ.PROYECTO, 0)); ok(pk.ver === 9 && pk.kits[0][72] === 100 && pk.kits[3][72] === 30, 'v9: the sounds of each pattern in the project');
await c.transporte(1, 0); await correr(60);
/* ARP: MODE 0 = OFF and page 2 */
ok((await c.perilla(4, PAG.ARP, 0, 0, 2)) === 2 && (await c.perilla(4, PAG.ARP, 0, 0, 0)) === 0, 'ARP MODE 2 and then OFF');
ok((await c.meta(2, 4, PAG.ARP, 1)).map(x => x.nombre).join() === 'GATE,REPEAT,% CHANCE,ACCENT', 'ARP page 2: GATE, REPEAT, % CHANCE, ACCENT');
/* STEP with locks and automation, read back with TRACK */
const s = pasoVacio(); s.v = 2; s.p = 60; s.r = 3; s.u = -2; s.lk[1] = 90; s.lk[9] = 20; s.au = [[2, 70]];
await c.paso(3, 4, 5, registro(s));
const pi = await c.leerPista(3, 4), [tk] = unpackPista(pi.bytes, 0), x = tk.st[5];
ok(x.v === 2 && x.p === 60 && x.r === 3 && x.u === -2 && x.lk[1] === 90 && x.lk[9] === 20 && x.au[0]?.[1] === 70, 'PASO and PISTA: locks, probability, ratchet, micro and automation');
/* write the changed project and re-read it */
pr.song[F.bpm] = 97; pr.pats[2][1].st[3].v = 1;
await c.escribirObjeto(OBJ.PROYECTO, 0, pack(pr));
const pr2 = unpack(await c.leerObjeto(OBJ.PROYECTO, 0));
ok(pr2.song[F.bpm] === 97 && pr2.pats[2][1].st[3].v === 1, 'project written by the app');
/* slots */
await c.escribirObjeto(OBJ.RANURA, 6, pack(pr2));
const lr = await c.lista(OBJ.RANURA); ok(lr.length === 17 && lr[6].largo > 0, 'slot 6 written, LISTA of 17');
/* bank */
const bk = await c.leerObjeto(OBJ.BANCO, 0); ok(bk[0] === 0x83, `bank v3 (${bk[1]} sounds)`);
const nb = Uint8Array.from([0x83, 1, 4, 1, ...new TextEncoder().encode('PRUEBA'), 0, 0, 0, 0, 0, 40, 30, 110, 90, 60, 100, 40, 64]);
await c.escribirObjeto(OBJ.BANCO, 0, nb);
ok((await c.lista(OBJ.BANCO))[0] === 'PRUEBA', 'bank written and listed');
await c.nombre(0, 'OTRO'); ok((await c.lista(OBJ.BANCO))[0] === 'OTRO', 'NOMBRE');
/* a sample encoded here */
const y = Int16Array.from({ length: 6400 }, (_, i) => Math.round(Math.exp(-i / 900) * 20000 * Math.sin(i / 9)));
const a = codificar(y);
await c.escribirObjeto(OBJ.SAMPLE, 2, a, { nombre: 'APP', extra: new Esc().u21(44100).u21(y.length).u7(60).u7(0).u21(0).u21(0).b });
const ls = await c.lista(OBJ.SAMPLE), e = ls.samples.find(z => z.indice === 2);
ok(e && e.nombre === 'APP' && e.muestras === 6400 && e.bytes === a.length, `sample: LISTA ${e?.nombre} ${e?.muestras} samples, free ${ls.libre}`);
const tu = await c.meta(5, 3); ok(tu.some(z => z.lugar === 98 && z.nombre === 'APP'), 'META YOURS: place 98');
const back = await c.leerObjeto(OBJ.SAMPLE, 2); ok(back.every((v, i) => v === a[i]), 'the sample comes back the same');
/* transport and setting */
await c.transporte(0, 1);
/* the mirror: with LISTEN, STATE brings at the end each track's step and "playing" (74 bytes from F0 to F7) */
let est = null; const off = c.onAviso((cmd, d) => { if (cmd === 2) est = d; });
await c.escucha(1); p.stdin.write('t 400\n'); await new Promise(r => setTimeout(r, 300)); off();
ok(est && est.length + 6 === 74 && est[67] === 1 && [...est.subarray(59, 67)].some(v => v !== 127), `ESTADO of ${est && est.length + 6} bytes, playing ${est?.[67]}, steps ${est && [...est.subarray(59, 67)].join(' ')}`);
await assert.rejects(c.escribirObjeto(OBJ.RANURA, 7, pack(pr2)), err => err.codigo === 'TOCANDO'); n++; console.log('  ok: writing while playing = TOCANDO');
await c.transporte(0, 0);
ok((await c.ajuste(0, 2)) === 2, 'AJUSTE language português');
ok((await c.meta(0)).join() === pistas.join(), 'META tracks in Portuguese: the sigil names are the same in every language: ' + (await c.meta(0)).join(' · '));
await c.ajuste(0, 1);
await assert.rejects(c.leerObjeto(OBJ.RANURA, 12), err => err.codigo === 'VACIO'); n++; console.log('  ok: empty slot = VACIO');
console.log(`all ok: ${n} tests against the real fg_box`);
p.stdin.end(); process.exit(0);
