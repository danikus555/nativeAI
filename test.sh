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
[[ $# == 0 ]] || { echo 'Usage: ./test.sh' >&2; exit 2; }
"$ROOT/build.sh"
  "$COMPILER" "${flags[@]}" "$ROOT/tests/budget_test.cpp" "$ROOT/src/budget.cpp" "$ROOT/src/pressure.cpp" "$ROOT/src/platform/posix.cpp" "$ROOT/src/platform/common.cpp" "${platform_sources[@]}" "${platform_flags[@]}" -o "$ROOT/build/budget_test"
  "$ROOT/build/budget_test"
  "$COMPILER" "${flags[@]}" "$ROOT/tests/model_test.cpp" "$ROOT/src/model.cpp" -o "$ROOT/build/model_test"
  "$ROOT/build/model_test"
  "$COMPILER" "${flags[@]}" "$ROOT/tests/utf8_test.cpp" -o "$ROOT/build/utf8_test"
  "$ROOT/build/utf8_test"
  "$COMPILER" "${flags[@]}" "$ROOT/tests/logger_test.cpp" "$ROOT/src/logger.cpp" -lz -o "$ROOT/build/logger_test"
  "$ROOT/build/logger_test"
  "$COMPILER" "${flags[@]}" "$ROOT/tests/json_test.cpp" "$ROOT/src/json_lite.cpp" "$ROOT/src/sha256.cpp" -o "$ROOT/build/json_test"
  "$ROOT/build/json_test"
bash "$ROOT/tests/cli_test.sh" "$ROOT/build/nativeai"
bash "$ROOT/tests/launchers_test.sh"
# Local web service API tests (developer-only; needs python3, uses a fixture CLI, no inference).
if command -v python3 >/dev/null 2>&1; then python3 "$ROOT/tests/server_api_test.py" "$ROOT/build/nativeai"
else echo 'python3 not found: skipped native server API tests.'; fi
