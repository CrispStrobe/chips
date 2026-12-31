/*
    bw-chips.c -- thin WebAssembly API over floooh/chips' Amstrad CPC and
    Commodore 64 system emulators (systems/cpc.h, systems/c64.h).

    Written for Brickwright. This file is an addition to the chips sources
    and is distributed under the same zlib licence (see ../LICENSE).
    Upstream chips sources are used unmodified except for the local changes
    listed in web/NOTICE.

    NO ROM IMAGES ARE INCLUDED. All system ROMs are passed in at runtime.

    ## Machines

        BW_MACHINE_CPC6128 = 1   rom0 = OS (16 KB), rom1 = BASIC (16 KB),
                                 rom2 = AMSDOS (16 KB) or size 0 for "no AMSDOS"
                                 (upper ROM slot 7 then mirrors BASIC, which is
                                 what an unpopulated slot does on real hardware)
        BW_MACHINE_C64     = 2   rom0 = KERNAL (8 KB), rom1 = BASIC (8 KB),
                                 rom2 = CHARACTER ROM (4 KB).
                                 BASIC / CHAR may be size 0 (filled with zeros).
        BW_MACHINE_CPC464  = 3   rom0 = OS, rom1 = BASIC (rom2 ignored)

    ## Exported API (all functions are prefixed with '_' on the Module object)

    Lifecycle
        bw_t* bw_create(int machine,
                        const uint8_t* rom0, int rom0_size,
                        const uint8_t* rom1, int rom1_size,
                        const uint8_t* rom2, int rom2_size,
                        int audio_sample_rate)        // 0 -> 44100
            Returns a handle, or 0 on error (see bw_last_error()).
            ROM bytes are copied; the caller may free them afterwards.
        void        bw_destroy(bw_t* h)
        void        bw_reset(bw_t* h)
        int         bw_machine(bw_t* h)
        const char* bw_last_error(void)               // NUL-terminated C string

    Running
        uint32_t bw_exec(bw_t* h, uint32_t micro_seconds)
            Runs the emulator; returns the number of CPU clock ticks executed.
            Stops early if a breakpoint / single step hit (see bw_stopped()).

    Video (framebuffer holds 8-bit palette indices)
        uint8_t*  bw_fb_ptr(bw_t* h)
        int       bw_fb_width(bw_t* h), bw_fb_height(bw_t* h)   // full buffer
        int       bw_screen_x/y/width/height(bw_t* h)            // visible rect
        uint32_t* bw_palette_ptr(bw_t* h)  // RGBA8 (bytes R,G,B,A in memory)
        int       bw_palette_count(bw_t* h)
        uint8_t*  bw_rgba(bw_t* h)
            Converts the visible rect to RGBA8 (screen_width * screen_height * 4
            bytes) in an internal buffer and returns a pointer to it -- ready
            for `new ImageData(new Uint8ClampedArray(HEAPU8.buffer, p, n), w, h)`.
            CPC: 768x272, pixels are 1:2 (stretch the canvas 2x vertically).
            C64: 392x272 (VIC-II PAL visible area), square-ish pixels.

    Input (chips key codes: ASCII for printable keys, plus specials:
           0x20 space, 0x08 left, 0x09 right, 0x0A down, 0x0B up, 0x0D return,
           0x01 delete, 0x03 escape/RUN-STOP, 0x0C clr/home, 0xF1.. F-keys;
           C64 extras: 0x0E ctrl, 0x0F C=, 0xFF restore, 0x02 clr, 0x10 inst.
           CPC: lowercase letters are unshifted, uppercase = shift+letter.
           C64: uppercase letters are unshifted (PETSCII), lowercase = shift.)
        void bw_key_down(bw_t* h, int key), bw_key_up(bw_t* h, int key)
        void bw_joystick(bw_t* h, int mask1, int mask2)
            mask bits: 1 up, 2 down, 4 left, 8 right, 16 fire.
            CPC: mask1 = joystick 0 (mask2 ignored); joystick type is set to
            digital on first use. C64: port 1 / port 2.
        uint16_t bw_kbd_scan(bw_t* h, int line_or_column_mask)
            Debug helper: the keyboard matrix as the hardware would read it.
            CPC: arg = column (row-select) mask, returns pressed-line mask.
            C64: arg = line mask (CIA1 PA side), returns pressed-column mask.
            (Bits set = key pressed, i.e. NOT inverted like the hardware port.)

    Memory (CPU view, 16-bit address space)
        int  bw_mem_read(bw_t* h, int addr)
             Reads what the CPU would read (ROM where ROM is paged in; on the
             CPC the lower ROM covers &0000-&3FFF while enabled -- use
             bw_ram_ptr() to inspect the RAM underneath).
             C64: $D800-$DBFF reads colour RAM when I/O is mapped; other I/O
             registers are not readable through this call.
        void bw_mem_write(bw_t* h, int addr, int value)
             Writes go to RAM (also "RAM behind ROM"). C64: $D800-$DBFF writes
             colour RAM when I/O is mapped.
        void bw_mem_read_range(bw_t* h, int addr, uint8_t* dst, int len)
        void bw_mem_write_range(bw_t* h, int addr, const uint8_t* src, int len)
        uint8_t* bw_ram_ptr(bw_t* h)   // raw RAM: C64 64 KB, CPC 8x16 KB banks
        int      bw_ram_size(bw_t* h)

    Program loading
        int bw_quickload(bw_t* h, const uint8_t* data, int size, int start)
            C64: .PRG (2-byte load address + data). Sets the BASIC pointers
                 ($2D/$2F/$31/$33/$AE) to the end address, so a BASIC PRG at
                 $0801 can then be started with bw_c64_basic_run().
                 'start' != 0: types RUN<Return> into the keyboard buffer.
            CPC: SNA snapshot ("MV - SNA") or AMSDOS .BIN (128-byte header).
                 'start' != 0 (BIN only): types CALL &xxxx into the BASIC line
                 buffer and presses Return (BASIC must be at the Ready prompt).
            Returns 1 on success, 0 on failure.
        void bw_c64_basic_run(bw_t* h)              // RUN<Return> via keybuf
        void bw_c64_basic_sys(bw_t* h, int addr)    // SYS addr<Return>
        void bw_cpc_basic_set_end(bw_t* h, int end_addr)
            After writing a tokenized Locomotive BASIC program with
            bw_mem_write_range() at &0170 (byte &016F must be 0), sets the
            program-end / variables / arrays / free-space pointers
            (6128: &AE66/&AE68/&AE6A/&AE6C, 464: &AE83/&AE85/&AE87/&AE89).
            NOTE: these addresses are the commonly documented ones and were
            NOT verified against a real ROM in this build's tests.
        void bw_cpc_basic_command(bw_t* h, const char* cmd)
            Writes up to 64 chars (e.g. "RUN") into the BASIC edit line buffer
            and presses Return -- the same trick chips' cpc_quickload uses.
            BASIC must be waiting at the Ready prompt.
        int  bw_cpc_insert_disc(bw_t* h, const uint8_t* dsk, int size)  // .DSK
        int  bw_cpc_copy_disc(bw_t* h, uint8_t* dst, int capacity)
            Return DSK byte count, 0 for no disc, or -1 during a transfer.
            Pass NULL to query size. A short buffer receives no data.
        void bw_cpc_remove_disc(bw_t* h)
        int  bw_cpc_set_upper_rom(bw_t* h, int slot, const uint8_t* rom, int size)
            Installs a 16 KiB upper ROM in slot 0..15 (size 0 removes it).
            Installed slots map their own ROM; others keep the classic
            selection (7 = AMSDOS, otherwise BASIC). Needs a CPC 6128.

    Audio (mono float samples in -1..+1)
        float* bw_audio_ptr(bw_t* h)
        int    bw_audio_count(bw_t* h)   // samples available
        void   bw_audio_clear(bw_t* h)   // consume them (call after reading)
            Buffer holds up to BW_AUDIO_BUF samples; older samples are dropped
            when JS does not drain it.

    CPU / debugger
        int  bw_cpu_reg(bw_t* h, int reg)
            Z80 (CPC): 0 PC, 1 SP, 2 AF, 3 BC, 4 DE, 5 HL, 6 IX, 7 IY, 8 AF',
                       9 BC', 10 DE', 11 HL', 12 IR, 13 IM, 14 IFF1|IFF2<<1
            6502 (C64): 0 PC, 1 S, 2 P, 3 A, 4 X, 5 Y
            PC is the CPU's internal program counter (may point past the
            opcode being executed); use bw_cpu_op_pc for the debugger view.
        int  bw_cpu_op_pc(bw_t* h)
            Address of the instruction that started most recently; only
            updated while a breakpoint or step is armed (-1 before the first
            one). After a stop it is the address of the instruction that is
            about to execute.
        void bw_set_breakpoint(bw_t* h, int addr)   // -1 clears
        void bw_step(bw_t* h)          // next bw_exec stops at next instruction
        int  bw_stopped(bw_t* h)       // 1 if last bw_exec stopped early
*/
#define CHIPS_IMPL
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <emscripten.h>

#include "chips/chips_common.h"
#include "chips/z80.h"
#include "chips/m6502.h"
#include "chips/ay38910.h"
#include "chips/i8255.h"
#include "chips/mc6845.h"
#include "chips/am40010.h"
#include "chips/upd765.h"
#include "chips/m6522.h"
#include "chips/m6526.h"
#include "chips/m6569.h"
#include "chips/m6581.h"
#include "chips/kbd.h"
#include "chips/mem.h"
#include "chips/clk.h"
#include "chips/fdd.h"
#include "chips/fdd_cpc.h"
#include "systems/cpc.h"
#include "systems/c1530.h"
#include "systems/c1541.h"
#include "systems/c64.h"

#define API EMSCRIPTEN_KEEPALIVE

enum { BW_MACHINE_CPC6128 = 1, BW_MACHINE_C64 = 2, BW_MACHINE_CPC464 = 3 };
#define BW_AUDIO_BUF (8192)

typedef struct {
    uint8_t* data;
    int length, position, capacity;
    uint8_t logical, secondary;
    uint8_t name[17];
    bool writing, failed, command, direct;
} bw_c64_stream_t;

typedef struct {
    int machine;
    bool is_cpc;
    union {
        cpc_t cpc;
        c64_t c64;
    } sys;
    // debugger state
    bool stopped;
    bool step;
    int breakpoint;     // -1: none
    int op_pc;          // -1: not tracked
    bool in_op_boundary;
    bool drive8_load;
    bool load_pending;
    bool save_pending;
    bool open_pending;
    uint8_t input_file, output_file, closing_file, dos_file;
    bool closing_drive;
    int close_error;
    uint8_t dos_text[64];
    int dos_length, dos_position;
    bw_c64_stream_t streams[10];
    // audio ring (linear, drained by JS)
    int audio_count;
    float audio[BW_AUDIO_BUF];
    // RGBA conversion buffer
    uint8_t* rgba;
    size_t rgba_size;
} bw_t;

static char bw_err[128];
static void bw_set_err(const char* msg) {
    strncpy(bw_err, msg, sizeof(bw_err) - 1);
    bw_err[sizeof(bw_err) - 1] = 0;
}

API const char* bw_last_error(void) { return bw_err; }

static void bw_audio_cb(const float* samples, int num_samples, void* user_data) {
    bw_t* h = (bw_t*) user_data;
    if (num_samples > BW_AUDIO_BUF) {
        samples += num_samples - BW_AUDIO_BUF;
        num_samples = BW_AUDIO_BUF;
    }
    if (h->audio_count + num_samples > BW_AUDIO_BUF) {
        // drop oldest samples
        int drop = h->audio_count + num_samples - BW_AUDIO_BUF;
        memmove(h->audio, h->audio + drop, (size_t)(h->audio_count - drop) * sizeof(float));
        h->audio_count -= drop;
    }
    memcpy(h->audio + h->audio_count, samples, (size_t)num_samples * sizeof(float));
    h->audio_count += num_samples;
}

// C64 KERNAL file workspace. Keep its tables in sync so native channels
// and KERNAL routines can still inspect the logical files.
enum {
    BW_C64_STATUS = 0x90, BW_C64_FILE_COUNT = 0x98, BW_C64_INPUT = 0x99, BW_C64_OUTPUT = 0x9A,
    BW_C64_LOGICAL = 0x259, BW_C64_DEVICE = 0x263, BW_C64_SECONDARY = 0x26D
};
static int bw_c64_file_index(const uint8_t* ram, int logical) {
    for (int i = 0; i < ram[BW_C64_FILE_COUNT] && i < 10; i++) {
        if (ram[BW_C64_LOGICAL + i] == logical) return i;
    }
    return -1;
}
static bw_c64_stream_t* bw_c64_stream(bw_t* h, int logical) {
    for (int i = 0; i < 10; i++) {
        if (h->streams[i].data && h->streams[i].logical == logical) return &h->streams[i];
    }
    return NULL;
}
static void bw_c64_remove_stream(bw_t* h, bw_c64_stream_t* stream) {
    uint8_t* ram = h->sys.c64.ram;
    const int index = bw_c64_file_index(ram, stream->logical);
    if (index >= 0 && ram[BW_C64_DEVICE + index] == 8 && ram[BW_C64_FILE_COUNT] <= 10) {
        const int last = --ram[BW_C64_FILE_COUNT];
        ram[BW_C64_LOGICAL + index] = ram[BW_C64_LOGICAL + last];
        ram[BW_C64_DEVICE + index] = ram[BW_C64_DEVICE + last];
        ram[BW_C64_SECONDARY + index] = ram[BW_C64_SECONDARY + last];
    }
    if (h->input_file == stream->logical) {
        h->input_file = 0;
        if (ram[BW_C64_INPUT] == 8) ram[BW_C64_INPUT] = 0;
    }
    if (h->output_file == stream->logical) {
        h->output_file = 0;
        if (ram[BW_C64_OUTPUT] == 8) ram[BW_C64_OUTPUT] = 3;
    }
    free(stream->data);
    *stream = (bw_c64_stream_t){0};
}
static void bw_c64_clear_streams(bw_t* h) {
    if (h->is_cpc) return;
    for (int i = 0; i < 10; i++) {
        if (h->streams[i].data) bw_c64_remove_stream(h, &h->streams[i]);
    }
}
static void bw_c64_io_return(c64_t* s, int value, bool error) {
    const uint8_t flags = s->cpu.P & ~(M6502_CF | M6502_NF | M6502_ZF);
    m6502_set_a(&s->cpu, (uint8_t)value);
    m6502_set_p(&s->cpu, flags | (error ? M6502_CF : 0) |
        (value == 0 ? M6502_ZF : 0) | (value & M6502_NF));
    M6502_SET_DATA(s->pins, 0x60);  // return through the guest's own stack
}
// A command-channel CLOSE releases readers and gives the host each writer
// while the guest remains stopped at the original CLOSE call.
static void bw_c64_next_drive_close(bw_t* h) {
    for (int i = 0; i < 10; i++) {
        bw_c64_stream_t* stream = &h->streams[i];
        if (!stream->data || stream->command) continue;
        if (stream->writing) {
            h->closing_file = stream->logical;
            h->stopped = true;
            return;
        }
        bw_c64_remove_stream(h, stream);
    }
    h->closing_drive = false;
    h->sys.c64.ram[BW_C64_STATUS] = h->close_error ? 1 : 0;
    bw_c64_io_return(&h->sys.c64, h->close_error, h->close_error != 0);
}
static bool bw_c64_stream_write(bw_c64_stream_t* stream, uint8_t byte) {
    // At most 664 data blocks on a newly formatted 35-track disk.
    const int limit = 664 * 254;
    if (stream->failed) return false;
    if (stream->length == limit) {
        stream->failed = true;
        return false;
    }
    if (stream->length == stream->capacity) {
        const int doubled = stream->capacity * 2;
        const int capacity = doubled < limit ? doubled : limit;
        uint8_t* data = realloc(stream->data, (size_t)capacity);
        if (!data) {
            stream->failed = true;
            return false;
        }
        stream->data = data;
        stream->capacity = capacity;
    }
    stream->data[stream->length++] = byte;
    return true;
}
static void bw_c64_set_dos_text(bw_t* h, const uint8_t* text, int length) {
    if (length <= 0 || length > (int)sizeof(h->dos_text)) return;
    memcpy(h->dos_text, text, (size_t)length);
    h->dos_length = length;
    h->dos_position = 0;
}
static void bw_c64_dos_ready(bw_t* h) {
    static const char message[] = "73,CRISPEMU DRIVE,00,00\r";
    bw_c64_set_dos_text(h, (const uint8_t*)message, (int)sizeof(message) - 1);
}
static uint8_t bw_c64_read_status(bw_t* h) {
    if (h->dos_position >= h->dos_length) {
        static const char ok[] = "00,OK,00,00\r";
        bw_c64_set_dos_text(h, (const uint8_t*)ok, (int)sizeof(ok) - 1);
    }
    const uint8_t value = h->dos_text[h->dos_position++];
    h->sys.c64.ram[BW_C64_STATUS] = h->dos_position == h->dos_length ? 0x40 : 0;
    return value;
}
static void bw_c64_stream_entry(bw_t* h, int pc) {
    c64_t* s = &h->sys.c64;
    uint8_t* ram = s->ram;
    bw_c64_stream_t* stream;
    switch (pc) {
        case 0xF34A:  // OPEN
            if (ram[0xBA] == 8) {
                h->open_pending = true;
                h->stopped = true;
            }
            break;
        case 0xF291:  // CLOSE
            stream = bw_c64_stream(h, s->cpu.A);
            if (stream && stream->writing && !stream->command) {
                h->closing_file = stream->logical;
                h->stopped = true;
            } else if (stream && stream->command) {
                bw_c64_remove_stream(h, stream);
                h->closing_drive = true;
                h->close_error = 0;
                bw_c64_next_drive_close(h);
            } else if (stream) {
                bw_c64_remove_stream(h, stream);
                bw_c64_io_return(s, 0, false);
            }
            break;
        case 0xF20E:  // CHKIN
            stream = bw_c64_stream(h, s->cpu.X);
            if (stream && stream->writing && !stream->command) bw_c64_io_return(s, 6, true);
            else if (stream) {
                h->input_file = s->cpu.X;
                ram[BW_C64_INPUT] = 8;
                ram[BW_C64_STATUS] = 0;
                bw_c64_io_return(s, 0, false);
            }
            break;
        case 0xF250:  // CHKOUT
            stream = bw_c64_stream(h, s->cpu.X);
            if (stream && !stream->writing) bw_c64_io_return(s, 7, true);
            else if (stream) {
                h->output_file = s->cpu.X;
                ram[BW_C64_OUTPUT] = 8;
                ram[BW_C64_STATUS] = 0;
                bw_c64_io_return(s, 0, false);
            }
            break;
        case 0xF1CA:  // CHROUT
            stream = ram[BW_C64_OUTPUT] == 8 ? bw_c64_stream(h, h->output_file) : NULL;
            if (stream) {
                const uint8_t byte = s->cpu.A;
                if (stream->command && byte == 13) {
                    h->dos_file = stream->logical;
                    h->stopped = true;
                } else if (stream->command) {
                    if (stream->length < stream->capacity) stream->data[stream->length++] = byte;
                    else stream->failed = true;
                    bw_c64_io_return(s, byte, false);
                } else {
                    const bool written = bw_c64_stream_write(stream, byte);
                    ram[BW_C64_STATUS] = written ? 0 : 1;
                    bw_c64_io_return(s, byte, !written);
                }
            }
            break;
        case 0xF157:  // CHRIN
        case 0xF13E:  // GETIN
            stream = ram[BW_C64_INPUT] == 8 ? bw_c64_stream(h, h->input_file) : NULL;
            if (stream && stream->command) {
                bw_c64_io_return(s, bw_c64_read_status(h), false);
            } else if (stream) {
                const int value = stream->position < stream->length ? stream->data[stream->position++] : 0;
                ram[BW_C64_STATUS] = stream->position == stream->length ? 0x40 : 0;
                bw_c64_io_return(s, value, false);
            }
            break;
        case 0xF333:  // CLRCHN: skip native UNTALK and UNLISTEN for virtual channels
            if (h->input_file && ram[BW_C64_INPUT] == 8) ram[BW_C64_INPUT] = 0;
            if (h->output_file && ram[BW_C64_OUTPUT] == 8) ram[BW_C64_OUTPUT] = 3;
            h->input_file = h->output_file = 0;
            break;
        case 0xF32F:  // CLALL: close virtual files before the native reset
            bw_c64_clear_streams(h);
            break;
    }
}

static void bw_debug_cb(void* user_data, uint64_t pins) {
    bw_t* h = (bw_t*) user_data;
    bool boundary;
    if (h->is_cpc) {
        boundary = z80_opdone(&h->sys.cpc.cpu);
    } else {
        boundary = 0 != (pins & M6502_SYNC);
    }
    const int pc = (int)(pins & 0xFFFF);
    if (boundary && h->drive8_load && pc >= 0xF000 && pc < 0xF400 &&
        !(pins & M6502_RDY) && (h->sys.c64.cpu_port & C64_CPUPORT_HIRAM))
        bw_c64_stream_entry(h, pc);
    // Wait until the CPU can consume the opcode. The VIC can hold a
    // fetch pending for several ticks through RDY.
    if (boundary && h->drive8_load && (pc == 0xFFD5 || pc == 0xFFD8) && !(pins & M6502_RDY)) {
        c64_t* s = &h->sys.c64;
        if ((s->cpu_port & C64_CPUPORT_HIRAM) && s->ram[0xBA] == 8) {
            h->load_pending = pc == 0xFFD5 && s->cpu.A <= 1 &&
                s->ram[0x330] == 0xA5 && s->ram[0x331] == 0xF4;
            h->save_pending = pc == 0xFFD8 &&
                s->ram[0x332] == 0xED && s->ram[0x333] == 0xF5;
            if (h->load_pending || h->save_pending) h->stopped = true;
        }
    }
    // only react on the rising edge (Z80 wait states can stretch M1)
    if (boundary && !h->in_op_boundary) {
        h->op_pc = pc;
        if (h->step || (pc == h->breakpoint)) {
            h->step = false;
            h->stopped = true;
        }
    }
    h->in_op_boundary = boundary;
}

static void bw_update_debug_hook(bw_t* h) {
    chips_debug_t* dbg = h->is_cpc ? &h->sys.cpc.debug : &h->sys.c64.debug;
    if (h->step || h->breakpoint >= 0 || h->drive8_load) {
        dbg->callback.func = bw_debug_cb;
        dbg->callback.user_data = h;
        dbg->stopped = &h->stopped;
    } else {
        dbg->callback.func = 0;
        dbg->callback.user_data = 0;
        dbg->stopped = 0;
    }
}

API bw_t* bw_create(int machine,
                    const uint8_t* rom0, int rom0_size,
                    const uint8_t* rom1, int rom1_size,
                    const uint8_t* rom2, int rom2_size,
                    int audio_sample_rate)
{
    bw_err[0] = 0;
    if ((machine != BW_MACHINE_CPC6128) && (machine != BW_MACHINE_C64) && (machine != BW_MACHINE_CPC464)) {
        bw_set_err("unknown machine id");
        return 0;
    }
    bw_t* h = (bw_t*) calloc(1, sizeof(bw_t));
    if (!h) {
        bw_set_err("out of memory");
        return 0;
    }
    h->machine = machine;
    h->is_cpc = (machine != BW_MACHINE_C64);
    h->breakpoint = -1;
    h->op_pc = -1;
    const chips_audio_desc_t audio = {
        .callback = { .func = bw_audio_cb, .user_data = h },
        .sample_rate = audio_sample_rate,
    };
    if (h->is_cpc) {
        if (!rom0 || rom0_size != 0x4000 || !rom1 || rom1_size != 0x4000) {
            bw_set_err("CPC: OS and BASIC ROMs must be 16384 bytes each");
            free(h);
            return 0;
        }
        cpc_desc_t desc = { .audio = audio };
        if (machine == BW_MACHINE_CPC6128) {
            const uint8_t* amsdos = rom1;   // no AMSDOS: slot 7 mirrors BASIC
            if (rom2_size != 0) {
                if (!rom2 || rom2_size != 0x4000) {
                    bw_set_err("CPC: AMSDOS ROM must be 16384 bytes (or size 0)");
                    free(h);
                    return 0;
                }
                amsdos = rom2;
            }
            desc.type = CPC_TYPE_6128;
            desc.roms.cpc6128.os = (chips_range_t){ (void*)rom0, 0x4000 };
            desc.roms.cpc6128.basic = (chips_range_t){ (void*)rom1, 0x4000 };
            desc.roms.cpc6128.amsdos = (chips_range_t){ (void*)amsdos, 0x4000 };
        } else {
            desc.type = CPC_TYPE_464;
            desc.roms.cpc464.os = (chips_range_t){ (void*)rom0, 0x4000 };
            desc.roms.cpc464.basic = (chips_range_t){ (void*)rom1, 0x4000 };
        }
        cpc_init(&h->sys.cpc, &desc);
    } else {
        static uint8_t zeros[0x2000];
        if (!rom0 || rom0_size != 0x2000) {
            bw_set_err("C64: KERNAL ROM must be 8192 bytes");
            free(h);
            return 0;
        }
        if (rom1_size != 0 && (!rom1 || rom1_size != 0x2000)) {
            bw_set_err("C64: BASIC ROM must be 8192 bytes (or size 0)");
            free(h);
            return 0;
        }
        if (rom2_size != 0 && (!rom2 || rom2_size != 0x1000)) {
            bw_set_err("C64: character ROM must be 4096 bytes (or size 0)");
            free(h);
            return 0;
        }
        c64_desc_t desc = {
            .audio = audio,
            .roms = {
                .kernal = { (void*)rom0, 0x2000 },
                .basic = { (void*)(rom1_size ? rom1 : zeros), 0x2000 },
                .chars = { (void*)(rom2_size ? rom2 : zeros), 0x1000 },
            },
        };
        c64_init(&h->sys.c64, &desc);
    }
    return h;
}

API void bw_destroy(bw_t* h) {
    if (!h) return;
    bw_c64_clear_streams(h);
    if (h->is_cpc) cpc_discard(&h->sys.cpc); else c64_discard(&h->sys.c64);
    free(h->rgba);
    free(h);
}

API void bw_reset(bw_t* h) {
    bw_c64_clear_streams(h);
    h->load_pending = h->save_pending = h->open_pending = false;
    h->closing_file = h->dos_file = 0;
    h->closing_drive = false;
    h->close_error = 0;
    if (h->drive8_load) bw_c64_dos_ready(h);
    h->in_op_boundary = false;
    if (h->is_cpc) cpc_reset(&h->sys.cpc); else c64_reset(&h->sys.c64);
}

API int bw_machine(bw_t* h) { return h->machine; }

API uint32_t bw_exec(bw_t* h, uint32_t micro_seconds) {
    if (h->load_pending || h->save_pending || h->open_pending || h->closing_file || h->dos_file) return 0;
    h->stopped = false;
    const uint32_t ticks = h->is_cpc ? cpc_exec(&h->sys.cpc, micro_seconds) : c64_exec(&h->sys.c64, micro_seconds);
    const chips_debug_t* dbg = h->is_cpc ? &h->sys.cpc.debug : &h->sys.c64.debug;
    if (!h->step && (h->breakpoint < 0) && !h->drive8_load && dbg->callback.func) {
        bw_update_debug_hook(h);    // single step finished: remove the per-tick hook again
    }
    return ticks;
}

/*-- video -------------------------------------------------------------------*/
static chips_display_info_t bw_dinfo(bw_t* h) {
    return h->is_cpc ? cpc_display_info(&h->sys.cpc) : c64_display_info(&h->sys.c64);
}
API uint8_t* bw_fb_ptr(bw_t* h) { return (uint8_t*) bw_dinfo(h).frame.buffer.ptr; }
API int bw_fb_width(bw_t* h) { return bw_dinfo(h).frame.dim.width; }
API int bw_fb_height(bw_t* h) { return bw_dinfo(h).frame.dim.height; }
API int bw_screen_x(bw_t* h) { return bw_dinfo(h).screen.x; }
API int bw_screen_y(bw_t* h) { return bw_dinfo(h).screen.y; }
API int bw_screen_width(bw_t* h) { return bw_dinfo(h).screen.width; }
API int bw_screen_height(bw_t* h) { return bw_dinfo(h).screen.height; }
API uint32_t* bw_palette_ptr(bw_t* h) { return (uint32_t*) bw_dinfo(h).palette.ptr; }
API int bw_palette_count(bw_t* h) { return (int)(bw_dinfo(h).palette.size / sizeof(uint32_t)); }

API uint8_t* bw_rgba(bw_t* h) {
    const chips_display_info_t di = bw_dinfo(h);
    const size_t need = (size_t)di.screen.width * (size_t)di.screen.height * 4;
    if (need > h->rgba_size) {
        free(h->rgba);
        h->rgba = (uint8_t*) malloc(need);
        h->rgba_size = h->rgba ? need : 0;
        if (!h->rgba) return 0;
    }
    const uint8_t* fb = (const uint8_t*) di.frame.buffer.ptr;
    const uint32_t* pal = (const uint32_t*) di.palette.ptr;
    const int npal = (int)(di.palette.size / sizeof(uint32_t));
    uint32_t* dst = (uint32_t*) h->rgba;
    for (int y = 0; y < di.screen.height; y++) {
        const uint8_t* src = fb + (size_t)(di.screen.y + y) * (size_t)di.frame.dim.width + di.screen.x;
        for (int x = 0; x < di.screen.width; x++) {
            const uint8_t c = src[x];
            *dst++ = (c < npal) ? pal[c] : 0xFF000000;
        }
    }
    return h->rgba;
}

/*-- input -------------------------------------------------------------------*/
API void bw_key_down(bw_t* h, int key) {
    if (h->is_cpc) cpc_key_down(&h->sys.cpc, key); else c64_key_down(&h->sys.c64, key);
}
API void bw_key_up(bw_t* h, int key) {
    if (h->is_cpc) cpc_key_up(&h->sys.cpc, key); else c64_key_up(&h->sys.c64, key);
}
// Joystick state, bits: 0 up, 1 down, 2 left, 3 right, 4 fire (CPC: the
// first joystick only; C64: mask1 is port 1, mask2 port 2). The state
// reaches the machine directly (CPC: keyboard line 9 through the PSG port;
// C64: CIA-1 ports). The keyboard-joystick emulation is not switched on:
// on the CPC it would turn SPACE and the cursor keys into joystick input.
API void bw_joystick(bw_t* h, int mask1, int mask2) {
    if (h->is_cpc) {
        cpc_joystick(&h->sys.cpc, (uint8_t)mask1);
    } else {
        c64_joystick(&h->sys.c64, (uint8_t)mask1, (uint8_t)mask2);
    }
}
// C64 RESTORE key (wired to the NMI line, not to the keyboard matrix):
// down != 0 presses it, 0 releases it. Same as bw_key_down/up(0xFF).
API void bw_c64_restore(bw_t* h, int down) {
    if (h->is_cpc) return;
    if (down) c64_key_down(&h->sys.c64, C64_KEY_RESTORE);
    else c64_key_up(&h->sys.c64, C64_KEY_RESTORE);
}
API int bw_kbd_scan(bw_t* h, int mask) {
    if (h->is_cpc) return kbd_test_lines(&h->sys.cpc.kbd, (uint16_t)mask);
    return kbd_test_columns(&h->sys.c64.kbd, (uint16_t)mask);
}

/*-- memory ------------------------------------------------------------------*/
API int bw_mem_read(bw_t* h, int addr) {
    const uint16_t a = (uint16_t) addr;
    if (h->is_cpc) return mem_rd(&h->sys.cpc.mem, a);
    c64_t* s = &h->sys.c64;
    if (s->io_mapped && a >= 0xD800 && a < 0xDC00) return s->color_ram[a & 0x3FF] & 0x0F;
    return mem_rd(&s->mem_cpu, a);
}
API void bw_mem_write(bw_t* h, int addr, int value) {
    const uint16_t a = (uint16_t) addr;
    if (h->is_cpc) { mem_wr(&h->sys.cpc.mem, a, (uint8_t)value); return; }
    c64_t* s = &h->sys.c64;
    if (s->io_mapped && a >= 0xD800 && a < 0xDC00) { s->color_ram[a & 0x3FF] = (uint8_t)value; return; }
    mem_wr(&s->mem_cpu, a, (uint8_t)value);
}
API void bw_mem_read_range(bw_t* h, int addr, uint8_t* dst, int len) {
    for (int i = 0; i < len; i++) dst[i] = (uint8_t) bw_mem_read(h, addr + i);
}
API void bw_mem_write_range(bw_t* h, int addr, const uint8_t* src, int len) {
    for (int i = 0; i < len; i++) bw_mem_write(h, addr + i, src[i]);
}
API uint8_t* bw_ram_ptr(bw_t* h) {
    return h->is_cpc ? &h->sys.cpc.ram[0][0] : h->sys.c64.ram;
}
API int bw_ram_size(bw_t* h) {
    return h->is_cpc ? (int)sizeof(h->sys.cpc.ram) : (int)sizeof(h->sys.c64.ram);
}

/*-- program loading ---------------------------------------------------------*/
API int bw_quickload(bw_t* h, const uint8_t* data, int size, int start) {
    if (!data || size <= 0) return 0;
    const chips_range_t r = { (void*)data, (size_t)size };
    if (h->is_cpc) return cpc_quickload(&h->sys.cpc, r, start != 0) ? 1 : 0;
    if (!c64_quickload(&h->sys.c64, r)) return 0;
    if (start) c64_basic_run(&h->sys.c64);
    return 1;
}
/* Host service for C64 KERNAL LOAD, VERIFY and SAVE. The guest still
   executes its own JSR and pulls its own return address with the RTS below. */
API void bw_c64_drive8_load(bw_t* h, int enable) {
    if (h->is_cpc || h->load_pending || h->save_pending || h->open_pending || h->closing_file || h->dos_file) return;
    bw_c64_clear_streams(h);
    h->drive8_load = enable != 0;
    if (enable) bw_c64_dos_ready(h);
    bw_update_debug_hook(h);
}
API int bw_c64_load_pending(bw_t* h) { return h->load_pending ? 1 : 0; }
API int bw_c64_load_result(bw_t* h, const uint8_t* data, int length, int address, int error) {
    if (!h->load_pending || h->is_cpc) return 0;
    if (!error && (!data || length <= 0 || address < 0 || address >= 65536 || length > 65536 - address))
        return 0;
    c64_t* s = &h->sys.c64;
    const uint8_t flags = s->cpu.P & ~M6502_CF;
    bool mismatch = false;
    if (error) {
        m6502_set_a(&s->cpu, (uint8_t)error);
        m6502_set_p(&s->cpu, flags | M6502_CF);
    } else {
        if (s->cpu.A == 1) {
            mismatch = memcmp(s->ram + address, data, (size_t)length) != 0;
            // READST reports serial end of information and a compare error.
            s->ram[0x90] = mismatch ? 0x50 : 0x40;
        } else {
            memcpy(s->ram + address, data, (size_t)length);
            s->ram[0x90] = 0;
        }
        const int end = address + length;
        m6502_set_x(&s->cpu, (uint8_t)end);
        m6502_set_y(&s->cpu, (uint8_t)(end >> 8));
        m6502_set_a(&s->cpu, 0);
        m6502_set_p(&s->cpu, flags);
    }
    M6502_SET_DATA(s->pins, 0x60);   // RTS in the fetched instruction slot
    h->load_pending = false;
    return mismatch ? 2 : 1;
}

API int bw_c64_save_pending(bw_t* h) { return h->save_pending ? 1 : 0; }
API void bw_c64_save_result(bw_t* h, int error) {
    if (!h->save_pending || h->is_cpc) return;
    c64_t* s = &h->sys.c64;
    const uint8_t flags = s->cpu.P & ~M6502_CF;
    m6502_set_a(&s->cpu, (uint8_t)error);
    m6502_set_p(&s->cpu, error ? flags | M6502_CF : flags);
    s->ram[0x90] = error ? 1 : 0;
    M6502_SET_DATA(s->pins, 0x60);
    h->save_pending = false;
}

API int bw_c64_open_pending(bw_t* h) { return h->open_pending ? 1 : 0; }
static int bw_c64_finish_open(bw_t* h, const uint8_t* data, int length, int error, bool writing, bool command) {
    if (!h->open_pending || h->is_cpc) return 5;
    c64_t* s = &h->sys.c64;
    uint8_t* ram = s->ram;
    const int logical = ram[0xB8];
    const int secondary = ram[0xB9];
    const int count = ram[BW_C64_FILE_COUNT];
    if (!logical) error = 6;
    else if (bw_c64_file_index(ram, logical) >= 0) error = 2;
    else if (count >= 10) error = 1;
    bw_c64_stream_t* stream = NULL;
    if (!error) {
        for (int i = 0; i < 10; i++) {
            if (h->streams[i].data) {
                const bw_c64_stream_t* existing = &h->streams[i];
                if (existing->secondary == secondary ||
                    (writing && data && length > 0 && length <= 16 && existing->writing &&
                        existing->name[length] == 0 && memcmp(existing->name, data, (size_t)length) == 0))
                    error = 2;
            } else if (!stream) stream = &h->streams[i];
        }
    }
    if (!error && (!stream || length < 0 || length > 206114 || (length && !data) ||
        (writing && !command && (length < 1 || length > 16)))) error = 5;
    if (!error) {
        const int capacity = command ? 64 : writing ? 256 : length ? length : 1;
        stream->data = malloc((size_t)capacity);
        if (!stream->data) error = 5;
        else stream->capacity = capacity;
    }
    if (!error) {
        if (writing) {
            if (length) memcpy(stream->name, data, (size_t)length);
            stream->writing = true;
            stream->command = command;
        } else {
            if (length) memcpy(stream->data, data, (size_t)length);
            stream->length = length;
        }
        stream->logical = (uint8_t)logical;
        stream->secondary = (uint8_t)secondary;
        ram[BW_C64_LOGICAL + count] = (uint8_t)logical;
        ram[BW_C64_DEVICE + count] = 8;
        ram[BW_C64_SECONDARY + count] = (uint8_t)(secondary | 0x60);
        ram[BW_C64_FILE_COUNT]++;
        ram[BW_C64_STATUS] = 0;
    }
    bw_c64_io_return(s, error, error != 0);
    h->open_pending = false;
    return error;
}

API int bw_c64_open_result(bw_t* h, const uint8_t* data, int length, int error) {
    return bw_c64_finish_open(h, data, length, error, false, false);
}
API int bw_c64_open_writer(bw_t* h, const uint8_t* name, int length) {
    return bw_c64_finish_open(h, name, length, 0, true, false);
}
API int bw_c64_open_command(bw_t* h) {
    return bw_c64_finish_open(h, NULL, 0, 0, true, true);
}
API int bw_c64_open_buffer(bw_t* h) {
    const uint8_t zeroes[256] = {0};
    const int logical = h->sys.c64.ram[0xB8];
    const int error = bw_c64_finish_open(h, zeroes, sizeof(zeroes), 0, false, false);
    if (!error) bw_c64_stream(h, logical)->direct = true;
    return error;
}

// Load or reposition an open direct-access buffer by its secondary address.
API int bw_c64_buffer(bw_t* h, int secondary, const uint8_t* block, int position) {
    if (h->is_cpc || position < 0 || position >= 256) return 30;
    for (int i = 0; i < 10; i++) {
        bw_c64_stream_t* stream = &h->streams[i];
        if (!stream->data || !stream->direct || stream->secondary != secondary) continue;
        if (block) memcpy(stream->data, block, 256);
        stream->position = position;
        return 0;
    }
    return 70;
}

API void bw_c64_dos_status(bw_t* h, const uint8_t* text, int length) {
    if (!h->is_cpc && text) bw_c64_set_dos_text(h, text, length);
}
API int bw_c64_dos_pending(bw_t* h) { return h->dos_file; }
API const uint8_t* bw_c64_dos_command(bw_t* h) {
    bw_c64_stream_t* stream = h->dos_file ? bw_c64_stream(h, h->dos_file) : NULL;
    return stream ? stream->data : NULL;
}
API int bw_c64_dos_size(bw_t* h) {
    bw_c64_stream_t* stream = h->dos_file ? bw_c64_stream(h, h->dos_file) : NULL;
    return stream && !stream->failed ? stream->length : -1;
}
API void bw_c64_dos_done(bw_t* h) {
    bw_c64_stream_t* stream = h->dos_file ? bw_c64_stream(h, h->dos_file) : NULL;
    if (!stream) return;
    stream->length = 0;
    stream->failed = false;
    h->dos_file = 0;
    h->sys.c64.ram[BW_C64_STATUS] = 0;
    bw_c64_io_return(&h->sys.c64, 13, false);
}
API int bw_c64_dos_data_files(bw_t* h, int close) {
    int count = 0;
    if (h->is_cpc) return 0;
    for (int i = 0; i < 10; i++) {
        bw_c64_stream_t* stream = &h->streams[i];
        if (stream->data && !stream->command) {
            count++;
            if (close) bw_c64_remove_stream(h, stream);
        }
    }
    return count;
}
API int bw_c64_writer_open(bw_t* h, int logical) {
    bw_c64_stream_t* stream = h->is_cpc ? NULL : bw_c64_stream(h, logical);
    return stream && stream->writing && !stream->command;
}
API int bw_c64_close_pending(bw_t* h) { return h->closing_file; }
API const uint8_t* bw_c64_close_name(bw_t* h) {
    bw_c64_stream_t* stream = h->closing_file ? bw_c64_stream(h, h->closing_file) : NULL;
    return stream ? stream->name : NULL;
}
API const uint8_t* bw_c64_close_data(bw_t* h) {
    bw_c64_stream_t* stream = h->closing_file ? bw_c64_stream(h, h->closing_file) : NULL;
    return stream ? stream->data : NULL;
}
API int bw_c64_close_size(bw_t* h) {
    bw_c64_stream_t* stream = h->closing_file ? bw_c64_stream(h, h->closing_file) : NULL;
    return stream && !stream->failed ? stream->length : -1;
}
API void bw_c64_close_result(bw_t* h, int error) {
    bw_c64_stream_t* stream = h->closing_file ? bw_c64_stream(h, h->closing_file) : NULL;
    if (!stream) return;
    bw_c64_remove_stream(h, stream);
    h->closing_file = 0;
    if (h->closing_drive) {
        if (!h->close_error) h->close_error = error;
        bw_c64_next_drive_close(h);
    } else {
        h->sys.c64.ram[BW_C64_STATUS] = error ? 1 : 0;
        bw_c64_io_return(&h->sys.c64, error, error != 0);
    }
}

API void bw_c64_basic_run(bw_t* h) { if (!h->is_cpc) c64_basic_run(&h->sys.c64); }
API void bw_c64_basic_sys(bw_t* h, int addr) { if (!h->is_cpc) c64_basic_syscall(&h->sys.c64, (uint16_t)addr); }

API void bw_cpc_basic_set_end(bw_t* h, int end_addr) {
    if (!h->is_cpc) return;
    const uint16_t base = (h->sys.cpc.type == CPC_TYPE_464) ? 0xAE83 : 0xAE66;
    for (int i = 0; i < 4; i++) {
        mem_wr16(&h->sys.cpc.mem, (uint16_t)(base + 2 * i), (uint16_t)end_addr);
    }
}
API void bw_cpc_basic_command(bw_t* h, const char* cmd) {
    if (!h->is_cpc || !cmd) return;
    uint16_t line_buf = (h->sys.cpc.type == CPC_TYPE_464) ? 0xACA4 : 0xAC8A;
    for (int i = 0; cmd[i] && i < 64; i++) mem_wr(&h->sys.cpc.mem, line_buf++, (uint8_t)cmd[i]);
    mem_wr(&h->sys.cpc.mem, line_buf, 0);
    cpc_key_down(&h->sys.cpc, 0x0D);
    cpc_key_up(&h->sys.cpc, 0x0D);
}
/* Validate the complete layout before the core ejects the current disc.
   The controller stores sector offsets into its copy of this exact image. */
static bool bw_cpc_valid_dsk(const uint8_t* dsk, int size) {
    if (!dsk || size <= 256 || size > FDD_MAX_DISC_SIZE) return false;
    const bool extended = memcmp(dsk, "EXTENDED", 8) == 0;
    if (!extended && memcmp(dsk, "MV - CPC", 8) != 0) return false;
    const int tracks = dsk[0x30];
    const int sides = dsk[0x31];
    if (tracks < 1 || tracks > FDD_MAX_TRACKS || sides < 1 || sides > FDD_MAX_SIDES) return false;
    const int normal_size = dsk[0x32] | (dsk[0x33] << 8);
    int offset = 256;
    for (int i = 0; i < tracks * sides; i++) {
        const int length = extended ? (dsk[0x34 + i] << 8) : normal_size;
        if (extended && length == 0) continue;
        if (length < 256 || length > size - offset) return false;
        const uint8_t* track = dsk + offset;
        if (memcmp(track, "Track-Info", 10) != 0 || track[0x15] > FDD_MAX_SECTORS) return false;
        if (!extended && track[0x14] > 7) return false;
        int remaining = length - 256;
        for (int sector = 0; sector < track[0x15]; sector++) {
            const uint8_t* info = track + 0x18 + 8 * sector;
            const int bytes = extended ? (info[6] | (info[7] << 8)) : (128 << track[0x14]);
            if (bytes <= 0 || bytes > remaining) return false;
            remaining -= bytes;
        }
        offset += length;
    }
    return true;
}

API int bw_cpc_insert_disc(bw_t* h, const uint8_t* dsk, int size) {
    if (!h->is_cpc || !bw_cpc_valid_dsk(dsk, size)) return 0;
    return cpc_insert_disc(&h->sys.cpc, (chips_range_t){ (void*)dsk, (size_t)size }) ? 1 : 0;
}
API int bw_cpc_copy_disc(bw_t* h, uint8_t* dst, int capacity) {
    if (!h->is_cpc || !h->sys.cpc.fdd.has_disc) return 0;
    const upd765_t* fdc = &h->sys.cpc.fdc;
    if (fdc->phase == UPD765_PHASE_COMMAND || fdc->phase == UPD765_PHASE_EXEC) return -1;
    const fdd_t* drive = &h->sys.cpc.fdd;
    const int size = drive->data_size;
    if (dst && capacity >= size) memcpy(dst, drive->data, (size_t)size);
    return size;
}
API void bw_cpc_remove_disc(bw_t* h) { if (h->is_cpc) cpc_remove_disc(&h->sys.cpc); }
API int bw_cpc_set_upper_rom(bw_t* h, int slot, const uint8_t* data, int size) {
    if (!h->is_cpc || slot < 0 || slot > 15) return 0;
    if (!data || size == 0) { cpc_set_upper_rom(&h->sys.cpc, slot, 0); return 1; }
    if (size != 0x4000) return 0;
    cpc_set_upper_rom(&h->sys.cpc, slot, data);
    return 1;
}

/*-- device state (read-only snapshot for tests) -----------------------------
    bw_dev_state(h, dst, max) writes at most `max` bytes and returns the
    number written (CPC 64, C64 96). Layout:
    CPC:  0..17 CRTC R0..R17, 18 CRTC selected register,
          20 gate array config (mode bits 0-1, LROMEN bit 2, HROMEN bit 3),
          21 border, 22..37 ink 0..15 (hardware colour numbers), 38 selected pen,
          39 upper ROM select, 40 RAM config,
          41..43 PPI port A/B/C output latches, 44 PPI control,
          48..63 PSG R0..R15
    C64:  0..46 VIC-II registers $D000..$D02E (as stored),
          48 CPU port ($01), 49 VIC bank (0..3, from CIA-2 port A),
          50..60 CIA-1: PA, DDRA, PB, DDRB, TA latch lo/hi, TB latch lo/hi,
                 CRA, CRB, interrupt mask
          61..71 CIA-2 likewise
          72..86 SID voice 1..3: freq lo/hi, pulse width lo/hi, control
          87..92 SID filter cutoff lo/hi, resonance, voice routing, mode, volume
*/
API int bw_dev_state(bw_t* h, uint8_t* dst, int max) {
    uint8_t b[96];
    memset(b, 0, sizeof(b));
    int n;
    if (h->is_cpc) {
        const cpc_t* s = &h->sys.cpc;
        for (int i = 0; i < 18; i++) b[i] = s->crtc.reg[i];
        b[18] = s->crtc.sel;
        b[20] = s->ga.regs.config;
        b[21] = s->ga.regs.border;
        for (int i = 0; i < 16; i++) b[22 + i] = s->ga.regs.ink[i];
        b[38] = s->ga.regs.inksel;
        b[39] = s->ga.rom_select;
        b[40] = s->ga.ram_config;
        b[41] = s->ppi.pa.outp; b[42] = s->ppi.pb.outp; b[43] = s->ppi.pc.outp;
        b[44] = s->ppi.control;
        for (int i = 0; i < 16; i++) b[48 + i] = s->psg.reg[i];
        n = 64;
    } else {
        const c64_t* s = &h->sys.c64;
        for (int i = 0; i < 47; i++) b[i] = s->vic.reg.regs[i];
        b[48] = s->cpu_port;
        b[49] = (uint8_t)(s->vic_bank_select >> 14);
        const m6526_t* cia[2] = { &s->cia_1, &s->cia_2 };
        for (int c = 0; c < 2; c++) {
            uint8_t* o = b + 50 + 11 * c;
            o[0] = cia[c]->pa.reg; o[1] = cia[c]->pa.ddr;
            o[2] = cia[c]->pb.reg; o[3] = cia[c]->pb.ddr;
            o[4] = (uint8_t)cia[c]->ta.latch; o[5] = (uint8_t)(cia[c]->ta.latch >> 8);
            o[6] = (uint8_t)cia[c]->tb.latch; o[7] = (uint8_t)(cia[c]->tb.latch >> 8);
            o[8] = cia[c]->ta.cr; o[9] = cia[c]->tb.cr;
            o[10] = cia[c]->intr.imr;
        }
        for (int v = 0; v < 3; v++) {
            uint8_t* o = b + 72 + 5 * v;
            o[0] = (uint8_t)s->sid.voice[v].freq; o[1] = (uint8_t)(s->sid.voice[v].freq >> 8);
            o[2] = (uint8_t)s->sid.voice[v].pulse_width; o[3] = (uint8_t)(s->sid.voice[v].pulse_width >> 8);
            o[4] = s->sid.voice[v].ctrl;
        }
        b[87] = (uint8_t)s->sid.filter.cutoff; b[88] = (uint8_t)(s->sid.filter.cutoff >> 8);
        b[89] = s->sid.filter.resonance; b[90] = s->sid.filter.voices;
        b[91] = s->sid.filter.mode; b[92] = s->sid.filter.volume;
        n = 96;
    }
    if (n > max) n = max;
    if (dst && n > 0) memcpy(dst, b, (size_t)n);
    return n;
}

/*-- audio -------------------------------------------------------------------*/
API float* bw_audio_ptr(bw_t* h) { return h->audio; }
API int bw_audio_count(bw_t* h) { return h->audio_count; }
API void bw_audio_clear(bw_t* h) { h->audio_count = 0; }

/*-- cpu / debugger ----------------------------------------------------------*/
API int bw_cpu_reg(bw_t* h, int reg) {
    if (h->is_cpc) {
        const z80_t* c = &h->sys.cpc.cpu;
        switch (reg) {
            case 0: return c->pc;   case 1: return c->sp;
            case 2: return c->af;   case 3: return c->bc;
            case 4: return c->de;   case 5: return c->hl;
            case 6: return c->ix;   case 7: return c->iy;
            case 8: return c->af2;  case 9: return c->bc2;
            case 10: return c->de2; case 11: return c->hl2;
            case 12: return c->ir;  case 13: return c->im;
            case 14: return (c->iff1 ? 1 : 0) | (c->iff2 ? 2 : 0);
            default: return -1;
        }
    } else {
        const m6502_t* c = &h->sys.c64.cpu;
        switch (reg) {
            case 0: return c->PC; case 1: return c->S; case 2: return c->P;
            case 3: return c->A;  case 4: return c->X; case 5: return c->Y;
            default: return -1;
        }
    }
}
API int bw_cpu_op_pc(bw_t* h) { return h->op_pc; }
API void bw_set_breakpoint(bw_t* h, int addr) {
    h->breakpoint = (addr < 0) ? -1 : (addr & 0xFFFF);
    bw_update_debug_hook(h);
}
API void bw_step(bw_t* h) {
    h->step = true;
    bw_update_debug_hook(h);
}
API int bw_stopped(bw_t* h) { return h->stopped ? 1 : 0; }
