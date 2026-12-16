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
mkdir -p "$ROOT/build"
flags=(-std=c++20 -O2 -Wall -Wextra -Wpedantic -pthread -I"$ROOT/include")
platform_sources=()
platform_flags=()
if [[ "$(uname -s)" == Darwin ]]; then
  platform_sources=("$ROOT/src/platform/macos_devices.mm")
  platform_flags=(-framework Foundation -framework Metal -framework IOKit)
fi
TEST_MODE=0
if [[ "${1:-}" == --test ]]; then
  TEST_MODE=1
  shift
  if [[ $# -ne 0 ]]; then echo 'Usage: ./run.sh --test' >&2; exit 1; fi
  "$COMPILER" "${flags[@]}" "$ROOT/tests/budget_test.cpp" "$ROOT/src/budget.cpp" "$ROOT/src/pressure.cpp" "$ROOT/src/platform/posix.cpp" "${platform_sources[@]}" "${platform_flags[@]}" -o "$ROOT/build/budget_test"
  "$ROOT/build/budget_test"
fi
# No dependency downloads; compile with the local toolchain. Publish only a successful build.
TMP="$(mktemp "$ROOT/build/nativeai.XXXXXX")"
trap 'rm -f -- "$TMP"' EXIT
"$COMPILER" "${flags[@]}" "$ROOT/src/main.cpp" "$ROOT/src/budget.cpp" "$ROOT/src/workspace.cpp" "$ROOT/src/platform/posix.cpp" "$ROOT/src/pressure.cpp" "${platform_sources[@]}" "${platform_flags[@]}" -o "$TMP"
mv -f -- "$TMP" "$ROOT/build/nativeai"
if [[ "$TEST_MODE" == 1 ]]; then
  exec bash "$ROOT/tests/cli_test.sh" "$ROOT/build/nativeai"
fi
# Commands execute in the caller's working directory; default data is therefore local to it.
exec "$ROOT/build/nativeai" "$@"
