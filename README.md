# chips — CrispStrobe fork (`bw-web`)

This is CrispStrobe's fork of [floooh/chips](https://github.com/floooh/chips), Andre Weissflog's
8-bit chip and system emulators in dependency-free C headers. We use it as the emulator core
for the **Amstrad CPC 6128** and the **Commodore 64** in
[Brickwright](https://github.com/CrispStrobe/brickwright), compiled to WebAssembly as
**bw-chips**.

The default branch, `bw-web`, holds our work: the WebAssembly glue and build, the fixes we made
to the emulated chips, and the conformance test harnesses. `master` mirrors upstream and is
not modified.

All credit for the emulators themselves goes to the upstream project. Our changes are listed
below and marked in the source, as the zlib licence requires.

## What we use it for

Brickwright lets learners program simulated machines. For the CPC and the C64 it runs this
core in the browser, with **open ROMs** instead of the proprietary originals:

| Machine | System ROMs we use | Languages on top |
|---|---|---|
| Amstrad CPC 6128 | [Open CPC firmware](https://github.com/CrispStrobe/open-cpc-firmware) (clean-room lower ROM, plus an extension ROM in slot 7) | CrispBASIC CPC (BBC BASIC dialect), CrispBASIC Compact (Locomotive-style BASIC) |
| Commodore 64 | [Pascual's BASIC](https://github.com/CrispStrobe/Pascuals-BASIC) (clean-room BASIC and KERNAL) and its free 1541 drive ROM | Commodore BASIC v2, CrispBASIC Compact |

The original Amstrad and Commodore ROMs can still be loaded by the user at runtime. **No ROM
images are included in this repository or in the Wasm module.**

## What we added

### 1. A WebAssembly build: `web/` → `dist/web/`

- `web/bw-chips.c` is a small C API around the CPC and C64 system emulators. It is new code,
  under the same zlib licence.
- `web/build.sh` compiles it with Emscripten into `dist/web/bw-chips.{mjs,wasm}`. It also
  writes `manifest.json`, which records the upstream commit, the emcc version, file hashes and
  every local patch, together with `LICENSE` and `NOTICE`.
- `dist/web/` is committed, so Brickwright can vendor a build without a toolchain.

The API is plain C functions. `bw_create(machine, roms…)` returns a handle, and then:

| Area | Functions |
|---|---|
| Lifecycle | `bw_create`, `bw_destroy`, `bw_reset`, `bw_machine`, `bw_last_error` |
| Running | `bw_exec(h, microseconds)` |
| Video | `bw_fb_ptr`, `bw_fb_width/height`, `bw_screen_x/y/width/height`, `bw_palette_ptr`, `bw_palette_count`, `bw_rgba` |
| Input | `bw_key_down/up`, `bw_joystick(h, port1, port2)`, `bw_c64_restore`, `bw_kbd_scan` |
| Memory | `bw_mem_read/write`, `bw_mem_read_range/write_range`, `bw_ram_ptr`, `bw_ram_size` |
| Programs | `bw_quickload`, `bw_c64_basic_run`, `bw_c64_basic_sys`, `bw_cpc_basic_set_end`, `bw_cpc_basic_command` |
| Media and ROMs | `bw_cpc_insert_disc`, `bw_cpc_remove_disc`, `bw_cpc_set_upper_rom(h, slot 0–15, …)` |
| Sound | `bw_audio_ptr`, `bw_audio_count`, `bw_audio_clear` |
| Debugging | `bw_cpu_reg`, `bw_cpu_op_pc`, `bw_set_breakpoint`, `bw_step`, `bw_stopped`, `bw_dev_state` (read-only snapshot of the video, sound and I/O chip registers) |

### 2. Fixes to the emulated chips

Each one was found with a published test suite and is listed in `web/build.sh`
(`local_patches`, copied into `manifest.json`) and in `web/NOTICE`. Where a header is
generated, the fix is in the generator under `codegen/`, not only in the header.

| File | Change | Found by |
|---|---|---|
| `systems/cpc.h` | Upper ROM slots 0–15 (`cpc_set_upper_rom`), for multi-ROM BASICs, our firmware's extension ROM and AMSDOS | — |
| `systems/cpc.h` | PPI port A floats to &FF unless the sound chip is driving it | Arnold `ppi`, `psg` |
| `chips/z80.h` | Q latch for the undocumented X/Y flags of SCF/CCF, and correct flags while LDIR/CPIR/INIR/OTIR and their reverse forms repeat | SingleStepTests z80, z80test |
| `chips/z80.h` | NMOS quirk: `LD A,I` / `LD A,R` report interrupts off if an interrupt is accepted right after them | Arnold `z80tests` |
| `chips/m6502.h` | Undocumented SHA/SHX/SHY/TAS: stored value and page-crossing address, including after a DMA stall | SingleStepTests 6502, VICE `CPU/sha`, `shs`, `shxy` |
| `chips/m6502.h` | ANE/LXA "magic constant" as on the C64 ($EF, $EE after a DMA stall; LXA $EE), overridable by macro | VICE `CPU/ane`, `CPU/lax` |
| `chips/m6581.h` | Cycle-exact SID oscillator, noise and envelope model: OSC3/ENV3 read-back (so `PEEK(54299)` gives real noise), POTX/POTY, bus value on write-only registers, ring modulation and hard sync, ADSR delay bug | VICE testprogs `SID/*` |
| `chips/m6526.h` | CIA time-of-day clock with alarm, latch and AM/PM flip, and the serial port (SDR) | VICE `CIA/tod`, `CIA/shiftregister` |
| `systems/c64.h` | 50 Hz TOD input; light pen wired from CIA-1 port B bit 4 | VICE testprogs |
| `chips/m6569.h` | VIC-II light pen, and sprite collision registers latched one cycle later | VICE `VICII/lp-*`, `spritecollisions` |
| `chips/mc6845.h` | UM6845R (CRTC type 1) light pen status flag | Arnold `crtc/type1ctrl` |
| `chips/m6526.h` | TOD alarm fires when time and alarm *become* equal; 50/60 Hz prescaler wraps from 6 to 0 | VICE `CIA/tod` (`1alarm`, `4tod`, `4todcia1`, `5tod`, `hzsync6`) |
| `chips/m6569.h`, `systems/c64.h` | Open I/O ($DE00–$DFFF) reads return the VIC-II's phi1 fetch byte, including DRAM refresh and $3FFF idle fetches | VICE `VICII/phi1timing` |

The SID model follows published measurements of real 6581 chips; no code was taken from
GPL-licensed emulators.

### 3. Conformance harnesses

| Suite | Where | Runs on |
|---|---|---|
| SingleStepTests z80, 6502, 65C02 | `tests/conformance/` | `z80.h`, `m6502.h`, `w65c02.h` |
| ZEXDOC/ZEXALL, Patrik Rak's z80test | `tests/conformance/` | `z80.h` |
| Klaus Dormann's 6502/65C02 tests | `tests/conformance/` | `m6502.h`, `w65c02.h` |
| Wolfgang Lorenz C64 suite | `web/test-lorenz.mjs` | the Wasm C64 |
| bw-chips API, ROM slots | `web/test.mjs`, `web/test-rom-slots.mjs` | the Wasm build, with synthetic ROMs only |

The third-party test programs and vectors are not in this repository. They live in private
CrispStrobe corpora: `cpu-test-corpus` for the CPU suites, and `retro-hw-test-corpus` for the
VICE testprogs, Arnold CPC tests and z80test. Without them, the runners skip cleanly.

Results on `bw-web` (December 2026):

| Core | Suite | Result |
|---|---|---|
| `z80.h` | SingleStepTests z80 | 1604/1604 files |
| `z80.h` | ZEXDOC, ZEXALL, all six z80test programs | pass |
| `m6502.h` | SingleStepTests 6502, all 256 opcodes | 244/256 (the 12 JAM opcodes halt instead of modelling the jammed bus) |
| `m6502.h` | Dormann functional and decimal | pass |
| `w65c02.h` | SingleStepTests 65C02, Dormann incl. 65C02 extended | 254/254, pass |
| C64 | Lorenz 2.15 | 261/263 (`mmu`, `mmufetch` compare original Commodore ROM bytes) |
| C64 | VICE testprogs, decided entries | 602/678 (was 502/662) |
| CPC | Arnold acid tests, applicable sub-tests | 330/335 (was 324/335) |

## Building and testing

```sh
web/build.sh                                  # needs emcc (EMCC=… to override)
node web/test.mjs                             # API tests, synthetic ROMs only
node web/test-rom-slots.mjs
CPU_TEST_CORPUS=/path/to/cpu-test-corpus node tests/conformance/run.mjs
```

The CPC and C64 software stacks are tested against this build in their own repositories:
open-cpc-firmware (`node --test test/*.test.mjs`), crispbasic (`rom/cpc`, `compact`), and
Pascuals-BASIC (`tests/test_bw_fixes.mjs`). Each of those points `BW_CHIPS` at a `dist/web`
directory.

## Keeping up with upstream

`web/UPSTREAM_COMMIT` records the floooh/chips commit `bw-web` is based on. To update, merge
`master` (synced from upstream) into `bw-web`, keep the local patches, rebuild `dist/web`, and
rerun the tests above. Our fixes are written to be upstreamable in principle, but this fork
does not open issues or pull requests upstream.

## Open work (checkpoint 2026-12-11)

The cross-repository handoff is Brickwright's [docs/RETRO-MACHINES.md](https://github.com/CrispStrobe/brickwright/blob/main/docs/RETRO-MACHINES.md) (tasks T-H1, T-H2).

- **Draft PR #6 (CPC):** 8255 modes 1 and 2, port C input levels, UM6845R VSYNC clocked by HSYNC.
- **Draft PR #7 (C64):** TOD alarm edge trigger and prescaler wrap; VIC-II phi1 bus on open I/O.
- **Still failing:**
  - CIA serial-port per-cycle sweeps (`cia-sdr-icr`), `irqdma` timing;
  - VIC-II sprite gap/x/y;
  - SID combined-waveform values.

A fix is done when its test passes with no regression across the full VICE and Arnold sets. It must be listed in `web/build.sh` `local_patches`, in `web/NOTICE` and in the tables above. The CPC and C64 stacks must still pass: open-cpc-firmware 73/73, crispbasic `rom/cpc` 26/26 and Compact C64, and Pascual's `test_bw_fixes` 45/45.

## Licence

zlib/libpng, as upstream: see `LICENSE`. Copyright (c) 2018 Andre Weissflog for the upstream
code. `web/NOTICE` lists the altered upstream files and the third-party origins noted inside
the headers (tedplay for the SID, MAME snippets in the 6502 and AY cores).

## Upstream

For the original project, documentation of the chip emulators, the pin-mask design and the
other emulated systems (ZX Spectrum, KC85, Atom, Bombjack and more), see
[floooh/chips](https://github.com/floooh/chips), its
[README](https://github.com/floooh/chips/blob/master/README.md), and the example emulators at
[floooh.github.io/tiny8bit](https://floooh.github.io/tiny8bit/).
