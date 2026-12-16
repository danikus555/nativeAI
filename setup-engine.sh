#!/usr/bin/env bash
# Explicit network opt-in; never run by diagnostics, GUI or ordinary inference.
set -euo pipefail
ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
CMAKE=cmake
if ! command -v cmake >/dev/null 2>&1 && [[ -x /Applications/CMake.app/Contents/bin/cmake ]]; then CMAKE=/Applications/CMake.app/Contents/bin/cmake; fi
if ! command -v "$CMAKE" >/dev/null 2>&1; then
  echo 'CMake is required only to build llama.cpp. Install a Monterey-compatible CMake from https://cmake.org/download/ and add its bin directory to PATH.' >&2
  exit 1
fi
command -v git >/dev/null
mkdir -p "$ROOT/.deps"
DEST="$ROOT/.deps/llama.cpp"
TAG=b5046
if [[ ! -e "$DEST" ]]; then
  git clone --depth 1 --branch "$TAG" https://github.com/ggml-org/llama.cpp.git "$DEST"
fi
if [[ "$(git -C "$DEST" rev-parse HEAD)" != "$(git -C "$DEST" rev-parse "refs/tags/$TAG^{commit}")" ]] || [[ -n "$(git -C "$DEST" status --porcelain --untracked-files=no)" ]]; then
  echo 'Unexpected or modified llama.cpp source; inspect .deps manually.' >&2
  exit 1
fi
FLAGS=(-DCMAKE_BUILD_TYPE=Release -DGGML_METAL=OFF -DGGML_CUDA=OFF -DLLAMA_CURL=OFF -DBUILD_SHARED_LIBS=OFF -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_SERVER=OFF)
if [[ "$(uname -s)" == Darwin ]]; then FLAGS+=(-DCMAKE_OSX_DEPLOYMENT_TARGET=12.0); fi
"$CMAKE" -S "$DEST" -B "$DEST/build" "${FLAGS[@]}"
"$CMAKE" --build "$DEST/build" --config Release --target llama-cli --parallel 2
"$DEST/build/bin/llama-cli" --version
echo 'CPU engine ready. Copy a trusted GGUF model into NativeAI-data/IN/MODELS.'
