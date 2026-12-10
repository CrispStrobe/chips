// Wolfgang Lorenz C64 test suite 2.15 on the bw-chips C64 (dist/web), booted
// with whatever KERNAL/BASIC/CHAR ROMs C64_ROMS points at (Brickwright ships
// the open Pascual BASIC + KERNAL, so the original LOAD entry $E16F does not
// exist there).
//
// Each test is a PRG that RUNs, prints through $FFD2 and, when it is done,
// LOADs the next test by calling the BASIC LOAD routine at $E16F. On an error
// it prints before/after/right register dumps and waits on $FFE4 for a key.
// So per test: reset, quickload the PRG + RUN, breakpoint on $E16F; reaching
// it = finished, and a PASS also needs the test's own "- ok" line. Any "right" dump
// means FAIL; a time-out with an error dump is FAIL, without one TIMEOUT.
//
// The test programs are not in this repository (no clear licence): they live
// in the private CrispStrobe/cpu-test-corpus. Without it this test SKIPs.
//   CPU_TEST_CORPUS=/path/to/cpu-test-corpus C64_ROMS=/dir/with/{kernal,basic,chargen}.bin \
//     node web/test-lorenz.mjs [test ...] [--json]
// LORENZ_FRAMES (default 3000 = 60 s emulated per test; the SHA/SHX/SHY/SHS/LAS
// tests sweep 2^24 cases and need far more), LORENZ_SCREEN=1 to show every screen.
import { readFileSync, existsSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const corpus = process.env.CPU_TEST_CORPUS;
const romDir = process.env.C64_ROMS;
const binDir = corpus && path.join(corpus, 'programs', 'lorenz-2.15', 'bin');
if (!binDir || !existsSync(binDir) || !romDir || !existsSync(path.join(romDir, 'kernal.bin'))) {
  console.log('lorenz: SKIP (set CPU_TEST_CORPUS and C64_ROMS)');
  process.exit(0);
}
const dist = process.env.BW_CHIPS || path.join(here, '..', 'dist', 'web');
const { default: createBwChips } = await import(path.join(dist, 'bw-chips.mjs'));
const M = await createBwChips();
const C64 = 2, FRAME_US = 20000;
const args = process.argv.slice(2);
const json = args.includes('--json');
const picked = args.filter((a) => !a.startsWith('--'));
const budgetFrames = Number(process.env.LORENZ_FRAMES || 3000);   // 60 s emulated per test

const order = readFileSync(path.join(corpus, 'programs', 'lorenz-2.15', 'Test_Suite_2_15.txt'), 'latin1');
const all = readFileSync(path.join(corpus, 'manifest.json'), 'utf8');
const names = JSON.parse(all).sources.find((s) => s.id === 'lorenz-2.15').files
  .map((f) => f.split('/').pop()).filter((n) => n !== 'Test_Suite_2_15.txt' && n !== '_start' && n !== 'finish');
void order;

const heap = (b) => { const p = M._malloc(b.length || 1); M.HEAPU8.set(b, p); return p; };
const rom = (n) => readFileSync(path.join(romDir, n));
const roms = [rom('kernal.bin'), rom('basic.bin'), existsSync(path.join(romDir, 'chargen.bin')) ? rom('chargen.bin') : null];
const ptrs = roms.map((r) => (r ? heap(r) : 0));
const h = M._bw_create(C64, ptrs[0], roms[0].length, ptrs[1], roms[1].length, ptrs[2], roms[2] ? roms[2].length : 0, 0);
if (!h) throw new Error(M.UTF8ToString(M._bw_last_error()));

const screen = () => {
  let s = '';
  for (let r = 0; r < 25; r++) {
    for (let c = 0; c < 40; c++) {
      const v = M._bw_mem_read(h, 0x0400 + r * 40 + c) & 0x7f;
      s += v >= 1 && v <= 26 ? String.fromCharCode(96 + v) : v >= 0x20 && v < 0x40 ? String.fromCharCode(v)
        : v >= 0x41 && v <= 0x5a ? String.fromCharCode(v) : v === 0 ? '@' : ' ';
    }
    s += '\n';
  }
  return s.replace(/ +\n/g, '\n').replace(/\n+$/, '');
};

const results = [];
for (const name of names.filter((n) => !picked.length || picked.includes(n))) {
  M._bw_reset(h);
  M._bw_set_breakpoint(h, -1);
  for (let i = 0; i < 150; i++) M._bw_exec(h, FRAME_US);         // boot to READY
  const prg = readFileSync(path.join(binDir, name));
  const p = heap(prg);
  const ok = M._bw_quickload(h, p, prg.length, 1);
  M._free(p);
  if (!ok) { results.push({ test: name, status: 'LOADFAIL' }); continue; }
  M._bw_set_breakpoint(h, 0xE16F);
  let status = 'TIMEOUT', frames = 0;
  for (; frames < budgetFrames; frames++) {
    M._bw_exec(h, FRAME_US);
    if (M._bw_stopped(h)) { status = 'DONE'; break; }
    if (frames % 50 === 49 && /\bright\b/i.test(screen())) { status = 'ERROR'; break; }
  }
  const text = screen();
  const failed = /\bright\b/i.test(text) || /\bbefore\b/i.test(text);
  // a pass must also have printed its own "- ok" (Lorenz' success line)
  const verdict = status === 'DONE' && !failed ? (/- ok\b/.test(text) ? 'PASS' : 'NO-OK') : failed ? 'FAIL' : status;
  const r = { test: name, verdict, frames };
  if (verdict !== 'PASS' || process.env.LORENZ_SCREEN) r.screen = text.split('\n').filter(Boolean).slice(-8).join(' | ');
  results.push(r);
  if (json) console.log(JSON.stringify(r));
  else console.log(`${verdict.padEnd(7)} ${name}${r.screen ? '  ' + r.screen : ''}`);
}
const count = (v) => results.filter((r) => r.verdict === v).length;
const summary = { tests: results.length, pass: count('PASS'), fail: count('FAIL'), timeout: count('TIMEOUT'), noOk: count('NO-OK'), loadfail: count('LOADFAIL') };
console.log(JSON.stringify({ summary }));
process.exit(summary.pass === summary.tests ? 0 : 1);
