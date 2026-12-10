// ZEXDOC/ZEXALL (CP/M .COM) and raxoft z80test (.tap) against chips/z80.h.
//   z80-programs zex  FILE.com
//   z80-programs z80test FILE.tap
// Shims: CP/M BDOS 2/9 trapped at 0xFE00 (0x0005 JP FE00, 0x0000 = done);
// Spectrum RST 10h (print) and 0x1601 (CHAN-OPEN) trapped, IN (FE) = 0xBF.
// Exit 0 when the program reports success.
#define CHIPS_IMPL
#include "chips/z80.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t mem[1 << 16];
static char text[1 << 16]; static int ntext;
static void put(char c) { if (ntext < (int)sizeof text - 1) text[ntext++] = c; putchar(c); fflush(stdout); }

int main(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s zex|z80test FILE\n", argv[0]); return 2; }
    bool zex = !strcmp(argv[1], "zex");
    FILE* fp = fopen(argv[2], "rb"); if (!fp) { perror(argv[2]); return 2; }
    static uint8_t buf[1 << 17]; size_t n = fread(buf, 1, sizeof buf, fp); fclose(fp);
    z80_t cpu; z80_init(&cpu);
    uint16_t start, done;
    if (zex) {
        memcpy(mem + 0x100, buf, n);
        mem[0] = 0x76; mem[5] = 0xC3; mem[6] = 0x00; mem[7] = 0xFE; mem[0xFE00] = 0xC9;
        cpu.sp = 0xFDFE; start = 0x100; done = 0x0000;
    } else {
        int hdr_start = -1, hdr_len = 0; start = 0;
        for (size_t i = 0; i + 2 <= n;) {
            int len = buf[i] | (buf[i + 1] << 8); uint8_t* b = buf + i + 2; i += 2 + len;
            if (b[0] == 0 && b[1] == 3) { hdr_start = b[14] | (b[15] << 8); hdr_len = b[12] | (b[13] << 8); }
            else if (b[0] == 0xFF && hdr_start >= 0) { memcpy(mem + hdr_start, b + 1, hdr_len); if (!start) start = hdr_start; hdr_start = -1; }
        }
        mem[0x10] = 0xC9; mem[0x1601] = 0xC9;
        done = 0x5B00; mem[done] = 0x76;
        cpu.sp = 0x7FF0; mem[0x7FF0] = done & 0xFF; mem[0x7FF1] = done >> 8;
    }
    uint64_t pins = z80_prefetch(&cpu, start);
    int skip = 0; unsigned long long ticks = 0;
    for (;;) {
        pins = z80_tick(&cpu, pins); ticks++;
        if ((pins & Z80_M1) && (pins & Z80_MREQ) && cpu.step == Z80_M1_T2) {
            uint16_t pc = Z80_GET_ADDR(pins);
            bool trap = false;
            if (pc == done && ticks > 4) break;
            if (zex && pc == 0xFE00) {
                if (cpu.c == 2) put((char)cpu.e);
                else if (cpu.c == 9) for (uint16_t a = cpu.de; mem[a] != '$'; a++) put((char)mem[a]);
                trap = true;
            } else if (!zex && pc == 0x0010) {
                uint8_t c = cpu.a;
                if (skip) skip--;
                else if (c == 23) { skip = 2; put(' '); }
                else if (c == 13) put('\n');
                else if (c == 127) { put('('); put('C'); put(')'); }
                else put((char)c);
                trap = true;
            } else if (!zex && pc == 0x1601) trap = true;
            if (trap) {
                uint16_t ret = mem[cpu.sp] | (mem[(uint16_t)(cpu.sp + 1)] << 8);
                cpu.sp += 2;
                pins = z80_prefetch(&cpu, ret);
                continue;
            }
        }
        if (pins & Z80_HALT) break;
        uint16_t addr = Z80_GET_ADDR(pins);
        if (pins & Z80_MREQ) {
            if (pins & Z80_RD) { Z80_SET_DATA(pins, mem[addr]); }
            else if (pins & Z80_WR) mem[addr] = Z80_GET_DATA(pins);
        }
        else if (pins & Z80_IORQ) {
            if (pins & Z80_RD) { Z80_SET_DATA(pins, ((addr & 0xFF) == 0xFE && !zex) ? 0xBF : 0xFF); }
        }
    }
    text[ntext] = 0;
    printf("\n[ticks %llu]\n", ticks);
    if (zex) return (strstr(text, "Tests complete") && !strstr(text, "ERROR")) ? 0 : 1;
    return strstr(text, "all tests passed") ? 0 : 1;
}
