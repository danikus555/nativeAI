#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
TMP="$(mktemp -d)"
trap 'rm -rf -- "$TMP"' EXIT
# Real native binary plus deliberate engine fixture; no real inference claim.
mkdir -p "$TMP/source/build" "$TMP/notices" "$TMP/relocated path"
cp "$ROOT/run.sh" "$ROOT/package.sh" "$ROOT/README.md" "$TMP/source/"
mkdir "$TMP/source/docs"
cp "$ROOT/docs/PACKAGING.md" "$TMP/source/docs/"
cp "$ROOT/build/nativeai" "$TMP/source/build/"
if [[ "$(uname -s)" == Darwin ]]; then
  cp "$ROOT/build/nativeai-gui" "$TMP/source/build/"
  mkdir "$TMP/source/ui"
  cp "$ROOT/ui/index.html" "$TMP/source/ui/"
fi
printf 'fixture only\n' > "$TMP/notices/LICENSE"
cat > "$TMP/engine.cpp" <<'CPP'
#include <iostream>
int main() { std::cout << "TEST FIXTURE - not an inference engine\n"; }
CPP
"${CXX:-c++}" "$TMP/engine.cpp" -o "$TMP/engine"
printf '#!/bin/sh\nexit 99\n' > "$TMP/source/build.sh"
chmod +x "$TMP/source/build.sh"
# Cached source run must not invoke developer build.
"$TMP/source/run.sh" --version | grep -Fx 0.0.6
if "$TMP/source/package.sh" "$TMP/absent" "$TMP/notices"; then echo 'Missing engine accepted' >&2; exit 1; fi
"$TMP/source/package.sh" "$TMP/engine" "$TMP/notices"
tar -xzf "$TMP/source/dist/"*.tar.gz -C "$TMP/relocated path"
PKG=("$TMP/relocated path"/NativeAI-*)
(
  cd "${PKG[0]}"
  if [[ "$(uname -s)" == Darwin ]]; then shasum -a 256 -c SHA256SUMS; else sha256sum -c SHA256SUMS; fi
  CXX=/nonexistent NATIVEAI_ENGINE=/nonexistent ./run.sh --version | grep -Fx 0.0.6
  test ! -e NativeAI-data
  test ! -e build.sh
  test ! -e test.sh
  ./run.sh start --workspace "$TMP/runtime space" | grep -F 'Reserve policy: 25%'
  if ./run.sh --test; then echo 'Portable developer test unexpectedly accepted' >&2; exit 1; fi
  rm engine/llama-cli
  if ./run.sh --version; then echo 'Incomplete package accepted' >&2; exit 1; fi
)
echo 'Launcher and relocated fixture archive tests: PASS (not inference)'
