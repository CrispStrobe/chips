// Klaus Dormann's 6502 functional / 65C02 extended / decimal tests against
// chips/m6502.h (default) or chips/w65c02.h (-DSST_W65C02).
//   dormann trap FILE.bin LOAD START SUCCESS   -> pass when PC self-loops at SUCCESS
//   dormann error FILE.bin LOAD START ERRADDR  -> pass when the self-loop leaves mem[ERRADDR]==0
#define CHIPS_IMPL
#ifdef SST_W65C02
#include "chips/w65c02.h"
#define CPU_T w65c02_t
#define P_(x) W65C02_##x
#define cpu_tick w65c02_tick
#else
#include "chips/m6502.h"
#define CPU_T m6502_t
#define P_(x) M6502_##x
#define cpu_tick m6502_tick
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t mem[1 << 16];

int main(int argc, char** argv) {
    if (argc < 6) { fprintf(stderr, "usage: %s trap|error FILE LOAD START SUCCESS|ERRADDR\n", argv[0]); return 2; }
    bool by_error = !strcmp(argv[1], "error");
    FILE* fp = fopen(argv[2], "rb"); if (!fp) { perror(argv[2]); return 2; }
    int load = (int)strtol(argv[3], 0, 0), start = (int)strtol(argv[4], 0, 0), want = (int)strtol(argv[5], 0, 0);
    size_t n = fread(mem + load, 1, sizeof mem - load, fp); fclose(fp); (void)n;
    CPU_T cpu;
#ifdef SST_W65C02
    w65c02_init(&cpu, &(w65c02_desc_t){0});
#else
    m6502_init(&cpu, &(m6502_desc_t){0});
#endif
    cpu.brk_flags = 0;
    cpu.S = 0xFF; cpu.P = 0x34; cpu.PC = start;
    uint64_t pins = P_(SYNC) | P_(RW);
    P_(SET_ADDR)(pins, start); P_(SET_DATA)(pins, mem[start]);
    int prev = -1; unsigned long long instr = 0, ticks = 0;
    for (;;) {
        pins = cpu_tick(&cpu, pins); ticks++;
        uint16_t addr = P_(GET_ADDR)(pins);
        if (pins & P_(RW)) { P_(SET_DATA)(pins, mem[addr]); }
        else mem[addr] = P_(GET_DATA)(pins);
        if (pins & P_(SYNC)) {
            instr++;
            if (addr == prev) break;
            prev = addr;
            if (ticks > 2000000000ULL) break;
        }
    }
    bool ok = by_error ? (mem[want] == 0) : (prev == want);
    printf("%s: %s  stopped at $%04X after %llu instructions / %llu cycles, test byte $0200=%d%s\n",
        argv[2], ok ? "PASS" : "FAIL", prev, instr, ticks, mem[0x200], by_error ? (mem[want] ? " ERROR!=0" : " ERROR=0") : "");
    return ok ? 0 : 1;
}
