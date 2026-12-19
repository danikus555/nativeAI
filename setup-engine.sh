#!/usr/bin/env bash
# Explicit network opt-in; never run by diagnostics, GUI or ordinary inference.
set -euo pipefail
ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
MODE="${1:-cpu}"
if [[ $# -gt 1 || ( "$MODE" != cpu && "$MODE" != --metal ) ]]; then
  echo 'Usage: ./setup-engine.sh [--metal]' >&2; exit 1
fi
if [[ "$MODE" == --metal && "$(uname -s)" != Darwin ]]; then
  echo 'Experimental Metal build requires macOS.' >&2; exit 1
fi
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
if [[ "$(uname -s)" == Darwin ]]; then
  # 11.0 so the engine also runs on Big Sur (e.g. Mac Pro 2013); pick an SDK the local clang can read.
  source "$ROOT/scripts/macos-sdk.sh"; nativeai_pick_macos_sdk "${CXX:-c++}"
  FLAGS+=(-DCMAKE_OSX_DEPLOYMENT_TARGET=11.0)
  if [[ -n "${SDKROOT:-}" ]]; then FLAGS+=(-DCMAKE_OSX_SYSROOT="$SDKROOT"); fi
fi
if [[ "$MODE" == --metal ]]; then
  # Separate worktree: never modify or rebuild the working CPU executable.
  METAL="$ROOT/.deps/llama-metal"
  PATCH="$ROOT/patches/llama-b5046-metal-device.patch"
  if [[ ! -e "$METAL" ]]; then git -C "$DEST" worktree add --detach "$METAL" "$TAG"; fi
  if [[ "$(git -C "$METAL" rev-parse HEAD)" != "$(git -C "$DEST" rev-parse HEAD)" ]]; then
    echo 'Unexpected Metal source revision; inspect .deps/llama-metal.' >&2; exit 1
  fi
  # Accept only the approved selector patch, not arbitrary local source changes.
  if git -C "$METAL" diff --quiet HEAD --; then
    git -C "$METAL" apply --check "$PATCH"
    git -C "$METAL" apply "$PATCH"
  fi
  if ! git -C "$METAL" apply --reverse --check "$PATCH" || [[ "$(git -C "$METAL" diff --name-only HEAD --)" != ggml/src/ggml-metal/ggml-metal.m ]]; then
    echo 'Unexpected Metal source changes; inspect .deps/llama-metal.' >&2; exit 1
  fi
  # Compare the exact modified file with the approved patch applied to a pristine temporary copy.
  CHECK="$(mktemp -d)"
  trap 'rm -rf -- "$CHECK"' EXIT
  mkdir -p "$CHECK/ggml/src/ggml-metal"
  git -C "$DEST" show HEAD:ggml/src/ggml-metal/ggml-metal.m > "$CHECK/ggml/src/ggml-metal/ggml-metal.m"
  (cd "$CHECK" && git apply "$PATCH")
  cmp "$CHECK/ggml/src/ggml-metal/ggml-metal.m" "$METAL/ggml/src/ggml-metal/ggml-metal.m"
  DEST="$METAL"
  FLAGS+=(-DGGML_METAL=ON -DGGML_METAL_EMBED_LIBRARY=ON -DGGML_METAL_USE_BF16=OFF)
fi
"$CMAKE" -S "$DEST" -B "$DEST/build" "${FLAGS[@]}"
"$CMAKE" --build "$DEST/build" --config Release --target llama-cli --parallel 2
"$DEST/build/bin/llama-cli" --version
if [[ "$MODE" == --metal ]]; then
  echo 'Experimental Metal engine built. Select Metal in NativeAI and start with 7 GPU layers.'
else
  echo 'CPU engine ready. Copy a trusted GGUF model into NativeAI-data/IN/MODELS.'
fi
