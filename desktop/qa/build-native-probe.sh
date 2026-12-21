#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
out="${1:?usage: build-native-probe.sh ABSOLUTE_OUTPUT_DIR}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
cargo build --manifest-path "$root/native/tinyasr/Cargo.toml" --release --locked --offline --features c-api --target-dir "$out/cargo"
read -r -a qt_cflags <<< "$(pkg-config --cflags Qt6Core)"
read -r -a qt_libs <<< "$(pkg-config --libs Qt6Core)"
"${CXX:-c++}" -Wall -Wextra -Werror -O2 -std=c++20 -fPIC "${qt_cflags[@]}" \
  -I"$root/native/tinyasr/include" "$root/desktop/qa/recognize.cpp" \
  "$out/cargo/release/libtinyasr.a" "${qt_libs[@]}" -pthread -ldl -lm -o "$out/dewtype-recognize"
