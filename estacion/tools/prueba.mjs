// Test of the data layer without a browser: the client against the demo FM-1, through the whole protocol.
// Usage: node estacion/tools/prueba.mjs
import assert from 'node:assert/strict';
import { Cliente, OBJ, PAG, pack7, unpack7, crc32 } from '../js/proto.js';
import { TransporteDemo } from '../js/midi.js';
import { AparatoDemo, ejemplo } from '../js/aparato-demo.js';
import { pack, unpack, registro, leerRegistro, pasoVacio, F, off } from '../js/proyecto.js';
import { codificar, decodificar } from '../js/adpcm.js';

let n = 0;
const ok = (c, m) => { assert.ok(c, m); n++; };

/* 7-in-8 packing and CRC */
const rnd = Uint8Array.from({ length: 512 }, () => Math.random() * 256 | 0);
ok(pack7(rnd).length === 586, '512 packed = 586');
ok(unpack7(pack7(rnd)).every((v, i) => v === rnd[i]), 'pack7 round trip');
ok(crc32(new TextEncoder().encode('123456789')) === 0xCBF43926, 'crc32 of zlib');

/* step record */
const s = pasoVacio(); s.v = 2; s.c = 3; s.p = 40; s.r = 3; s.u = -5; s.lk[0] = 70; s.lk[9] = 10; s.au = [[1, 90], [6, 3]];
const [s2] = leerRegistro(registro(s), 0);
ok(JSON.stringify({ ...s2, lk: [...s2.lk] }) === JSON.stringify({ ...s, lk: [...s.lk] }), 'record round trip');

/* project */
const pr = ejemplo(), b = pack(pr);
ok(b[4] === 9 && b.length > 3200 && b.length < 5200, 'size of the v9 project ' + b.length);
ok(unpack(b).kits[1][4] === 6 && unpack(b).kits[0][4] !== 6, 'v9: each pattern carries its sound');
{ const v8 = unpack(b); v8.ver = 8; const b8 = pack(v8), r = unpack(b8);
  ok(b8[4] === 8 && b8[6] + b8[7] * 256 === 6084 && pack(r).every((v, i) => v === b8[i]), 'v8 round trip');
  const igual = (o, n) => [...Array(n)].every((_, i) => r.song[o + i] === v8.song[o + i]);
  ok(igual(off.p(4, 0, 0), 8 * 11) && igual(F.mix, F.hand - F.mix) && igual(F.has_edited, F.arp2 + 32 - F.has_edited), 'v8 to v9: knobs and fields in place'); }
{ const v7 = unpack(b); v7.ver = 7; const b7 = pack(v7); ok(b7[4] === 7 && pack(unpack(b7)).every((v, i) => v === b7[i]), 'v7 (0.9) round trip'); }
ok(pack(unpack(b)).every((v, i) => v === b[i]), 'project round trip');

/* ADPCM */
const x = Int16Array.from({ length: 1000 }, (_, i) => Math.round(Math.sin(i / 7) * 20000));
const a = codificar(x);
ok(a.length === Math.ceil(1000 / 64) * 36, 'ADPCM: 36 bytes per block');
const y = decodificar(a, 1000), err = x.reduce((m, v, i) => i < 128 ? m : Math.max(m, Math.abs(v - y[i])), 0);
ok(err < 3000, 'ADPCM decodes close: ' + err);

/* the protocol against the demo device */
const ap = new AparatoDemo(); await ap.iniciar();
const tr = new TransporteDemo(ap), c = new Cliente(tr); await tr.conectar();
const info = await c.info();
ok(info.protocolo === 1 && info.pasos === 32 && info.trozo === 512 && /0\.10/.test(info.version) && info.formato === 9, 'INFO ' + info.version);
ok((await c.meta(0)).length === 8, 'META pistas');
{ const ms = await c.meta(1, 4); ok(ms.length === 16 && ms[8] === 'SAMPLE' && ms[3] === '' && ms[15] === 'ORGAN', 'META models by place, the removed ones empty'); }
ok((await c.perilla(4, PAG.EDIT, 0, 4, 3)) === 11 && (await c.perilla(1, PAG.EDIT, 0, 4, 1)) === 4, 'ALGO: STRINGS goes to TABLE and CLAP to CLAPS');
await c.perilla(4, PAG.EDIT, 0, 4, 1); await c.perilla(1, PAG.EDIT, 0, 4, 4);
ok((await c.meta(5, 2)).length === 0, 'TEXTURES empty');
const per = await c.meta(2, 4, PAG.EDIT, 0); ok(per[0].nombre && per.length === 4, 'META knobs ' + per.map(p => p.nombre));
ok((await c.meta(3, 5, PAG.GLO, 0, 0, 120)) === '120 BPM', 'META value');
const smk = await c.meta(5, 0); ok(smk[0].lugar === 0 && smk[0].nombre === 'TECHNO', 'META samples with place');
const smc = await c.meta(5, 1); ok(smc[0].lugar === 24, 'META samples: SNARES start at 24');
ok((await c.meta(6, 3, 4)).length === 7, 'META LFO targets with track');
const pe = await c.meta(2, 0, PAG.EDIT, 1); ok(pe[3].nombre === 'RANDOM', 'EDIT page 2, 4th knob = RANDOM');
await c.perilla(0, PAG.EDIT, 0, 4, 2);
const ps = await c.meta(2, 0, PAG.EDIT, 0); ok(ps[0].nombre === 'TUNING' && ps[0].min === 40 && ps[0].max === 88 && ['KICKS', 'SNARES', 'TEXTURES', 'YOURS'].includes(ps[1].nombre), 'SAMPLE: TUNING 40..88, then the knob with the bank name');
ok((await c.perilla(0, PAG.EDIT, 0, 1, 20)) === 9, 'SAMPLE on an empty place goes down to the nearest one with a sample');
ok((await c.perilla(0, PAG.GLO, 0, 0, 999)) === 200, 'PERILLA clamps');
ok((await c.perillas(0, PAG.GLO, 0))[0] === 200, 'PERILLAS');
await c.paso(0, 2, 5, registro(s));
const pi = await c.leerPista(0, 2);
ok(pi.bytes.at(-1) === 0xFF && pi.golpes === 0 && pi.rotar === 0 && pi.bytes[0] >= 1, 'PISTA read: Euclidean first, packed track at the end');
const pb = await c.leerObjeto(OBJ.PROYECTO, 0);
const lp = unpack(pb); ok(lp.pats[0][2].st[5].r === 3 && lp.song[F.bpm] === 200, 'transfer: project read with the new step');
/* sound per pattern (0.10): pattern 2 has synth A on DUB */
await c.transporte(1, 1); ok((await c.perillas(4, PAG.EDIT, 0)).length === 4 && unpack(await c.leerObjeto(OBJ.PROYECTO, 0)).song[F.model + 4] === 6, 'on entering pattern 2 its sound moves to the song');
await c.transporte(1, 0);
ok((await c.perilla(4, PAG.ARP, 0, 0, 3)) === 3 && unpack(await c.leerObjeto(OBJ.PROYECTO, 0)).song[F.arp_on] >> 4 & 1, 'ARP MODE 3 turns the arpeggiator on');
ok((await c.perilla(4, PAG.ARP, 0, 0, 0)) === 0 && !(unpack(await c.leerObjeto(OBJ.PROYECTO, 0)).song[F.arp_on] >> 4 & 1), 'ARP MODE OFF turns it off');
ok((await c.meta(2, 4, PAG.ARP, 1))[1].nombre === 'REPEAT', 'ARP page 2');
await c.escribirObjeto(OBJ.RANURA, 5, pb);
ok((await c.lista(OBJ.RANURA))[5].largo === pb.length, 'slot written');
{   /* revision 9: names and details of the projects, and renaming */
  const ls9 = await c.lista(OBJ.RANURA);
  ok(ls9[5].nombre && ls9[5].tempo > 0 && ls9[5].patrones >= 1 && ls9[5].pistas && ls9.actual?.nombre, 'LISTA carries names, details and the project in memory');
  await c.nombreProyecto('actual', 'night owl');
  ok((await c.lista(OBJ.RANURA)).actual.nombre === 'NIGHT OWL', 'the project in memory is renamed (capitals)');
  await c.nombreProyecto(5, 'Other One');
  ok((await c.lista(OBJ.RANURA))[5].nombre === 'OTHER ONE', 'a saved project is renamed');
  await assert.rejects(c.nombreProyecto(9, 'NOPE'), e => e.codigo === 'VACIO'); n++;
}
await c.transporte(0, 1);
await assert.rejects(c.escribirObjeto(OBJ.RANURA, 6, pb), e => e.codigo === 'TOCANDO'); n++;
await c.transporte(0, 0);
await c.escribirObjeto(OBJ.SAMPLE, 0, a, { nombre: 'SENO', extra: [0xAC, 0x58, 0x02, 0x68, 0x07, 0, 60, 0, 0, 0, 0, 0, 0, 0] });
const ls = await c.lista(OBJ.SAMPLE); ok(ls.samples[0].nombre === 'SENO' && ls.libre < 136 * 1024, 'sample written and listed');
ok((await c.meta(5, 3))[0].lugar === 96, 'YOURS 1 is place 96');
await assert.rejects(c.leerObjeto(OBJ.RANURA, 9), e => e.codigo === 'VACIO'); n++;
const big = new Uint8Array(140 * 1024);
await assert.rejects(c.escribirObjeto(OBJ.SAMPLE, 1, big, { nombre: 'X', extra: new Array(14).fill(0) }), e => e.codigo === 'NO_CABE'); n++;
ap.detener();
console.log('ok:', n, 'tests');
process.exit(0);
