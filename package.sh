#!/usr/bin/env bash
# Package only previously built, explicitly trusted local binaries. No downloads/builds.
set -euo pipefail
ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
[[ $# == 2 || $# == 4 ]] || { echo 'Usage: ./package.sh CPU_LLAMA_CLI NOTICES_DIR [METAL_LLAMA_CLI METAL_NOTICES_DIR]' >&2; exit 2; }
OS="$(uname -s)"
ARCH="$(uname -m)"
case "$OS" in Linux|Darwin) ;; *) exit 2;; esac
[[ $# == 2 || "$OS" == Darwin ]] || { echo 'Metal packaging is macOS-only.' >&2; exit 2; }
[[ -x "$ROOT/build/nativeai" && -x "$1" && -d "$2" ]] || { echo 'Build NativeAI first and supply a local engine and redistribution notices.' >&2; exit 1; }
if [[ "$OS" == Darwin ]]; then [[ -x "$ROOT/build/nativeai-gui" ]] || { echo 'GUI build missing.' >&2; exit 1; }; fi
if [[ $# == 4 ]]; then [[ -x "$3" && -d "$4" ]] || exit 1; fi
# Require explicit notices (engine and redistributed runtime libraries); no personal workspace.
[[ -n "$(find "$2" -type f -print -quit)" ]] || { echo 'Notices directory is empty.' >&2; exit 1; }
if [[ $# == 4 ]]; then [[ -n "$(find "$4" -type f -print -quit)" ]] || exit 1; fi
mkdir -p "$ROOT/dist"
STAGE="$(mktemp -d "$ROOT/dist/.package.XXXXXX")"
trap 'rm -rf -- "$STAGE"' EXIT
NAME="NativeAI-$OS-$ARCH"
PKG="$STAGE/$NAME"
mkdir -p "$PKG/bin" "$PKG/engine" "$PKG/lib" "$PKG/notices/cpu"
cp "$ROOT/run.sh" "$PKG/"
cp "$ROOT/build/nativeai" "$PKG/bin/"
cp "$1" "$PKG/engine/llama-cli"
cp -R "$2/." "$PKG/notices/cpu/"
cp "$ROOT/README.md" "$PKG/"
cp "$ROOT/docs/PACKAGING.md" "$PKG/"
mkdir "$PKG/ui"
cp "$ROOT/ui/index.html" "$ROOT/ui/web-bridge.js" "$PKG/ui/"
if [[ "$OS" == Darwin ]]; then
  cp "$ROOT/build/nativeai-gui" "$PKG/bin/"
fi
if [[ $# == 4 ]]; then
  mkdir -p "$PKG/engine-metal" "$PKG/notices/metal"
  cp "$3" "$PKG/engine-metal/llama-cli"
  cp -R "$4/." "$PKG/notices/metal/"
fi
# Do not ship symlinked notices or other non-regular files (e.g. devices).
if [[ -n "$(find "$PKG/notices" ! -type d ! -type f -print -quit)" ]]; then echo 'Unsafe notices tree.' >&2; exit 1; fi
binaries=("$ROOT/build/nativeai" "$1")
if [[ "$OS" == Darwin ]]; then binaries+=("$ROOT/build/nativeai-gui"); fi
if [[ $# == 4 ]]; then binaries+=("$3"); fi
for binary in "${binaries[@]}"; do
  if [[ "$OS" == Linux ]]; then
    # ldd is used only on operator-trusted local builds. glibc/loader remain OS dependencies.
    deps="$(LC_ALL=C ldd "$binary" 2>&1)" || { [[ "$deps" == *'not a dynamic executable'* || "$deps" == *'statically linked'* ]] || { echo "$deps" >&2; exit 1; }; }
    [[ "$deps" != *'not found'* ]] || { echo "$deps" >&2; exit 1; }
    while IFS= read -r lib; do
      [[ -n "$lib" ]] || continue
      base="$(basename "$lib")"
      case "$base" in ld-linux*.so*|libc.so.*|libm.so.*|libpthread.so.*|librt.so.*|libdl.so.*|libresolv.so.*|libutil.so.*) continue;; esac
      if [[ -e "$PKG/lib/$base" ]]; then cmp -s "$lib" "$PKG/lib/$base" || { echo "Conflicting dependency: $base" >&2; exit 1; }
      else cp -L "$lib" "$PKG/lib/$base"; fi
    done < <(printf '%s\n' "$deps" | awk '/=> \/[^ ]+/ {print $3}')
  else
    # The supported macOS package uses a statically linked llama.cpp build and OS frameworks.
    # Fail closed for non-system dylibs rather than emit non-relocatable packages.
    deps="$(otool -L "$binary")"
    while IFS= read -r dep; do
      case "$dep" in /usr/lib/*|/System/Library/*) ;; *) echo "Non-system macOS dylib: $dep; rebuild engine with BUILD_SHARED_LIBS=OFF." >&2; exit 1;; esac
    done < <(printf '%s\n' "$deps" | awk '/^[[:space:]]/ {print $1}')
  fi
done
printf 'NativeAI portable local build\nOS=%s\nArchitecture=%s\n' "$OS" "$ARCH" > "$PKG/PORTABLE.txt"
# Smoke checks run staged executables, not source paths. No model is included.
"$PKG/run.sh" --version
if [[ "$OS" == Linux ]]; then LD_LIBRARY_PATH="$PKG/lib" "$PKG/engine/llama-cli" --version; else "$PKG/engine/llama-cli" --version; fi
if [[ $# == 4 ]]; then "$PKG/engine-metal/llama-cli" --version; fi
(
  cd "$PKG"
  if [[ "$OS" == Darwin ]]; then find . -type f ! -name SHA256SUMS -exec shasum -a 256 {} \; > SHA256SUMS
  else find . -type f ! -name SHA256SUMS -exec sha256sum {} \; > SHA256SUMS; fi
)
# Publish a fresh archive only; never overwrite existing output.
tar -C "$STAGE" -czf "$STAGE/$NAME.tar.gz" "$NAME"
OUT="$ROOT/dist/$NAME-$(date -u +%Y%m%dT%H%M%SZ).tar.gz"
ln "$STAGE/$NAME.tar.gz" "$OUT" || { echo 'Archive already exists; retry later.' >&2; exit 1; }
printf 'Local package: %s\n' "$OUT"
