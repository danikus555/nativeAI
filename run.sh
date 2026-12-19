#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
if [[ "${1:-}" == --test ]]; then
  [[ $# == 1 && -x "$ROOT/test.sh" ]] || { echo 'Developer tests require a source checkout and ./test.sh.' >&2; exit 2; }
  exec "$ROOT/test.sh"
fi
if [[ -f "$ROOT/PORTABLE.txt" ]]; then
  BIN="$ROOT/bin"
  # Never fall back to a compiler or external engine in a portable distribution.
  [[ -x "$BIN/nativeai" && -x "$ROOT/engine/llama-cli" ]] || { echo 'Incomplete portable package; extract a complete archive.' >&2; exit 1; }
  export NATIVEAI_ENGINE="$ROOT/engine/llama-cli"
  unset NATIVEAI_METAL_ENGINE
  if [[ -x "$ROOT/engine-metal/llama-cli" ]]; then export NATIVEAI_METAL_ENGINE="$ROOT/engine-metal/llama-cli"; fi
  if [[ "$(uname -s)" == Linux ]]; then export LD_LIBRARY_PATH="$ROOT/lib"; fi
else
  BIN="$ROOT/build"
  if [[ ! -x "$BIN/nativeai" ]]; then
    [[ -x "$ROOT/build.sh" ]] || { echo 'No binary found. Run ./build.sh in a source checkout or extract a portable package.' >&2; exit 1; }
    "$ROOT/build.sh"
  fi
  export NATIVEAI_ENGINE="${NATIVEAI_ENGINE:-$ROOT/.deps/llama.cpp/build/bin/llama-cli}"
  export NATIVEAI_METAL_ENGINE="${NATIVEAI_METAL_ENGINE:-$ROOT/.deps/llama-metal/build/bin/llama-cli}"
fi
if [[ "${1:-}" == web ]]; then
  # Same HTML UI in the default browser, served by the native C++ core on 127.0.0.1 only.
  shift
  exec "$BIN/nativeai" serve --open yes --workspace "$(pwd -P)/NativeAI-data" "$@"
fi
if [[ "${1:-}" == gui || "${1:-}" == --gui ]]; then
  [[ $# == 1 ]] || { echo 'Usage: ./run.sh gui' >&2; exit 2; }
  # Native AppKit window on macOS; elsewhere the same UI in the browser.
  [[ "$(uname -s)" == Darwin ]] || exec "$BIN/nativeai" serve --open yes --workspace "$(pwd -P)/NativeAI-data"
  [[ -x "$BIN/nativeai-gui" ]] || { echo 'GUI binary missing; rebuild source or extract a complete package.' >&2; exit 1; }
  exec "$BIN/nativeai-gui" "$BIN/nativeai" "$ROOT/ui/index.html" "$(pwd -P)/NativeAI-data"
fi
exec "$BIN/nativeai" "$@"
