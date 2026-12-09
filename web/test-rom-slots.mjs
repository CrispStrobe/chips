// Upper ROM slots 0..15 on the CPC 6128: an installed slot maps its own ROM,
// an empty slot shows BASIC (real-hardware fallback). Synthetic ROMs only.
import assert from 'node:assert/strict';
const {default: create} = await import(new URL('../dist/web/bw-chips.mjs', import.meta.url));
const M = await create();
const os = new Uint8Array(0x4000);
os.set([0xF3,                       // DI
    0x01, 0x00, 0x7F, 0x3E, 0x80, 0xED, 0x79,       // gate array: both ROMs enabled
    0x01, 0x00, 0xDF, 0x3E, 0x03, 0xED, 0x79,       // select upper ROM 3
    0x3A, 0x00, 0xC0, 0x32, 0x00, 0x40,             // (&4000) = (&C000)
    0x3E, 0x04, 0xED, 0x79,                         // select upper ROM 4 (empty)
    0x3A, 0x00, 0xC0, 0x32, 0x01, 0x40,             // (&4001) = (&C000)
    0x3E, 0x07, 0xED, 0x79,                         // select upper ROM 7
    0x3A, 0x00, 0xC0, 0x32, 0x02, 0x40,             // (&4002) = (&C000)
    0x18, 0xFE]);                                   // JR $
const basic = new Uint8Array(0x4000).fill(0x11);
const amsdos = new Uint8Array(0x4000).fill(0x77);
const slot3 = new Uint8Array(0x4000).fill(0x5A);
const put = b => { const p = M._malloc(b.length); M.HEAPU8.set(b, p); return p; };
const h = M._bw_create(1, put(os), 0x4000, put(basic), 0x4000, put(amsdos), 0x4000, 44100);
assert.ok(h, M.UTF8ToString(M._bw_last_error()));
assert.equal(M._bw_cpc_set_upper_rom(h, 3, put(slot3), 0x4000), 1);
assert.equal(M._bw_cpc_set_upper_rom(h, 16, put(slot3), 0x4000), 0, 'slot out of range');
assert.equal(M._bw_cpc_set_upper_rom(h, 5, put(slot3), 100), 0, 'wrong size');
M._bw_reset(h);
for (let i = 0; i < 5; i++) M._bw_exec(h, 20000);
assert.deepEqual([0x4000, 0x4001, 0x4002].map(a => M._bw_mem_read(h, a)), [0x5A, 0x11, 0x77]);
assert.equal(M._bw_cpc_set_upper_rom(h, 3, 0, 0), 1, 'remove');
M._bw_reset(h);
for (let i = 0; i < 5; i++) M._bw_exec(h, 20000);
assert.equal(M._bw_mem_read(h, 0x4000), 0x11, 'removed slot falls back to BASIC');
console.log('rom slots: ok');
