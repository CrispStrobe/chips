#!/usr/bin/env node
// Stream SingleStepTests JSON vectors (.json / .json.gz) to a C harness as one
// line of integers per vector (C has no JSON parser here; this is the parser).
//   node sst_feed.mjs z80|6502 FILE... | ./sst-z80
// Line layout (decimal, -1 for a null data byte):
//   <file-index> <vector-index>
//   <initial regs, order REGS[kind]> <nram> (addr val)*
//   <final regs>                     <nram> (addr val)*
//   <ncycles> (addr data flags)*   flags: 6502 read=1 write=2; z80 r=1 w=2 m=4 i=8
//   <nports> (port val dir)*       dir 0 read, 1 write (z80 only)
import { readFileSync, writeSync } from 'node:fs';
import { gunzipSync } from 'node:zlib';

const REGS = {
    z80: ['pc', 'sp', 'a', 'f', 'b', 'c', 'd', 'e', 'h', 'l', 'i', 'r', 'wz', 'ix', 'iy',
        'af_', 'bc_', 'de_', 'hl_', 'im', 'iff1', 'iff2', 'q', 'ei', 'p'],
    6502: ['pc', 's', 'a', 'x', 'y', 'p'],
};
const [kind, ...files] = process.argv.slice(2);
const regs = REGS[kind];
if (!regs) { console.error('kind must be z80 or 6502'); process.exit(2); }
const flags = kind === '6502'
    ? (f) => (f === 'read' ? 1 : f === 'write' ? 2 : 0)
    : (f) => (f[0] !== '-' ? 1 : 0) | (f[1] !== '-' ? 2 : 0) | (f[2] !== '-' ? 4 : 0) | (f[3] !== '-' ? 8 : 0);
const out = (s) => { const b = Buffer.from(s); let o = 0; while (o < b.length) { try { o += writeSync(1, b, o); } catch (e) { if (e.code !== 'EAGAIN') throw e; } } };
files.forEach((path, fi) => {
    let raw = readFileSync(path);
    if (path.endsWith('.gz')) raw = gunzipSync(raw);
    const text = raw.toString('utf8');
    if (!text.trim()) { out(`# EMPTY ${path}\n`); return; }
    out(`# FILE ${fi} ${path}\n`);
    const lines = [];
    JSON.parse(text).forEach((t, vi) => {
        const p = [fi, vi];
        for (const side of ['initial', 'final']) {
            const s = t[side];
            for (const r of regs) p.push(Number(s[r] ?? 0));
            p.push(s.ram.length);
            for (const [a, v] of s.ram) p.push(a, v);
        }
        const cyc = t.cycles || [];
        p.push(cyc.length);
        for (const c of cyc) p.push(c[0] ?? -1, c[1] ?? -1, flags(c[2]));
        const ports = t.ports || [];
        p.push(ports.length);
        for (const q of ports) p.push(q[0], q[1], q[2] === 'w' ? 1 : 0);
        lines.push(p.join(' '));
        if (lines.length >= 500) { out(lines.join('\n') + '\n'); lines.length = 0; }
    });
    if (lines.length) out(lines.join('\n') + '\n');
});
