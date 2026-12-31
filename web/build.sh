#!/usr/bin/env bash
# Build dist/web/bw-chips.{mjs,wasm} + manifest.json + LICENSE + NOTICE.
# Usage: web/build.sh   (EMCC env var overrides the compiler path)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
EMCC="${EMCC:-$(command -v emcc || echo /opt/homebrew/bin/emcc)}"
OUT="$ROOT/dist/web"
mkdir -p "$OUT"

EXPORTS=(
  bw_create bw_destroy bw_reset bw_machine bw_last_error bw_exec
  bw_fb_ptr bw_fb_width bw_fb_height bw_screen_x bw_screen_y bw_screen_width bw_screen_height
  bw_palette_ptr bw_palette_count bw_rgba
  bw_key_down bw_key_up bw_joystick bw_kbd_scan
  bw_mem_read bw_mem_write bw_mem_read_range bw_mem_write_range bw_ram_ptr bw_ram_size
  bw_quickload bw_c64_basic_run bw_c64_basic_sys
  bw_c64_drive8_load bw_c64_load_pending bw_c64_load_result bw_c64_save_pending bw_c64_save_result bw_c64_open_pending bw_c64_open_result bw_c64_open_writer
  bw_c64_writer_open bw_c64_close_pending bw_c64_close_name bw_c64_close_data bw_c64_close_size bw_c64_close_result
  bw_c64_open_command bw_c64_open_buffer bw_c64_buffer bw_c64_dos_status bw_c64_dos_pending bw_c64_dos_command bw_c64_dos_size bw_c64_dos_done bw_c64_dos_data_files bw_cpc_basic_set_end bw_cpc_basic_command
  bw_cpc_insert_disc bw_cpc_copy_disc bw_cpc_remove_disc bw_cpc_set_upper_rom
  bw_audio_ptr bw_audio_count bw_audio_clear
  bw_cpu_reg bw_cpu_op_pc bw_set_breakpoint bw_step bw_stopped
  bw_dev_state bw_c64_restore
  malloc free
)
EXPORTED_FUNCTIONS="[$(printf '"_%s",' "${EXPORTS[@]}" | sed 's/,$//')]"

nice -n 19 "$EMCC" "$ROOT/web/bw-chips.c" -I"$ROOT" \
  -O2 -DNDEBUG -std=gnu11 \
  -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORT_NAME=createBwChips \
  -sENVIRONMENT=web,worker,node \
  -sFILESYSTEM=0 \
  -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=4MB \
  -sEXPORTED_FUNCTIONS="$EXPORTED_FUNCTIONS" \
  -sEXPORTED_RUNTIME_METHODS='["HEAPU8","HEAPU32","HEAPF32","UTF8ToString","stringToUTF8"]' \
  -o "$OUT/bw-chips.mjs"

cp "$ROOT/LICENSE" "$OUT/LICENSE"
cp "$ROOT/web/NOTICE" "$OUT/NOTICE"
cp "$ROOT/web/d64.mjs" "$ROOT/web/c64-drive8.mjs" "$ROOT/web/cpc-drive.mjs" "$ROOT/web/LICENSE-MPL-2.0" "$OUT/"

CHIPS_SHA="$(git -C "$ROOT" rev-parse --verify "$(cat "$ROOT/web/UPSTREAM_COMMIT")^{commit}" 2>/dev/null || cat "$ROOT/web/UPSTREAM_COMMIT")"
EMCC_VER="$("$EMCC" --version | head -1)"
SOURCE_REV="$(git -C "$ROOT" rev-parse HEAD 2>/dev/null || true)"
"${PYTHON:-$(command -v python || command -v python3)}" - "$OUT" "$CHIPS_SHA" "$EMCC_VER" "$SOURCE_REV" <<'EOF'
import hashlib, json, os, sys, datetime
out, sha, ver, source = sys.argv[1:]
files = {}
for name in ["bw-chips.mjs", "bw-chips.wasm", "LICENSE", "NOTICE", "d64.mjs", "c64-drive8.mjs", "cpc-drive.mjs", "LICENSE-MPL-2.0"]:
    p = os.path.join(out, name)
    data = open(p, "rb").read()
    files[name] = {"sha256": hashlib.sha256(data).hexdigest(), "size": len(data)}
manifest = {
    "name": "bw-chips",
    "description": "Amstrad CPC 6128/464 + Commodore 64 emulator core (floooh/chips) for Brickwright; no ROMs included",
    "upstream": {"repo": "https://github.com/floooh/chips", "commit": sha, "license": "Zlib"},
    "build_date": datetime.datetime.now(datetime.timezone.utc).replace(microsecond=0).isoformat(),
    "emcc_version": ver,
    "source": {"repo": "https://github.com/CrispStrobe/chips", "branch": "bw-web", "commit": source, "build": "web/build.sh"},
    "files": files,
    "local_patches": [
        "web/bw-chips.c: optional host service for device 8 at C64 KERNAL LOAD, VERIFY and SAVE",
        "web/bw-chips.c: validate CPC DSK layout before insertion and export mounted sector data",
        "systems/cpc.h: upper ROM slots 0..15 (cpc_set_upper_rom)",
        "systems/cpc.h: PPI port A reads &FF when the PSG bus is inactive",
        "chips/z80.h: Q latch for SCF/CCF X/Y, repeating block-instruction flags (SingleStepTests z80 v1 1604/1604)",
        "chips/m6502.h: SHA/SHX/SHY/TAS base-address high byte and page-cross address corruption (SingleStepTests 6502 v1)",
        "chips/m6581.h: cycle-exact oscillator/noise/envelope model: OSC3/ENV3 read-back, power-on oscillator and noise LFSR state, noise output bits, LFSR write-back and TEST-bit fill, floating DAC on waveform 0, ring-mod/hard-sync fixes, pulse comparator delay, 6581 sawtooth MSB pull-down, envelope pipeline delays and ADSR delay bug, POTX/POTY, bus value on reads (VICE testprogs SID)",
        "chips/m6526.h: time-of-day clock with alarm, latch, stop/start and AM/PM flip; serial port (SDR, CNT/SP pins, ICR bit 3 timing) (VICE testprogs CIA/tod, CIA/shiftregister)",
        "systems/c64.h: 50 Hz CIA TOD pin input; light pen input from CIA-1 port B bit 4",
        "chips/m6569.h: light pen (LP pin, $D013/$D014 latch, ILP interrupt, 6569 frame re-arm) (VICE testprogs VICII/lp-trigger, lplatency, split-tests/lightpen); sprite collision registers/interrupts become visible one tick after the pixels are decoded (VICII/spritecollisions/*-cycle)",
        "chips/m6502.h: ANE magic constant $EF ($EE after a RDY stall), LXA $EE, overridable (VICE testprogs CPU/ane, CPU/lax); SHA/SHX/SHY/TAS drop the '& (H+1)' when RDY halted the CPU before the second-last cycle (CPU/sha, shs, shxy)",
        "chips/z80.h: NMOS LD A,I / LD A,R P/V=0 when an interrupt is accepted right after (Arnold z80tests/cpu)",
        "chips/mc6845.h: UM6845R status register light pen flag (Arnold crtc/type1ctrl)",
        "systems/cpc.h: PPI port A floats &FF unless the PSG drives it (read mode, chip selected) (Arnold ppi, psg)",
        "chips/i8255.h: modes 1 and 2 (strobed / bidirectional) with the port C handshake and status bits; systems/cpc.h: CPC port C input levels (Arnold ppi.bin)",
        "chips/mc6845.h: UM6845R VSYNC width counter clocked by HSYNC (no end with HSYNC width 0) (Arnold ppi.bin)",
    ],
}
json.dump(manifest, open(os.path.join(out, "manifest.json"), "w"), indent=2)
print(json.dumps(manifest, indent=2))
EOF
