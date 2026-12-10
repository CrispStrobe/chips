// SingleStepTests/65x02 against chips/m6502.h (default, NMOS incl. undocumented)
// or chips/w65c02.h (-DSST_W65C02). Input: sst_feed.mjs 6502.
// Checks A X Y S P PC, RAM, cycle count, and the per-cycle bus (addr, data, r/w).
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
#include "sst_common.h"

enum { PC, S, A, X, Y, P, NREGS };
static const char* names[] = {"pc", "s", "a", "x", "y", "p"};
static uint8_t mem[1 << 16];

int main(void) {
    static sst_vec_t v;
    sst_file_t f = {0};
    int r;
    while ((r = sst_read(&v, NREGS))) {
        if (r == 2) { sst_file_report(&f); memset(&f, 0, sizeof f); snprintf(f.name, sizeof f.name, "%s", sst_header); continue; }
        f.n++;
        for (int i = 0; i < v.in.nram; i++) mem[v.in.ram[i][0]] = (uint8_t)v.in.ram[i][1];
        CPU_T cpu;
#ifdef SST_W65C02
        w65c02_init(&cpu, &(w65c02_desc_t){0});
#else
        m6502_init(&cpu, &(m6502_desc_t){0});
#endif
        cpu.brk_flags = 0;   // *_init() leaves a RESET pending; the vectors start mid-program
        int* g = v.in.regs;
        cpu.A = g[A]; cpu.X = g[X]; cpu.Y = g[Y]; cpu.S = g[S]; cpu.PC = g[PC];
        // B (bit 4) and bit 5 are not flip-flops: chips keeps B=1/X=0 inside P and
        // forms them when pushing, the vectors carry whatever the push pattern
        // implies. Load in chips' convention, compare with both bits ignored.
        cpu.P = (uint8_t)((g[P] | 0x10) & ~0x20);
        // the opcode fetch cycle (#1) is presented as already happened, like chips-test's cpu_goto()
        uint64_t pins = P_(SYNC) | P_(RW);
        P_(SET_ADDR)(pins, g[PC]); P_(SET_DATA)(pins, mem[g[PC]]);
        int bus_bad = -1, ticks = 1;
        if (v.ncyc < 1 || v.cyc[0][0] != g[PC] || v.cyc[0][2] != 1) bus_bad = 0;
        for (int t = 1; t < 64; t++) {
            pins = cpu_tick(&cpu, pins);
            if (pins & P_(SYNC)) break;
            ticks++;
            uint16_t addr = P_(GET_ADDR)(pins);
            int rw = (pins & P_(RW)) ? 1 : 2;
            if (rw == 1) { P_(SET_DATA)(pins, mem[addr]); }
            else mem[addr] = P_(GET_DATA)(pins);
            uint8_t data = P_(GET_DATA)(pins);
            if (bus_bad < 0 && (t >= v.ncyc || v.cyc[t][0] != addr || v.cyc[t][2] != rw || (v.cyc[t][1] >= 0 && v.cyc[t][1] != data))) bus_bad = t;
        }
        int* w = v.out.regs;
        int got[NREGS] = { cpu.PC, cpu.S, cpu.A, cpu.X, cpu.Y, cpu.P | 0x30 };
        w[P] |= 0x30;
        char why[1024] = ""; int regbad = 0, rambad = 0, cycbad = 0;
        for (int i = 0; i < NREGS; i++) if (got[i] != w[i]) {
            regbad = 1; size_t l = strlen(why); snprintf(why + l, sizeof why - l, "%s:%d!=%d ", names[i], got[i], w[i]);
        }
        for (int i = 0; i < v.out.nram; i++) if (mem[v.out.ram[i][0]] != v.out.ram[i][1]) {
            rambad = 1; size_t l = strlen(why); snprintf(why + l, sizeof why - l, "ram[%d]:%d!=%d ", v.out.ram[i][0], mem[v.out.ram[i][0]], v.out.ram[i][1]);
        }
        if (ticks != v.ncyc) { cycbad = 1; size_t l = strlen(why); snprintf(why + l, sizeof why - l, "cyc:%d!=%d ", ticks, v.ncyc); }
        if (bus_bad >= 0) { f.bus_fail++; if (!regbad && !rambad && !cycbad) { size_t l = strlen(why); snprintf(why + l, sizeof why - l, "bus@%d ", bus_bad); } }
        if (regbad) f.reg_fail++;
        if (rambad) f.ram_fail++;
        if (cycbad) f.cyc_fail++;
        if (!regbad && !rambad && !cycbad && bus_bad < 0) f.pass++;
        else if (!f.first[0]) snprintf(f.first, sizeof f.first, "#%d %s", v.index, why);
        for (int i = 0; i < v.in.nram; i++) mem[v.in.ram[i][0]] = 0;
        for (int i = 0; i < v.out.nram; i++) mem[v.out.ram[i][0]] = 0;
    }
    sst_file_report(&f);
    return 0;
}
