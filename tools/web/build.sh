#!/usr/bin/env bash
# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
# Builds the firmware's UI for the browser (tools/web/README.md) into tools/web/dist/:
#   nightstand-ui-800x480.mjs/.wasm    the 4.3" Sunton and the CrowPanel 7.0
#   nightstand-ui-1024x600.mjs/.wasm   the Waveshare 7B
#   nightstand-ui.js                   the page-side API (tools/web/nightstand-ui.js)
#   fonts/*.ttf, build-info.json       the boards' fonts; the commit and toolchain it was built from
#
# Reproducible: Emscripten runs in the pinned emscripten/emsdk image (Docker), LVGL is the pinned tag.
# Set EMCC=emcc to use an Emscripten already on PATH instead of Docker.
set -euo pipefail

EMSDK_IMAGE="emscripten/emsdk:4.0.10"
LVGL_TAG="v9.6.0"  # platformio.ini: lvgl/lvgl@9.6.0

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
WEB="$ROOT/tools/web"
CACHE="$WEB/.cache"
DIST="$WEB/dist"
JOBS="${JOBS:-$(nproc 2>/dev/null || echo 4)}"

if [ ! -d "$CACHE/lvgl-$LVGL_TAG" ]; then
  mkdir -p "$CACHE"
  git clone -q --depth 1 --branch "$LVGL_TAG" https://github.com/lvgl/lvgl.git "$CACHE/lvgl-$LVGL_TAG.tmp"
  mv "$CACHE/lvgl-$LVGL_TAG.tmp" "$CACHE/lvgl-$LVGL_TAG"
fi

if [ -n "${EMCC:-}" ]; then
  run() { (cd "$ROOT" && "$@"); }
  EMCC_VERSION="$("$EMCC" --version | head -1)"
else
  run() { docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$ROOT:/src" -w /src "$EMSDK_IMAGE" "$@"; }
  EMCC=emcc
  EMCC_VERSION="$EMSDK_IMAGE"
fi

# Paths below are relative to the repository root (the container's /src).
LVGL=".cache-lvgl"
rm -f "$ROOT/$LVGL"
ln -s "tools/web/.cache/lvgl-$LVGL_TAG" "$ROOT/$LVGL"
trap 'rm -f "$ROOT/$LVGL"' EXIT

FLAGS=(-O2 -DLV_CONF_INCLUDE_SIMPLE -DNS_FONTS_EXTERNAL -Iinclude -Isrc -I. -I"$LVGL" -I"$LVGL/src" -Wno-deprecated-declarations)
CXXFLAGS=(-std=gnu++17 -fno-exceptions)

# LVGL is the same for both geometries; compiled once into an archive.
OBJ="tools/web/.cache/obj"
LIB="$OBJ/liblvgl-$LVGL_TAG.a"
if [ ! -f "$ROOT/$LIB" ]; then
  mkdir -p "$ROOT/$OBJ/lvgl"
  (cd "$ROOT" && find -L "$LVGL/src" -name '*.c' | sort) > "$ROOT/$OBJ/lvgl-sources.txt"
  cat > "$ROOT/$OBJ/build-lvgl.sh" <<SH
set -e
xargs -P $JOBS -I{} sh -c 'o="$OBJ/lvgl/o\$(echo {} | tr / _).o"; $EMCC ${FLAGS[*]} -c {} -o "\$o"' < $OBJ/lvgl-sources.txt
emar rcs $LIB $OBJ/lvgl/*.o
SH
  run sh "$OBJ/build-lvgl.sh"
fi

# The UI and the parts of core it uses (not the voice client, the OTA guard, firmware offers or protocol 2: no network or flash here).
SOURCES=(src/ui/card_data.cpp src/ui/card_list.cpp src/ui/common.cpp src/ui/doorbell.cpp src/ui/jpeg_decode.cpp
         src/ui/photo.cpp src/ui/popups.cpp src/ui/screensaver.cpp src/ui/system_screens.cpp src/ui/theme.cpp src/ui/thermo.cpp src/ui/timer_screens.cpp src/ui/ui.cpp tools/render/lint.cpp tools/web/web_main.cpp tools/web/web_voice.cpp)
for f in "$ROOT"/src/core/*.cpp; do
  case "$(basename "$f")" in voice_state.cpp | pairing.cpp | ota_guard.cpp | p2.cpp | cbor.cpp | fw_offer.cpp) continue ;; esac
  SOURCES+=("src/core/$(basename "$f")")
done

EXPORTS="_ns_width,_ns_height,_ns_set_font,_ns_init,_ns_reset,_ns_feed,_ns_open_detail,_ns_set_layout,_ns_image,_ns_advance,_ns_frame,_ns_touch,_ns_events,_ns_lint,_malloc,_free"
mkdir -p "$DIST/fonts"
for geometry in 800x480 1024x600; do
  board_flag=()
  [ "$geometry" = 1024x600 ] && board_flag=(-DNS_BOARD_WAVESHARE_7B)
  run "$EMCC" "${FLAGS[@]}" "${CXXFLAGS[@]}" "${board_flag[@]}" "${SOURCES[@]}" "$LIB" -o "tools/web/dist/nightstand-ui-$geometry.mjs" \
    -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=web,node -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=33554432 \
    -sEXPORTED_FUNCTIONS="$EXPORTS" -sEXPORTED_RUNTIME_METHODS=HEAPU8,UTF8ToString,stringToNewUTF8 \
    -sFILESYSTEM=0 -sASSERTIONS=0
done

cp "$WEB/nightstand-ui.js" "$DIST/"
cp "$ROOT/assets/roboto_regular.ttf" "$ROOT/assets/roboto_medium.ttf" "$ROOT/assets/mdi.ttf" "$ROOT/assets/mdi_subset.ttf" \
   "$ROOT/assets/brand_wordmark.ttf" "$DIST/fonts/"
cp "$ROOT/assets/LICENSE-mdi.txt" "$ROOT/assets/LICENSE-roboto.txt" "$ROOT/assets/LICENSE-nunito.txt" "$DIST/fonts/"

COMMIT="$(git -C "$ROOT" rev-parse HEAD)"
DIRTY=false
git -C "$ROOT" diff --quiet HEAD -- src include tools/web tools/render assets || DIRTY=true
cat > "$DIST/build-info.json" <<JSON
{
  "repository": "TaskTask/homespeak-hardware",
  "commit": "$COMMIT",
  "dirty": $DIRTY,
  "describe": "$(git -C "$ROOT" describe --tags --always --dirty 2>/dev/null || echo "$COMMIT")",
  "emscripten": "$EMCC_VERSION",
  "lvgl": "$LVGL_TAG"
}
JSON
ls -l "$DIST"
