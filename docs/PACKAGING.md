# Local builds and portable distribution (PR #9)

ADR-PKG-01 / NA-PLT, NA-OPS, NA-VER: separate developer tools from consumer runtime. Git contains source only. No CI, hosted build, automatic installation or model download. Build separately per target OS/architecture/ABI on trusted local hardware. A portable archive is not a universal executable.

## End user

Extract the entire archive to a writable local folder; do not move individual executables away from bundled libraries. Open a terminal there. Windows: `run.cmd` (PowerShell: `.\run.cmd`); macOS/Linux: `./run.sh`. `--version` checks startup, `start` initializes NativeAI-data in the current working directory. macOS additionally supports `./run.sh gui`. Place a trusted GGUF in NativeAI-data/IN/MODELS; use the existing `run --model ... --prompt ...` CLI. No CMake, compiler, vcpkg or engine install on the consumer machine. OS and applicable GPU drivers remain prerequisites. No model or private workspace is bundled. Check SHA256SUMS against trusted release evidence; hashes alone do not authenticate the publisher. Use only archives from trusted maintainers. Windows signing and macOS notarization are not implemented; do not bypass OS protection.

## Developer (source checkout)

| Task | macOS/Linux | Windows 11 x64 |
|---|---|---|
| Build locally | ./build.sh | build.cmd |
| Build and execute tests | ./test.sh | test.cmd |
| Run cached binary (first source run builds if absent) | ./run.sh | run.cmd |
| Compatibility test alias | ./run.sh --test | run.cmd --test |
| Package existing build | ./package.sh /path/llama-cli /path/notices | package.cmd C:\path\llama-cli.exe C:\path\notices [C:\path\approved-runtime-dlls] |

Unix build requires C++20, zlib development files, Bash; macOS also Command Line Tools. Windows build requires Visual Studio C++ Build Tools, CMake, locally installed vcpkg zlib for x64-windows-static (set VCPKG_ROOT). Use a Visual Studio Developer Command Prompt for packaging (CMake 3.21+ and dumpbin). If an older build-windows cache uses another configuration, move it aside explicitly before rebuilding. No prerequisite installation is performed by these launchers.

Build the trusted CPU inference engine separately from pinned llama.cpp b5046, with shared libraries, CURL, CUDA and Metal disabled (use existing explicit ./setup-engine.sh on Unix; it clones only when explicitly invoked). For Windows, run `build-engine.cmd C:\path\llama.cpp` against a trusted local b5046 checkout (no clone/download). The output is build-engine-windows/bin/Release/llama-cli.exe. Engine compilation is not part of package.cmd. CPU ISA compatibility still requires target testing. Optional macOS Metal package: append the patched local Metal llama-cli path and its notices directory to package.sh. Use the existing approved selector patch. Package scripts do not fetch or build the supplied engine. Operator must verify its provenance, revision, target architecture, licenses and SHA256 before packaging. Include notices for llama.cpp, zlib and any redistributed runtimes/libraries; notices are operator-supplied, not automatically license-reviewed.

Linux packages copy non-glibc libraries reported by ldd; use a compatible Linux base ABI (glibc/loader and kernel remain OS provided). Build on the oldest supported distribution rather than assume Debian build compatibility with all Linux distributions. Only run ldd on trusted local executables. macOS packages use statically linked engine plus OS frameworks/libraries; reject non-system dylibs rather than emit non-relocatable archives. Windows collects recursive PE import dependencies with CMake/dumpbin, fails on missing/conflicting DLLs, omits OS DLLs and requires an approved redistributable directory for Microsoft runtime DLLs if needed. Dynamically loaded engine plugins are not discovered by import scanning; use a CPU-only static engine, not a plugin-based engine build. GPU driver/runtime redistribution is outside this ADR.

Archives are written locally under dist/, with no overwrite, no Git upload and no user data. Package includes SHA256 manifest and consumer launcher. Package creation runs staged --version checks for NativeAI and engine; these are smoke tests, not inference verification. Test actual extraction on clean target without developer tools and run real inference using owner-provided GGUF before release.

## Acceptance and residual risk

- PKG-01: packaged startup never triggers source build; incomplete package must fail without fallback.
- PKG-02: archive relocation and checksums; no workspace/settings/logs/models.
- PKG-03: missing engine/notice or unresolved library fails packaging; do not substitute a stub in production.
- PKG-04: existing regression suite remains; mock package smoke is not real inference.
- PKG-05: platform-native runtime/ABI compatibility, signature, licenses, and clean-machine physical inference are release gates.
- Existing Windows logger and filesystem/process portability are incomplete/unverified; previous Windows CTest excludes POSIX-specific tests (model/logger/CLI); UTF-8 test is now included on Windows. REST service, universal GUI, and server mode remain unimplemented; this is a packaging change, not a claim of full PR acceptance.

## Verification evidence for this change

Linux x86_64 Debian 13 development environment: `bash -n run.sh build.sh test.sh package.sh tests/launchers_test.sh` succeeded (individual syntax checks also run); `./test.sh` passed budget, model metadata/argv/GPU planner, UTF-8, logger/answer filter, CLI and relocated packaging fixture tests. Linux fixture archive bundled libgcc_s, libstdc++ and libz and passed SHA256 checks and startup in a path containing spaces; missing engine packaging and incomplete distribution startup correctly failed. The fixture archive was temporary, not a distributable inference product.

No CMake, PowerShell, Windows/macOS target or real llama-cli build was available in this environment. Windows/macOS executables and archive tooling are implemented but unbuilt/unexecuted here; actual runtime, real engine and clean-machine verification remain open. No release or main merge performed.

For an optional local Docker deployment without host build tools, see [Docker operations](DOCKER.md). This is separate from native portable archives.
