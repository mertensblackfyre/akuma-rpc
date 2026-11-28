#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

CXX="${CXX:-g++}"
CXXFLAGS="-std=c++20 -O2 -Wall -Wextra -shared -fPIC"
INCLUDES="-I. -I./include"

MPV_CFLAGS="$(pkg-config --cflags mpv 2>/dev/null || true)"
MPV_LIBS="$(pkg-config --libs mpv 2>/dev/null || true)"
CURL_CFLAGS="$(pkg-config --cflags libcurl 2>/dev/null || true)"
CURL_LIBS="$(pkg-config --libs libcurl 2>/dev/null || echo "-lcurl")"
FMT_CFLAGS="$(pkg-config --cflags fmt 2>/dev/null || true)"
FMT_LIBS="$(pkg-config --libs fmt 2>/dev/null || echo "-lfmt")"

SRCS=("plugin.cc")
if [[ -f "discord.cc" ]]; then
  SRCS+=("discord.cc")
fi

OUT_LIB="libdiscord_rpc.so"
MPV_PLUGIN_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/mpv/scripts"

echo "Building ${OUT_LIB}..."
"$CXX" $CXXFLAGS $INCLUDES \
  $MPV_CFLAGS $CURL_CFLAGS $FMT_CFLAGS \
  "${SRCS[@]}" \
  -o "$OUT_LIB" \
  -pthread $MPV_LIBS $CURL_LIBS $FMT_LIBS

echo "Installing to ${MPV_PLUGIN_DIR}/${OUT_LIB}..."
mkdir -p "$MPV_PLUGIN_DIR"
cp "$OUT_LIB" "${MPV_PLUGIN_DIR}/${OUT_LIB}"

echo "Done. Test with: mpv --msg-level=cplayer=info <video_file>"
