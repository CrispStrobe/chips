// SingleStepTests/z80 against chips/z80.h (cycle-stepped). Input: sst_feed.mjs z80.
// Checks registers (incl. WZ, R, IM, IFF), RAM, OUT writes, T-state count, and
// (separately, non-gating) the per-T-state address bus.
// Not compared: ei, p (not modelled by z80.h), and q unless the core models
// the Q latch (Z80_QPAGE_MAIN defined).
#define CHIPS_IMPL
#include "chips/z80.h"
#include "sst_common.h"

enum { PC, SP, A, F, B, C, D, E, H, L, I, R, WZ, IX, IY, AF_, BC_, DE_, HL_, IM, IFF1, IFF2, Q, EI, P, NREGS };
static const char* names[] = {"pc","sp","a","f","b","c","d","e","h","l","i","r","wz","ix","iy","af_","bc_","de_","hl_","im","iff1","iff2","q","ei","p"};
static uint8_t mem[1 << 16];

int main(void) {
    static sst_vec_t v;
    sst_file_t f = {0};
    int r;
    while ((r = sst_read(&v, NREGS))) {
        if (r == 2) { sst_file_report(&f); memset(&f, 0, sizeof f); snprintf(f.name, sizeof f.name, "%s", sst_header); continue; }
        f.n++;
        for (int i = 0; i < v.in.nram; i++) mem[v.in.ram[i][0]] = (uint8_t)v.in.ram[i][1];
        z80_t cpu; z80_init(&cpu);
        int* g = v.in.regs;
        cpu.sp = g[SP]; cpu.a = g[A]; cpu.f = g[F]; cpu.b = g[B]; cpu.c = g[C]; cpu.d = g[D]; cpu.e = g[E];
        cpu.h = g[H]; cpu.l = g[L]; cpu.i = g[I]; cpu.r = g[R]; cpu.wz = g[WZ]; cpu.ix = g[IX]; cpu.iy = g[IY];
        cpu.af2 = g[AF_]; cpu.bc2 = g[BC_]; cpu.de2 = g[DE_]; cpu.hl2 = g[HL_]; cpu.im = g[IM];
        cpu.iff1 = g[IFF1]; cpu.iff2 = g[IFF2];
        uint64_t pins = z80_prefetch(&cpu, g[PC]);
#ifdef Z80_QPAGE_MAIN
        cpu.q = g[Q];
#endif
        int ticks = 0, outs = 0, outs_ok = 1, bus_bad = -1;
        // bus transactions in order: (addr, kind) with kind = rd 1 | wr 2 | mreq 4 | iorq 8
        int want_bus[SST_MAX_CYC][2], nwant = 0, got_bus[SST_MAX_CYC][2], ngot = 0;
        for (int i = 0, prev = 0; i < v.ncyc; i++) {
            int k = v.cyc[i][2] & 15;
            int acc = ((k & 12) && (k & 3)) ? k : 0;
            if (acc && !(prev == acc && v.cyc[i - 1][0] == v.cyc[i][0])) { want_bus[nwant][0] = v.cyc[i][0]; want_bus[nwant][1] = acc; nwant++; }
            prev = acc;
        }
        for (int t = 0; t < 400; t++) {
            pins = z80_tick(&cpu, pins);
            if (t > 0 && (pins & Z80_M1) && (pins & Z80_MREQ) && cpu.step == Z80_M1_T2) break;   // next opcode fetch issued
            ticks++;
            uint16_t addr = Z80_GET_ADDR(pins);
            if (!(pins & Z80_RFSH) && (pins & (Z80_MREQ | Z80_IORQ)) && (pins & (Z80_RD | Z80_WR)) && ngot < SST_MAX_CYC) {
                got_bus[ngot][0] = addr;
                got_bus[ngot][1] = ((pins & Z80_RD) ? 1 : 0) | ((pins & Z80_WR) ? 2 : 0) | ((pins & Z80_MREQ) ? 4 : 0) | ((pins & Z80_IORQ) ? 8 : 0);
                ngot++;
            }
            if (pins & Z80_MREQ) {
                if (pins & Z80_RD) { Z80_SET_DATA(pins, mem[addr]); }
                else if (pins & Z80_WR) mem[addr] = Z80_GET_DATA(pins);
            } else if (pins & Z80_IORQ) {
                if (pins & Z80_RD) {
                    uint8_t val = 0xFF;
                    for (int i = 0; i < v.nports; i++) if (!v.ports[i][2] && v.ports[i][0] == addr) val = (uint8_t)v.ports[i][1];
                    Z80_SET_DATA(pins, val);
                }
                else if (pins & Z80_WR) {
                    int k = 0, found = 0;
                    for (int i = 0; i < v.nports; i++) if (v.ports[i][2]) { if (k == outs && v.ports[i][0] == addr && v.ports[i][1] == Z80_GET_DATA(pins)) found = 1; k++; }
                    if (!found) outs_ok = 0;
                    outs++;
                }
            }
        }
        int* w = v.out.regs;
        int got[NREGS] = {0};
        // z80.h re-fetches HALT at the HALT address (PC is decremented and
        // re-incremented on wake); the silicon leaves PC past the HALT.
        // Same observable return address, different register snapshot.
        got[PC] = (uint16_t)((pins & Z80_HALT) ? cpu.pc : cpu.pc - 1); got[SP] = cpu.sp; got[A] = cpu.a; got[F] = cpu.f; got[B] = cpu.b; got[C] = cpu.c;
        got[D] = cpu.d; got[E] = cpu.e; got[H] = cpu.h; got[L] = cpu.l; got[I] = cpu.i; got[R] = cpu.r; got[WZ] = cpu.wz;
        got[IX] = cpu.ix; got[IY] = cpu.iy; got[AF_] = cpu.af2; got[BC_] = cpu.bc2; got[DE_] = cpu.de2; got[HL_] = cpu.hl2;
        got[IM] = cpu.im; got[IFF1] = cpu.iff1; got[IFF2] = cpu.iff2;
#ifdef Z80_QPAGE_MAIN
        // Q is latched by the fetch of the NEXT instruction, which has just begun
        got[Q] = cpu.q;
        const int last = Q;
#else
        const int last = IFF2;
#endif
        char why[1024] = ""; int regbad = 0, rambad = 0, cycbad = 0;
        for (int i = 0; i <= last; i++) if (got[i] != w[i]) {
            regbad = 1;
            size_t l = strlen(why); snprintf(why + l, sizeof why - l, "%s:%d!=%d ", names[i], got[i], w[i]);
        }
        int wantOuts = 0; for (int i = 0; i < v.nports; i++) if (v.ports[i][2]) wantOuts++;
        if (!outs_ok || outs != wantOuts) { regbad = 1; strncat(why, "out ", sizeof why - strlen(why) - 1); }
        for (int i = 0; i < v.out.nram; i++) if (mem[v.out.ram[i][0]] != v.out.ram[i][1]) {
            rambad = 1; size_t l = strlen(why); snprintf(why + l, sizeof why - l, "ram[%d]:%d!=%d ", v.out.ram[i][0], mem[v.out.ram[i][0]], v.out.ram[i][1]);
        }
        if (ticks != v.ncyc) { cycbad = 1; size_t l = strlen(why); snprintf(why + l, sizeof why - l, "T:%d!=%d ", ticks, v.ncyc); }
        if (ngot != nwant) bus_bad = 0;
        else for (int i = 0; i < ngot; i++) if (got_bus[i][0] != want_bus[i][0] || got_bus[i][1] != want_bus[i][1]) { bus_bad = i; break; }
        if (bus_bad >= 0) f.bus_fail++;
        if (regbad) f.reg_fail++;
        if (rambad) f.ram_fail++;
        if (cycbad) f.cyc_fail++;
        if (!regbad && !rambad && !cycbad) f.pass++;
        else if (!f.first[0]) snprintf(f.first, sizeof f.first, "#%d %s", v.index, why);
        for (int i = 0; i < v.in.nram; i++) mem[v.in.ram[i][0]] = 0;
        for (int i = 0; i < v.out.nram; i++) mem[v.out.ram[i][0]] = 0;
    }
    sst_file_report(&f);
    return 0;
}
