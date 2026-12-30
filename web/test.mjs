// Node test for dist/web/bw-chips.{mjs,wasm}.
// Uses ONLY synthetic ROMs assembled by hand below -- no real ROM bytes.
// Run: node web/test.mjs
import assert from 'node:assert/strict';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const here = path.dirname(fileURLToPath(import.meta.url));
const { default: createBwChips } = await import(path.join(here, '..', 'dist', 'web', 'bw-chips.mjs'));
const M = await createBwChips();

const CPC6128 = 1, C64 = 2;
const FRAME_US = 20000; // 50 Hz PAL frame

let failures = 0, passes = 0;
function test(name, fn) {
  try { fn(); passes++; console.log(`ok   - ${name}`); }
  catch (e) { failures++; console.log(`FAIL - ${name}\n       ${e.message}`); }
}

// ---------------------------------------------------------------- helpers
function toHeap(bytes) {
  const p = M._malloc(bytes.length || 1);
  M.HEAPU8.set(bytes, p);
  return p;
}
function create(machine, roms) {
  const ptrs = roms.map((r) => (r ? toHeap(r) : 0));
  const sizes = roms.map((r) => (r ? r.length : 0));
  const h = M._bw_create(machine, ptrs[0], sizes[0], ptrs[1], sizes[1], ptrs[2], sizes[2], 0);
  ptrs.forEach((p) => p && M._free(p));   // ROMs are copied by bw_create
  if (!h) throw new Error('bw_create failed: ' + M.UTF8ToString(M._bw_last_error()));
  return h;
}
function frames(h, n) { for (let i = 0; i < n; i++) M._bw_exec(h, FRAME_US); }
function fbPixel(h, x, y) {   // palette index at visible-screen coordinate
  const fb = M._bw_fb_ptr(h), w = M._bw_fb_width(h);
  return M.HEAPU8[fb + (M._bw_screen_y(h) + y) * w + M._bw_screen_x(h) + x];
}
function rgbaPixel(h, p, x, y) {
  const i = p + (y * M._bw_screen_width(h) + x) * 4;
  return Array.from(M.HEAPU8.subarray(i, i + 4));
}
function paletteRGBA(h, idx) {
  const p = M._bw_palette_ptr(h) + idx * 4;
  return Array.from(M.HEAPU8.subarray(p, p + 4));
}
// tiny assembler: emit bytes, labels, 16-bit / relative fix-ups
class Asm {
  constructor(org) { this.org = org; this.b = []; this.labels = {}; this.fix = []; }
  get pc() { return this.org + this.b.length; }
  label(n) { this.labels[n] = this.pc; return this; }
  db(...xs) { for (const x of xs) { if (typeof x === 'string') { this.fix.push([this.b.length, x, 'w']); this.b.push(0, 0); } else this.b.push(x & 0xff); } return this; }
  rel(n) { this.fix.push([this.b.length, n, 'r']); this.b.push(0); return this; }
  build() {
    for (const [off, n, kind] of this.fix) {
      const a = this.labels[n];
      if (a === undefined) throw new Error('undefined label ' + n);
      if (kind === 'w') { this.b[off] = a & 0xff; this.b[off + 1] = a >> 8; }
      else { const d = a - (this.org + off + 1); if (d < -128 || d > 127) throw new Error('branch range'); this.b[off] = d & 0xff; }
    }
    return Uint8Array.from(this.b);
  }
}

// ================================================================== C64
// Synthetic 8 KB KERNAL ($E000-$FFFF): set up VIC-II, fill screen + colour
// RAM, red border, then loop reading keyboard matrix line 1 into $C000.
function c64Kernal() {
  const a = new Asm(0xE000);
  a.db(0x78, 0xA2, 0xFF, 0x9A);                 // SEI; LDX #$FF; TXS
  a.db(0xA9, 0x37, 0x85, 0x01, 0xA9, 0x2F, 0x85, 0x00); // CPU port: value first, then DDR (I/O + KERNAL)
  for (const [reg, v] of [[0x11, 0x1B], [0x16, 0x08], [0x18, 0x14], [0x20, 0x02], [0x21, 0x06]]) {
    a.db(0xA9, v, 0x8D, reg, 0xD0);             // LDA #v; STA $D0reg
  }
  a.db(0xA2, 0x00).label('fill');               // LDX #0
  a.db(0xA9, 0x01);                             // LDA #1 (solid char)
  for (const hi of [[0x00, 0x04], [0x00, 0x05], [0x00, 0x06], [0xE8, 0x06]]) a.db(0x9D, ...hi); // STA $xxxx,X
  a.db(0xA9, 0x05);                             // LDA #5 (green)
  for (const hi of [[0x00, 0xD8], [0x00, 0xD9], [0x00, 0xDA], [0xE8, 0xDA]]) a.db(0x9D, ...hi);
  a.db(0xE8, 0xD0).rel('fill');                 // INX; BNE fill
  a.db(0xA9, 0xFF, 0x8D, 0x02, 0xDC);           // CIA1 DDRA = out
  a.db(0xA9, 0x00, 0x8D, 0x03, 0xDC);           // CIA1 DDRB = in
  a.db(0xA9, 0x42, 0x8D, 0x01, 0xC0);           // marker $C001 = $42
  a.label('kloop');
  a.db(0xA9, 0xFD, 0x8D, 0x00, 0xDC);           // select matrix line 1
  a.db(0xAD, 0x01, 0xDC, 0x8D, 0x00, 0xC0);     // LDA $DC01; STA $C000
  a.db(0x4C, 'kloop');
  a.label('rti').db(0x40);
  a.label('nmi').db(0xEE, 0x02, 0xC0, 0x40);    // INC $C002; RTI (counts NMIs)
  const code = a.build();
  const rom = new Uint8Array(0x2000);
  rom.set(code, 0);
  const vec = (addr, v) => { rom[addr - 0xE000] = v & 0xff; rom[addr - 0xE000 + 1] = v >> 8; };
  vec(0xFFFA, a.labels.nmi); vec(0xFFFC, 0xE000); vec(0xFFFE, a.labels.rti);
  return { rom, labels: a.labels };
}
function c64Chars() {           // 4 KB char ROM: char 1 = solid 8x8 block
  const r = new Uint8Array(0x1000);
  r.fill(0xFF, 8, 16);
  return r;
}

{
  const { rom: kernal, labels } = c64Kernal();
  const h = create(C64, [kernal, null, c64Chars()]);
  frames(h, 10);

  test('C64: synthetic KERNAL ran (marker + screen RAM + colour RAM)', () => {
    assert.equal(M._bw_mem_read(h, 0xC001), 0x42);
    assert.equal(M._bw_mem_read(h, 0x0400), 0x01);
    assert.equal(M._bw_mem_read(h, 0x07E7), 0x01);
    assert.equal(M._bw_mem_read(h, 0xD800), 0x05);
    assert.equal(M._bw_mem_read(h, 0xFFFC), 0x00);   // KERNAL visible at $FFFC
    assert.equal(M._bw_mem_read(h, 0xFFFD), 0xE0);
  });
  test('C64: framebuffer shows red border and green text area', () => {
    const w = M._bw_screen_width(h), hh = M._bw_screen_height(h);
    assert.ok(w > 300 && hh > 200, `screen ${w}x${hh}`);
    assert.equal(fbPixel(h, 4, 4), 2, 'border pixel = colour 2 (red)');
    assert.equal(fbPixel(h, w >> 1, hh >> 1), 5, 'centre pixel = colour 5 (green)');
    const p = M._bw_rgba(h);
    assert.deepEqual(rgbaPixel(h, p, 4, 4), paletteRGBA(h, 2));
    assert.deepEqual(rgbaPixel(h, p, w >> 1, hh >> 1), paletteRGBA(h, 5));
  });
  test('C64: key_down changes the matrix read by the CPU via CIA1', () => {
    assert.equal(M._bw_mem_read(h, 0xC000), 0xFF, 'no key');
    M._bw_key_down(h, 'A'.charCodeAt(0));        // 'A' = line 1, column 2
    assert.equal(M._bw_kbd_scan(h, 1 << 1), 1 << 2);
    frames(h, 1);
    assert.equal(M._bw_mem_read(h, 0xC000), 0xFB, 'column 2 low');
    M._bw_key_up(h, 'A'.charCodeAt(0));
    frames(h, 3);
    assert.equal(M._bw_mem_read(h, 0xC000), 0xFF, 'released');
  });
  test('C64: joystick port 1 reaches CIA-1 port B, port 2 port A', () => {
    M._bw_joystick(h, 0x11, 0);                  // port 1: up + fire
    frames(h, 1);
    assert.equal(M._bw_mem_read(h, 0xC000), 0xEE);
    M._bw_joystick(h, 0, 0);
    frames(h, 1);
    assert.equal(M._bw_mem_read(h, 0xC000), 0xFF);
  });
  test('C64: RESTORE (bw_c64_restore) raises one NMI per press', () => {
    const n0 = M._bw_mem_read(h, 0xC002);
    M._bw_c64_restore(h, 1); frames(h, 2); M._bw_c64_restore(h, 0); frames(h, 2);
    assert.equal(M._bw_mem_read(h, 0xC002), (n0 + 1) & 0xFF);
    M._bw_key_down(h, 0xFF); frames(h, 2); M._bw_key_up(h, 0xFF); frames(h, 2);
    assert.equal(M._bw_mem_read(h, 0xC002), (n0 + 2) & 0xFF);
  });
  test('C64: bw_dev_state reports VIC-II and CIA registers', () => {
    const p = M._malloc(128);
    assert.equal(M._bw_dev_state(h, p, 128), 96);
    const d = M.HEAPU8.subarray(p, p + 96);
    assert.equal(d[0x20] & 15, 2, 'border');
    assert.equal(d[0x21] & 15, 6, 'background 0');
    assert.equal(d[0x18], 0x14, 'memory pointers');
    assert.equal(d[48] & 7, 7, 'CPU port: I/O + KERNAL + BASIC lines high');
    assert.equal(d[51], 0xFF, 'CIA-1 DDRA');
    assert.equal(d[53], 0x00, 'CIA-1 DDRB');
    M._free(p);
  });
  test('C64: breakpoint + single step stop at instruction boundaries', () => {
    M._bw_set_breakpoint(h, labels.kloop);
    M._bw_exec(h, FRAME_US);
    assert.equal(M._bw_stopped(h), 1);
    assert.equal(M._bw_cpu_op_pc(h), labels.kloop);
    M._bw_set_breakpoint(h, -1);
    M._bw_step(h);
    M._bw_exec(h, FRAME_US);
    assert.equal(M._bw_stopped(h), 1);
    assert.equal(M._bw_cpu_op_pc(h), labels.kloop + 2, 'next op: STA $DC00');
    M._bw_exec(h, FRAME_US);
    assert.equal(M._bw_stopped(h), 0, 'hook removed after step');
    assert.equal(M._bw_cpu_reg(h, 1), 0xFF, 'S');
  });
  test('C64: quickload places PRG at its load address and sets BASIC pointers', () => {
    // 10 PRINT"HI" tokenized at $0801
    const prg = Uint8Array.from([0x01, 0x08, 0x0B, 0x08, 0x0A, 0x00, 0x99, 0x22, 0x48, 0x49, 0x22, 0x00, 0x00, 0x00]);
    const p = toHeap(prg);
    assert.equal(M._bw_quickload(h, p, prg.length, 0), 1);
    M._free(p);
    for (let i = 2; i < prg.length; i++) assert.equal(M._bw_mem_read(h, 0x0801 + i - 2), prg[i]);
    const end = 0x0801 + prg.length - 2;
    assert.equal(M._bw_mem_read(h, 0x2D) | (M._bw_mem_read(h, 0x2E) << 8), end);
  });
  test('C64: audio buffer fills', () => {
    M._bw_audio_clear(h);
    frames(h, 1);
    assert.ok(M._bw_audio_count(h) > 800, `count ${M._bw_audio_count(h)}`);
  });
  M._bw_destroy(h);
}

// ================================================================== CPC
// Synthetic 16 KB OS ROM at &0000: gate array palette/mode, CRTC setup,
// fill video RAM &C000-&FFFF, then loop reading keyboard row 8 into &4001.
function cpcOs() {
  const a = new Asm(0x0000);
  a.db(0xF3, 0x31, 0x00, 0xC0);                 // DI; LD SP,&C000
  a.db(0x01, 0x89, 0x7F, 0xED, 0x49);           // LD BC,&7F89; OUT (C),C  mode 1, upper ROM off
  for (const v of [0x00, 0x44, 0x03, 0x4A, 0x10, 0x4C]) a.db(0x0E, v, 0xED, 0x49); // pen0=hw4, pen3=hw10, border=hw12
  a.db(0x21, 'crtctab', 0x1E, 0x00);            // LD HL,tab; LD E,0
  a.label('crtc');
  a.db(0x06, 0xBC, 0xED, 0x59);                 // LD B,&BC; OUT (C),E
  a.db(0x06, 0xBD, 0x7E, 0xED, 0x79);           // LD B,&BD; LD A,(HL); OUT (C),A
  a.db(0x23, 0x1C, 0x7B, 0xFE, 0x10, 0x20).rel('crtc'); // INC HL; INC E; LD A,E; CP 16; JR NZ
  a.db(0x21, 0x00, 0xC0, 0x11, 0x01, 0xC0, 0x01, 0xFF, 0x3F, 0x36, 0xFF, 0xED, 0xB0); // fill &C000.. with &FF
  a.db(0x3E, 0x42, 0x32, 0x00, 0x40);           // LD A,&42; LD (&4000),A
  a.db(0x01, 0x82, 0xF7, 0xED, 0x49);           // PPI control: A out, B in, C out
  a.label('kloop');
  a.db(0x06, 0xF4, 0x0E, 0x0E, 0xED, 0x49);     // PPI A = 14 (PSG reg 14)
  a.db(0x06, 0xF6, 0x0E, 0xC0, 0xED, 0x49);     // PPI C = &C0 (latch address)
  a.db(0x0E, 0x00, 0xED, 0x49);                 // PPI C = 0 (inactive)
  a.db(0x06, 0xF7, 0x0E, 0x92, 0xED, 0x49);     // PPI A = input
  a.db(0x06, 0xF6, 0x0E, 0x48, 0xED, 0x49);     // PPI C = &40|8 (read PSG, row 8)
  a.db(0x06, 0xF4, 0xED, 0x78);                 // IN A,(&F4xx)
  a.db(0x32, 0x01, 0x40);                       // LD (&4001),A
  a.db(0x06, 0xF7, 0x0E, 0x82, 0xED, 0x49);     // PPI A = output again
  a.db(0x06, 0xF6, 0x0E, 0x00, 0xED, 0x49);     // PPI C = 0
  a.db(0xC3, 'kloop');
  a.label('crtctab').db(63, 40, 46, 0x8E, 38, 0, 25, 30, 0, 7, 0, 0, 0x30, 0, 0, 0);
  const rom = new Uint8Array(0x4000);
  rom.set(a.build(), 0);
  return { rom, labels: a.labels };
}

{
  const { rom: os, labels } = cpcOs();
  const basic = new Uint8Array(0x4000);          // dummy BASIC ROM (never executed)
  const h = create(CPC6128, [os, basic, null]);   // no AMSDOS
  frames(h, 10);

  test('CPC: synthetic OS ran (marker + video RAM)', () => {
    assert.equal(M._bw_mem_read(h, 0x4000), 0x42);
    assert.equal(M._bw_mem_read(h, 0xC000), 0xFF);
    assert.equal(M._bw_mem_read(h, 0xFFFF), 0xFF);
    assert.equal(M._bw_mem_read(h, 0x0000), 0xF3, 'lower ROM paged in');
  });
  test('CPC: framebuffer shows border and pen-3 pixels with gate-array colours', () => {
    const w = M._bw_screen_width(h), hh = M._bw_screen_height(h);
    assert.equal(w, 768); assert.equal(hh, 272);
    assert.equal(fbPixel(h, w >> 1, hh >> 1), 10, 'centre = hw colour 10 (pen 3)');
    assert.equal(fbPixel(h, 8, 8), 12, 'border = hw colour 12');
    const p = M._bw_rgba(h);
    assert.deepEqual(rgbaPixel(h, p, w >> 1, hh >> 1), paletteRGBA(h, 10));
  });
  test('CPC: key_down changes the matrix read by the CPU via PPI/PSG', () => {
    assert.equal(M._bw_mem_read(h, 0x4001), 0xFF, 'no key');
    M._bw_key_down(h, 'a'.charCodeAt(0));        // 'a' = row 8, bit 5
    assert.equal(M._bw_kbd_scan(h, 1 << 8), 1 << 5);
    frames(h, 1);
    assert.equal(M._bw_mem_read(h, 0x4001), 0xDF);
    M._bw_key_up(h, 'a'.charCodeAt(0));
    frames(h, 3);
    assert.equal(M._bw_mem_read(h, 0x4001), 0xFF);
  });
  test('CPC: joystick leaves SPACE and the cursor keys on the keyboard', () => {
    M._bw_joystick(h, 0x10, 0);
    M._bw_key_down(h, 0x20);                     // SPACE: row 5, bit 7
    assert.equal(M._bw_kbd_scan(h, 1 << 5), 1 << 7);
    M._bw_key_up(h, 0x20);
    M._bw_joystick(h, 0, 0);
    frames(h, 3);
  });
  test('CPC: bw_dev_state reports CRTC, gate array and PSG', () => {
    const p = M._malloc(64);
    assert.equal(M._bw_dev_state(h, p, 64), 64);
    const d = M.HEAPU8.subarray(p, p + 64);
    assert.equal(d[1], 40, 'CRTC R1');
    assert.equal(d[6], 25, 'CRTC R6');
    assert.equal(d[20] & 3, 1, 'mode 1');
    assert.equal(d[21], 12, 'border colour');
    assert.equal(d[22], 4, 'ink 0'); assert.equal(d[25], 10, 'ink 3');
    M._free(p);
  });
  test('CPC: breakpoint stops at loop head, registers readable', () => {
    M._bw_set_breakpoint(h, labels.kloop);
    M._bw_exec(h, FRAME_US);
    assert.equal(M._bw_stopped(h), 1);
    assert.equal(M._bw_cpu_op_pc(h), labels.kloop);
    assert.equal(M._bw_cpu_reg(h, 1), 0xC000, 'SP');
    assert.equal(M._bw_cpu_reg(h, 14) & 1, 0, 'IFF1 off after DI');
    M._bw_set_breakpoint(h, -1);
    M._bw_exec(h, FRAME_US);
    assert.equal(M._bw_stopped(h), 0);
  });
  test('CPC: quickload AMSDOS .BIN (no autostart) and memory write range', () => {
    const hdr = new Uint8Array(128);
    hdr[21] = 0x00; hdr[22] = 0x80;               // load address &8000
    hdr[24] = 4; hdr[25] = 0;                     // length 4
    hdr[26] = 0x00; hdr[27] = 0x80;               // entry &8000
    const bin = new Uint8Array(132); bin.set(hdr); bin.set([0xDE, 0xAD, 0xBE, 0xEF], 128);
    const p = toHeap(bin);
    assert.equal(M._bw_quickload(h, p, bin.length, 0), 1);
    M._free(p);
    assert.deepEqual([0x8000, 0x8001, 0x8002, 0x8003].map((x) => M._bw_mem_read(h, x)), [0xDE, 0xAD, 0xBE, 0xEF]);
    const prog = Uint8Array.from([0x00, 0x07, 0x00, 0x0A, 0x00, 0xC0, 0x00, 0x00, 0x00]); // dummy tokenized line
    const q = toHeap(prog);
    M._bw_mem_write_range(h, 0x016F, q, prog.length);
    M._free(q);
    // writes land in RAM even while the lower ROM is paged in (CPU reads see the ROM)
    assert.equal(M.HEAPU8[M._bw_ram_ptr(h) + 0x0174], 0xC0, 'RAM bank 0');
    assert.equal(M._bw_mem_read(h, 0x0174), 0x00, 'CPU view = synthetic OS ROM');
    M._bw_cpc_basic_set_end(h, 0x0178);
    assert.equal(M._bw_mem_read(h, 0xAE66) | (M._bw_mem_read(h, 0xAE67) << 8), 0x0178);
  });
  test('CPC: audio buffer fills', () => {
    M._bw_audio_clear(h);
    frames(h, 1);
    assert.ok(M._bw_audio_count(h) > 800, `count ${M._bw_audio_count(h)}`);
  });
  test('CPC: bad ROM size is rejected with an error message', () => {
    const p = toHeap(new Uint8Array(100));
    assert.equal(M._bw_create(CPC6128, p, 100, p, 100, 0, 0, 0), 0);
    M._free(p);
    assert.match(M.UTF8ToString(M._bw_last_error()), /16384/);
  });
  M._bw_destroy(h);
}

test('CPC DSK copy preserves the mounted image on a rejected replacement', () => {
  const rom = new Uint8Array(16384);
  const h = create(CPC6128, [rom, rom, null]);
  const image = new Uint8Array(1024);
  const text = new TextEncoder();
  image.set(text.encode('EXTENDED CPC DSK File\r\nDisk-Info\r\n'));
  image.set([1, 1, 0, 0, 3], 0x30);
  image.set(text.encode('Track-Info\r\n'), 256);
  image.set([2, 1, 0x4e, 0xe5], 0x114);
  image.set([0, 0, 0xc1, 2, 0, 0, 0, 2], 0x118);
  image.fill(42, 512);
  const inPtr = toHeap(image);
  const outPtr = M._malloc(image.length);
  try {
    assert.equal(M._bw_cpc_insert_disc(h, inPtr, image.length), 1);
    assert.equal(M._bw_cpc_copy_disc(h, 0, 0), image.length);
    assert.equal(M._bw_cpc_insert_disc(h, inPtr, 512), 0);
    M.HEAPU8.fill(0, outPtr, outPtr + image.length);
    assert.equal(M._bw_cpc_copy_disc(h, outPtr, 1), image.length);
    assert.equal(M.HEAPU8[outPtr], 0);
    assert.equal(M._bw_cpc_copy_disc(h, outPtr, image.length), image.length);
    assert.deepEqual(M.HEAPU8.slice(outPtr, outPtr + image.length), image);
    M._bw_cpc_remove_disc(h);
    assert.equal(M._bw_cpc_copy_disc(h, 0, 0), 0);
  } finally {
    M._free(inPtr);
    M._free(outPtr);
    M._bw_destroy(h);
  }
});

console.log(`\n${passes} passed, ${failures} failed`);
process.exit(failures ? 1 : 0);
