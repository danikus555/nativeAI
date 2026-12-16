#!/usr/bin/env bash
set -euo pipefail
BIN="$1"
TMP_REAL="$(cd "${TMPDIR:-/tmp}" && pwd -P)"
WORK="$(mktemp -d "$TMP_REAL/nativeai-test.XXXXXX")"
trap 'rm -rf -- "$WORK"' EXIT
ROOT="$WORK/work space"
"$BIN" --version | grep -Fx '0.0.6'
"$BIN" start --workspace "$ROOT" | grep -F 'Reserve policy: 25%'
for dir in IN/MODELS IN/PROJECTS IN/DOCUMENTS OUT WORKSPACE LOGS LOGS/ACTIVITY LOGS/ERROR SETTINGS CACHE; do test -d "$ROOT/$dir"; done
printf 'reserve_percent=40\n' > "$ROOT/SETTINGS/settings.conf"
"$BIN" start --workspace "$ROOT" | grep -F 'Reserve policy: 40%'
"$BIN" status --workspace "$ROOT" | grep -F 'Reserve policy: 40%'
"$BIN" set-reserve --percent 35 --workspace "$ROOT" | grep -Fx 'Reserve policy: 35%'
"$BIN" telemetry --workspace "$ROOT" | grep -F 'Reserve policy: 35%'
if "$BIN" set-reserve --percent 24 --workspace "$ROOT"; then echo 'Unsafe reserve accepted' >&2; exit 1; fi
grep -Fx 'reserve_percent=35' "$ROOT/SETTINGS/settings.conf"
set +e
denied="$("$BIN" check --required-mib 17592186044415 --workspace "$ROOT")"
code=$?
set -e
[[ "$code" == 2 && "$denied" == *"Admission estimate: DENIED"* ]]
"$BIN" watch --samples 2 --workspace "$ROOT" | grep -F 'Sample 2/2'
if "$BIN" check --required-mib 0 --workspace "$ROOT"; then echo 'Invalid check accepted' >&2; exit 1; fi
if "$BIN" watch --samples 121 --workspace "$ROOT"; then echo 'Unbounded watch accepted' >&2; exit 1; fi
: > "$ROOT/IN/MODELS/example.gguf"
: > "$WORK/external.gguf"
ln -s "$WORK/external.gguf" "$ROOT/IN/MODELS/linked.gguf"
output="$("$BIN" models --workspace "$ROOT")"
[[ "$output" == *example.gguf* && "$output" != *linked.gguf* ]]
printf 'reserve_percent=10\n' > "$ROOT/SETTINGS/settings.conf"
if "$BIN" status --workspace "$ROOT"; then echo 'Invalid policy accepted' >&2; exit 1; fi
ln -s "$ROOT" "$WORK/alias"
if "$BIN" start --workspace "$WORK/alias"; then echo 'Symlink workspace accepted' >&2; exit 1; fi
if "$BIN" unexpected; then echo 'Invalid command accepted' >&2; exit 1; fi
if "$BIN" run --threads 1025 --workspace "$ROOT"; then echo 'Unbounded thread argument accepted' >&2; exit 1; fi
if "$BIN" run --tokens 2049 --workspace "$ROOT"; then echo 'Unbounded token argument accepted' >&2; exit 1; fi
if "$BIN" run --gpu-layers 258 --workspace "$ROOT"; then echo 'Unbounded GPU layers accepted' >&2; exit 1; fi
if "$BIN" run --seed 4294967295 --workspace "$ROOT"; then echo 'Invalid fixed seed accepted' >&2; exit 1; fi
grep -q '"event":"WORKSPACE_STARTED"' "$ROOT"/LOGS/ACTIVITY/*/*/*.log
grep -q '"event":"COMMAND_FAILED"' "$ROOT"/LOGS/ERROR/*/*/*.log
printf 'CLI tests: PASS\n'
