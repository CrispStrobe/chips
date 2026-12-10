// Shared line reader for the SingleStepTests harnesses (input from sst_feed.mjs).
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#define SST_MAX_RAM 64
#define SST_MAX_CYC 256
#define SST_MAX_REGS 32
typedef struct { int regs[SST_MAX_REGS]; int nram; int ram[SST_MAX_RAM][2]; } sst_state_t;
typedef struct {
    int file, index;
    sst_state_t in, out;
    int ncyc; int cyc[SST_MAX_CYC][3];
    int nports; int ports[16][3];
} sst_vec_t;

static char sst_header[4096];
// returns 1 on a vector, 2 on a '# FILE/EMPTY' header (in sst_header), 0 on EOF
static int sst_next_int(int* v) {
    int c = getchar();
    while (c == ' ') c = getchar();
    if (c == '\n' || c == EOF) return 0;
    int neg = 0, n = 0;
    if (c == '-') { neg = 1; c = getchar(); }
    while (c >= '0' && c <= '9') { n = n * 10 + (c - '0'); c = getchar(); }
    if (c == '\n') ungetc(c, stdin);
    *v = neg ? -n : n;
    return 1;
}
static bool sst_read_state(sst_state_t* s, int nregs) {
    for (int i = 0; i < nregs; i++) if (!sst_next_int(&s->regs[i])) return false;
    if (!sst_next_int(&s->nram)) return false;
    if (s->nram > SST_MAX_RAM) { fprintf(stderr, "too much ram\n"); exit(3); }
    for (int i = 0; i < s->nram; i++) { sst_next_int(&s->ram[i][0]); sst_next_int(&s->ram[i][1]); }
    return true;
}
static int sst_read(sst_vec_t* v, int nregs) {
    int c = getchar();
    if (c == EOF) return 0;
    if (c == '#') {
        if (!fgets(sst_header, sizeof(sst_header), stdin)) return 0;
        sst_header[strcspn(sst_header, "\n")] = 0;
        return 2;
    }
    ungetc(c, stdin);
    sst_next_int(&v->file); sst_next_int(&v->index);
    sst_read_state(&v->in, nregs);
    sst_read_state(&v->out, nregs);
    sst_next_int(&v->ncyc);
    if (v->ncyc > SST_MAX_CYC) { fprintf(stderr, "too many cycles\n"); exit(3); }
    for (int i = 0; i < v->ncyc; i++) for (int j = 0; j < 3; j++) sst_next_int(&v->cyc[i][j]);
    sst_next_int(&v->nports);
    for (int i = 0; i < v->nports; i++) for (int j = 0; j < 3; j++) sst_next_int(&v->ports[i][j]);
    c = getchar(); // newline
    return 1;
}

// per-file bookkeeping + summary
typedef struct { char name[512]; int n, pass, reg_fail, ram_fail, cyc_fail, bus_fail; char first[1024]; } sst_file_t;
static void sst_file_report(sst_file_t* f) {
    if (!f->n) return;
    printf("%s\t%d\t%d\t%d\t%d\t%d\t%d\t%s\n", f->name, f->n, f->pass, f->reg_fail, f->ram_fail, f->cyc_fail, f->bus_fail, f->first);
    fflush(stdout);
}
