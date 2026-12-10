#!/usr/bin/env node
// CPU conformance runner for chips/z80.h, chips/m6502.h and chips/w65c02.h.
//
// The test programs and vector sets are third-party (GPL / MIT / unclear) and
// gigabytes in size, so they are NOT in this repository: they live in the
// private CrispStrobe/cpu-test-corpus. Without CPU_TEST_CORPUS this SKIPs.
//
//   CPU_TEST_CORPUS=/path/to/cpu-test-corpus node tests/conformance/run.mjs [suite ...] [--json]
//   suites: sst-z80 sst-6502 sst-w65c02 zex z80test dormann   (default: all)
//
// Builds the C harnesses with $CC (default cc) into tests/conformance/build/.
import { execFileSync, spawn } from 'node:child_process';
import { existsSync, mkdirSync, readdirSync, readFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, '..', '..');
const corpus = process.env.CPU_TEST_CORPUS;
if (!corpus || !existsSync(path.join(corpus, 'manifest.json'))) {
    console.log('conformance: SKIP (set CPU_TEST_CORPUS to a CrispStrobe/cpu-test-corpus checkout)');
    process.exit(0);
}
const vectors = process.env.CPU_TEST_VECTORS || path.join(corpus, 'vectors');
const prog = (...p) => path.join(corpus, 'programs', ...p);
const args = process.argv.slice(2);
const json = args.includes('--json');
const ALL = ['sst-z80', 'sst-6502', 'sst-w65c02', 'zex', 'z80test', 'dormann'];
const suites = args.filter((a) => !a.startsWith('--'));
const want = (s) => !suites.length || suites.includes(s);

const build = path.join(here, 'build');
mkdirSync(build, { recursive: true });
const cc = process.env.CC || 'cc';
const bin = (name, src, defs = []) => {
    const out = path.join(build, name);
    execFileSync(cc, ['-O2', '-std=gnu11', ...defs, `-I${root}`, '-o', out, path.join(here, src)], { stdio: 'inherit' });
    return out;
};
const results = [];
const report = (r) => { results.push(r); console.log(json ? JSON.stringify(r) : `${r.core.padEnd(10)} ${r.suite.padEnd(28)} ${r.ok ? 'PASS' : 'FAIL'}  ${r.detail}`); };

// ---- SingleStepTests: feed (node) | harness (C), one TSV line per file
function sst(kind, harness, dir) {
    return new Promise((resolve) => {
        const files = readdirSync(dir).filter((f) => /\.json(\.gz)?$/.test(f)).sort().map((f) => path.join(dir, f));
        const feed = spawn(process.execPath, [path.join(here, 'sst_feed.mjs'), kind, ...files], { stdio: ['ignore', 'pipe', 'inherit'] });
        const run = spawn(harness, [], { stdio: ['pipe', 'pipe', 'inherit'] });
        feed.stdout.pipe(run.stdin);
        let out = '';
        run.stdout.on('data', (d) => { out += d; });
        run.on('close', () => resolve(out.trim().split('\n').filter(Boolean).map((l) => {
            const [name, n, pass, reg, ram, cyc, bus, first] = l.split('\t');
            return { file: path.basename(name.replace(/^ ?(FILE|EMPTY) \d* ?/, '')), n: +n, pass: +pass, reg: +reg, ram: +ram, cyc: +cyc, bus: +bus, first };
        })));
    });
}
async function sstSuite(suite, core, kind, harness, dir) {
    if (!existsSync(dir)) { report({ suite, core, ok: false, skipped: true, detail: `SKIP: ${dir} not fetched` }); return; }
    const files = await sst(kind, harness, dir);
    const failing = files.filter((f) => f.pass !== f.n);
    const vec = files.reduce((a, f) => a + f.n, 0), pass = files.reduce((a, f) => a + f.pass, 0);
    report({ suite, core, ok: !failing.length, files: files.length, vectors: vec, passed: pass,
        failing: failing.map((f) => ({ file: f.file, pass: f.pass, n: f.n, reg: f.reg, ram: f.ram, cycles: f.cyc, bus: f.bus, first: f.first })),
        detail: `${files.length - failing.length}/${files.length} files, ${pass}/${vec} vectors` + (failing.length ? `; failing: ${failing.map((f) => f.file.replace(/\.json(\.gz)?$/, '')).join(' ')}` : '') });
}

function prog1(suite, core, exe, argv) {
    let out = '', ok = true;
    try { out = execFileSync(exe, argv, { encoding: 'utf8', maxBuffer: 1 << 26 }); }
    catch (e) { out = e.stdout || String(e); ok = false; }
    return { out, ok };
}

if (want('sst-z80')) await sstSuite('SST z80 v1', 'z80.h', 'z80', bin('sst-z80', 'sst-z80.c'), path.join(vectors, 'z80', 'v1'));
if (want('sst-6502')) await sstSuite('SST 6502 v1 (NMOS, all 256)', 'm6502.h', '6502', bin('sst-m6502', 'sst-6502.c', ['-DM6502_ANE_MAGIC=0xEE']), path.join(vectors, '65x02', '6502', 'v1'));
if (want('sst-w65c02')) await sstSuite('SST wdc65c02 v1', 'w65c02.h', '6502', bin('sst-w65c02', 'sst-6502.c', ['-DSST_W65C02']), path.join(vectors, '65x02', 'wdc65c02', 'v1'));

if (want('zex') || want('z80test')) {
    const exe = bin('z80-programs', 'z80-programs.c');
    if (want('zex')) for (const t of ['zexdoc', 'zexall']) {
        const { out, ok } = prog1('zex', 'z80.h', exe, ['zex', prog('zexall', `${t}.com`)]);
        const errs = out.split('\n').filter((l) => /ERROR/.test(l));
        report({ suite: t.toUpperCase(), core: 'z80.h', ok, detail: ok ? 'all groups OK' : errs.join(' | ') || out.slice(-300) });
    }
    if (want('z80test')) for (const t of ['z80full', 'z80doc', 'z80flags', 'z80docflags', 'z80ccf', 'z80memptr']) {
        const { out, ok } = prog1('z80test', 'z80.h', exe, ['z80test', prog('z80test', `${t}.tap`)]);
        const res = /Result: ([^\n]*)/.exec(out)?.[1] ?? 'no result';
        const failed = out.split('\n').filter((l) => /FAILED/.test(l)).map((l) => l.replace(/\s+FAILED.*/, '').trim());
        report({ suite: `z80test ${t}`, core: 'z80.h', ok, failed, detail: res + (failed.length ? `: ${failed.join(', ')}` : '') });
    }
}

if (want('dormann')) {
    const m = bin('dormann-m6502', 'dormann.c'), w = bin('dormann-w65c02', 'dormann.c', ['-DSST_W65C02']);
    const success = (lst) => {
        const t = readFileSync(prog('dormann', 'bin_files', lst), 'utf8');
        const x = t.match(/\bsuccess\b[^\n]*\n([0-9a-f]{4}) : 4c[0-9a-f ]+>\s+jmp \*/i);
        return x ? '0x' + x[1] : '0';
    };
    const dec = JSON.parse(readFileSync(prog('dormann-built', 'decimal.json'), 'utf8'));
    const plan = [
        [m, 'm6502.h', '6502_functional_test', ['trap', prog('dormann', 'bin_files', '6502_functional_test.bin'), '0', '0x400', success('6502_functional_test.lst')]],
        [m, 'm6502.h', 'decimal (NMOS, all flags)', ['error', prog('dormann-built', dec.variants.nmos.file), String(dec.load), String(dec.entry), String(dec.error_addr)]],
        [w, 'w65c02.h', '6502_functional_test', ['trap', prog('dormann', 'bin_files', '6502_functional_test.bin'), '0', '0x400', success('6502_functional_test.lst')]],
        [w, 'w65c02.h', '65C02_extended_opcodes_test', ['trap', prog('dormann', 'bin_files', '65C02_extended_opcodes_test.bin'), '0', '0x400', success('65C02_extended_opcodes_test.lst')]],
        [w, 'w65c02.h', 'decimal (65C02, all flags)', ['error', prog('dormann-built', dec.variants.cmos.file), String(dec.load), String(dec.entry), String(dec.error_addr)]],
    ];
    for (const [exe, core, name, argv] of plan) {
        const { out, ok } = prog1('dormann', core, exe, argv);
        report({ suite: `Dormann ${name}`, core, ok, detail: out.trim().replace(/^.*?: (PASS|FAIL)\s+/, '') });
    }
}
const bad = results.filter((r) => !r.ok && !r.skipped).length;
if (!json) console.log(`\n${results.length - bad}/${results.length} suites pass`);
process.exit(bad ? 1 : 0);
