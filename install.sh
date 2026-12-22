#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")"

CXX="${CXX:-g++}"
OUT_LIB="libdiscord_rpc.so"
MPV_PLUGIN_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/mpv/scripts"

# Stop with a clear message if a library is missing
for pkg in mpv libcurl fmt; do
  if ! pkg-config --exists "$pkg"; then
    echo "Missing development package: $pkg" >&2
    exit 1
  fi
done

read -ra PKG_CFLAGS <<< "$(pkg-config --cflags mpv libcurl fmt)"
read -ra PKG_LIBS <<< "$(pkg-config --libs libcurl fmt)"

echo "Building ${OUT_LIB}..."
"$CXX" -std=c++20 -O2 -Wall -Wextra -shared -fPIC -pthread \
  -I. -I./include \
  "${PKG_CFLAGS[@]}" \
  plugin.cc \
  -o "$OUT_LIB" \
  "${PKG_LIBS[@]}"

echo "Installing to ${MPV_PLUGIN_DIR}/${OUT_LIB}..."
mkdir -p "$MPV_PLUGIN_DIR"
cp "$OUT_LIB" "${MPV_PLUGIN_DIR}/${OUT_LIB}"

echo "Done. Test with: mpv --msg-level=all=warn,cplayer=info <video_file>"
