# CPU conformance (z80.h, m6502.h, w65c02.h)

Runs the standard third-party CPU suites against the cycle-stepped cores:

| suite | core | checks |
|---|---|---|
| SingleStepTests z80 v1 (1,604 files x 1,000) | z80.h | registers incl. WZ/R/IM/IFF, RAM, OUT writes, T-states, memory/IO transaction order |
| SingleStepTests 6502 v1 (256 x 10,000, NMOS incl. undocumented) | m6502.h | A X Y S P PC, RAM, cycles, per-cycle bus (address, data, R/W) |
| SingleStepTests wdc65c02 v1 | w65c02.h | same |
| ZEXDOC / ZEXALL (CP/M BDOS shim) | z80.h | CRCs per instruction group |
| raxoft z80test 1.2a (Spectrum RST 10h shim) | z80.h | z80full, z80doc, z80flags, z80docflags, z80ccf, z80memptr |
| Klaus Dormann functional / 65C02 extended / decimal | m6502.h, w65c02.h | success trap / ERROR byte |

The Lorenz C64 suite runs on the bw-chips Wasm instead (`web/test-lorenz.mjs`,
bw-web branch).

The test programs and vectors are third-party (GPL, MIT, unclear) and large,
so they are not in this repository; they live in the private
`CrispStrobe/cpu-test-corpus` (vectors fetched at pinned commits by its
`tools/fetch_vectors.py`). Without it the runner skips:

```sh
CPU_TEST_CORPUS=/path/to/cpu-test-corpus node tests/conformance/run.mjs            # all
CPU_TEST_CORPUS=... node tests/conformance/run.mjs sst-z80 zex --json
```

Harness conventions (not deviations of the cores):
* z80.h re-fetches HALT at its own address; the vectors leave PC past it. The
  harness compares `PC+1` while the HALT pin is set.
* m6502.h/w65c02.h keep B=1 / bit5=0 inside P and form them on push; P is
  compared with bits 4 and 5 ignored.
* `*_init()` leaves a RESET pending; the harness clears `brk_flags` because the
  vectors start mid-program.
