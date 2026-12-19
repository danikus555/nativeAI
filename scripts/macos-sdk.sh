# Sourced by build.sh and setup-engine.sh on macOS. No downloads, no system changes.
# Command Line Tools can leave a newer SDK (e.g. MacOSX12.1.sdk) as the default next to an
# older clang (Big Sur). Clang older than 13 cannot parse SDK 12+ Foundation headers
# ("function does not return NSString"). In that case use the newest MacOSX11 SDK if present.
nativeai_pick_macos_sdk() {
  [[ "$(uname -s)" == Darwin && -z "${SDKROOT:-}" ]] || return 0
  local cc="${1:-c++}" clang_major sdk_version sdk_dir candidate
  clang_major="$("$cc" -dumpversion 2>/dev/null | cut -d. -f1)"
  sdk_version="$(xcrun --show-sdk-version 2>/dev/null | cut -d. -f1)"
  [[ "$clang_major" =~ ^[0-9]+$ && "$sdk_version" =~ ^[0-9]+$ ]] || return 0
  (( clang_major < 13 && sdk_version >= 12 )) || return 0
  sdk_dir="$(dirname -- "$(xcrun --show-sdk-path)")"
  candidate="$(ls -d "$sdk_dir"/MacOSX11*.sdk 2>/dev/null | sort -V | tail -n 1 || true)"
  if [[ -n "$candidate" ]]; then
    export SDKROOT="$candidate"
    echo "Using $(basename -- "$candidate") because Apple clang $clang_major cannot read the macOS $sdk_version SDK." >&2
  else
    echo "Apple clang $clang_major cannot read the macOS $sdk_version SDK headers and no MacOSX11 SDK was found." >&2
    echo 'Reinstall matching Command Line Tools: sudo rm -rf /Library/Developer/CommandLineTools && xcode-select --install' >&2
    return 1
  fi
}
