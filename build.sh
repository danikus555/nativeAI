#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
case "$(uname -s)" in
  Darwin)
    if ! xcode-select -p >/dev/null 2>&1; then
      echo 'Install Apple Command Line Tools: xcode-select --install (then rerun ./run.sh)' >&2
      exit 1
    fi
    ;;
  Linux) ;;
  *) echo 'This prototype launcher supports macOS and Linux only.' >&2; exit 1 ;;
esac
COMPILER="${CXX:-c++}"
if ! command -v "$COMPILER" >/dev/null 2>&1; then
  echo 'C++ compiler not found. On macOS: xcode-select --install. On Debian/Ubuntu: sudo apt install build-essential.' >&2
  exit 1
fi
# shellcheck source=scripts/macos-sdk.sh
source "$ROOT/scripts/macos-sdk.sh"; nativeai_pick_macos_sdk "$COMPILER"
mkdir -p "$ROOT/build"
flags=(-std=c++20 -O2 -Wall -Wextra -Wpedantic -pthread -I"$ROOT/include")
platform_sources=()
platform_flags=()
if [[ "$(uname -s)" == Darwin ]]; then
  platform_sources=("$ROOT/src/platform/macos_devices.mm")
  platform_flags=(-framework Foundation -framework Metal -framework IOKit)
fi
[[ $# == 0 ]] || { echo 'Usage: ./build.sh' >&2; exit 2; }
# No dependency downloads; compile with the local toolchain. Publish only a successful build.
TMP="$(mktemp "$ROOT/build/nativeai.XXXXXX")"
trap 'rm -f -- "$TMP"' EXIT
"$COMPILER" "${flags[@]}" "$ROOT/src/main.cpp" "$ROOT/src/logger.cpp" "$ROOT/src/model.cpp" "$ROOT/src/budget.cpp" "$ROOT/src/workspace.cpp" "$ROOT/src/platform/posix.cpp" "$ROOT/src/platform/common.cpp" "$ROOT/src/pressure.cpp" "$ROOT/src/server.cpp" "$ROOT/src/json_lite.cpp" "$ROOT/src/sha256.cpp" "$ROOT/src/platform/posix_service.cpp" "${platform_sources[@]}" "${platform_flags[@]}" -lz -o "$TMP"
mv -f -- "$TMP" "$ROOT/build/nativeai"
if [[ "$(uname -s)" == Darwin ]]; then
  "$COMPILER" -std=c++20 -O2 -Wall -Wextra -fobjc-arc -I"$ROOT/include" "$ROOT/src/gui/macos_gui.mm" "$ROOT/src/logger.cpp" -lz -framework Cocoa -framework WebKit -o "$ROOT/build/nativeai-gui"
fi
echo 'NativeAI local build complete.'
