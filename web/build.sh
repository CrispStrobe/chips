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
  bw_quickload bw_c64_basic_run bw_c64_basic_sys bw_cpc_basic_set_end bw_cpc_basic_command
  bw_cpc_insert_disc bw_cpc_remove_disc bw_cpc_set_upper_rom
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

CHIPS_SHA="$(git -C "$ROOT" rev-parse "$(cat "$ROOT/web/UPSTREAM_COMMIT")^{commit}" 2>/dev/null || cat "$ROOT/web/UPSTREAM_COMMIT")"
EMCC_VER="$("$EMCC" --version | head -1)"
"${PYTHON:-$(command -v python || command -v python3)}" - "$OUT" "$CHIPS_SHA" "$EMCC_VER" <<'EOF'
import hashlib, json, os, sys, datetime
out, sha, ver = sys.argv[1], sys.argv[2], sys.argv[3]
files = {}
for name in ["bw-chips.mjs", "bw-chips.wasm", "LICENSE", "NOTICE"]:
    p = os.path.join(out, name)
    data = open(p, "rb").read()
    files[name] = {"sha256": hashlib.sha256(data).hexdigest(), "size": len(data)}
manifest = {
    "name": "bw-chips",
    "description": "Amstrad CPC 6128/464 + Commodore 64 emulator core (floooh/chips) for Brickwright; no ROMs included",
    "upstream": {"repo": "https://github.com/floooh/chips", "commit": sha, "license": "Zlib"},
    "build_date": datetime.datetime.now(datetime.timezone.utc).replace(microsecond=0).isoformat(),
    "emcc_version": ver,
    "files": files,
    "local_patches": [
        "systems/cpc.h: upper ROM slots 0..15 (cpc_set_upper_rom)",
        "systems/cpc.h: PPI port A reads &FF when the PSG bus is inactive",
        "chips/z80.h: Q latch for SCF/CCF X/Y, repeating block-instruction flags (SingleStepTests z80 v1 1604/1604)",
        "chips/m6502.h: SHA/SHX/SHY/TAS base-address high byte and page-cross address corruption (SingleStepTests 6502 v1)",
    ],
}
json.dump(manifest, open(os.path.join(out, "manifest.json"), "w"), indent=2)
print(json.dumps(manifest, indent=2))
EOF
