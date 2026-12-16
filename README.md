# NativeAI

Hardware-adaptive local AI runtime. Version **0.0.3 — native macOS GUI and experimental CPU inference adapter**. Real model inference and the GUI require physical validation.

## Start on macOS or Linux

Open the cloned repository in Terminal, VS Code or IntelliJ IDEA and run:

```bash
./run.sh
```

On an Intel Mac with macOS Monterey, the intended compiler is Apple Clang from the Command Line Tools. If they are not installed, run `xcode-select --install` once, complete the installation, then retry. Linux requires a C++20-capable compiler and Bash. No Docker, CMake, JVM, Node.js, Python, cloud services or paid CI are required by the launcher. No tools or models are downloaded automatically. The launcher rebuilds from source and runs the CLI. CMake is required only for the optional external inference engine setup.

```bash
./run.sh start --workspace "$HOME/Documents/NativeAI"
./run.sh status --workspace "$HOME/Documents/NativeAI"
./run.sh models --workspace "$HOME/Documents/NativeAI"
./run.sh check --required-mib 8192 --workspace "$HOME/Documents/NativeAI"
./run.sh watch --samples 5 --workspace "$HOME/Documents/NativeAI"
./run.sh --test
./run.sh --help
```

Default workspace: `NativeAI-data/` relative to the current directory. Paths with symlink components are rejected; for external disks use their real path. Build artifacts remain in `build/` (ignored by Git). If executable bits are unavailable, `bash run.sh` also works. CMake is optional for IDE integration: `cmake -S . -B build-cmake && cmake --build build-cmake && ctest --test-dir build-cmake`.

## Workspace

```text
NativeAI-data/
  IN/
    MODELS/      # local .gguf candidate files
    PROJECTS/
    DOCUMENTS/
  OUT/
  WORKSPACE/
  LOGS/
  SETTINGS/      # settings.conf
  CACHE/
```

`start` creates missing directories and the initial settings file; it does not overwrite existing settings. Edit `reserve_percent=25` to a value from 25 through 90 for this prototype. `status` reports the detected platform, CPU, logical CPU count, physical and OS-reported available RAM, and estimates a resource budget. The estimate subtracts the configured physical RAM reserve from currently available RAM and floors it at zero. macOS uses a Mach-based estimate (total less anonymous, wired and compressed RAM, bounded below by reported free pages); this is a heuristic, not Activity Monitor’s Memory Pressure nor a promise of allocatable memory. Linux uses MemAvailable. The worker recommendation is advisory. Neither is an enforced limit. GPU discovery reports Metal devices on macOS and DRM PCI devices on Linux where available. Dedicated VRAM is reported only when a recognized registry property is present; Metal recommended working set is a separate estimate. Shared GPU RAM is not added to physical RAM. `models` lists .gguf candidates; `inspect` reads bounded metadata, not full tensor validation. CPU inference requires the local engine. No AI sandbox or full adaptive controller is enabled.

## Architecture and roadmap

- C++20 native core; pure resource policy, platform adapter, workspace services, thin CLI.
- Optional CMake static library target `nativeai_core` for future desktop UI / CLI reuse.
- Hardware access via documented OS APIs; no kernel drivers, overclocking or disabling guards.
- Implemented experimentally: GGUF metadata and CPU subprocess adapter; macOS system WebView + HTML/CSS/Vanilla JS. Planned: resource enforcement, monitoring, adaptive scheduler, GPU/edge adapters.
- Planned parallelism: task dependency DAG, bounded worker pool and model-engine batching, subject to resource admission. No blind concurrent requests or duplicate model weights by default.
- Planned governance: default-deny network/tools, workspace isolation, independently enforced policies and fail-closed privileged actions.

See [architecture](docs/ARCHITECTURE.md) and [Gherkin requirements](docs/requirements/README.md). Gherkin scenarios are specifications, not implemented tests; `./run.sh --test` runs the actual prototype tests.

## Validation

Linux: v0.0.3 launcher, budget, GGUF metadata, subprocess adapter and CLI tests executed in development; JavaScript syntax checked. Actual llama.cpp download/build was blocked by the development environment TLS trust failure; no real inference or physical macOS GUI test was performed. macOS Monterey: v0.0.1 and v0.0.2 launcher and unit/CLI tests passed on the first physical Intel Mac. Both Metal GPUs were discovered; the 8 GiB admission request was correctly denied. The follow-up IOKit deprecation fix awaits a rerun. Windows, Android, GPU execution and Raspberry Pi-specific builds are future work. No safety certification is claimed.

## Resource advisory commands (v0.0.2)

`start` / `status` print counters and a derived NativeAI resource state (not the OS Memory Pressure graph).
`check --required-mib N` compares a caller-supplied memory estimate with the planning ceiling; exits 0 for an advisory pass, 2 for denial or unknown memory, 1 for invalid arguments/configuration. It never allocates the requested memory and does not execute a task.
`watch --samples N` samples up to 120 times (default 5), with approximately one second between observations; stop with Ctrl-C. Escalation is immediate and recovery requires three consecutive lower-severity samples. Counters and resource states are printed to the terminal; no background process or persistent log is created.

Default advisory thresholds: CRITICAL when no RAM budget remains, requested memory exceeds it, or thermal state is critical; WARNING when remaining budget is at most 10% of physical RAM or thermal state is serious. UNKNOWN is fail-closed for memory checks. Warnings advise closing unused apps; NativeAI never terminates other apps. CPU load, swap used and available disk are diagnostic only. Thermal state is not a temperature, and Linux host counters may not represent cgroup limits. No GPU compute, live memory reservation or system-level enforcement is implemented. Storage capacity/available is reported for the workspace file system; 5% and 15% warning thresholds are advisory.

## Desktop GUI — macOS Monterey

From the repository folder:

```bash
./run.sh gui
```

This builds and opens an AppKit window hosting local HTML/CSS/Vanilla JS via WKWebView. No browser server, Electron, Node or account is required. The window communicates with the same CLI/core via a fixed message allowlist and NSTask, with no shell evaluation. Refresh hardware, choose a workspace, list models, inspect requirements and generate a single response. Stop terminates the current NativeAI subprocess, not third-party applications. Output is displayed when the task ends. The GUI is intentionally macOS-only at this stage; CLI remains macOS/Linux. UI files are local and external navigation is blocked, but this is not an OS sandbox.

## First local model

1. Start the GUI or CLI to create the workspace.
2. Install a Monterey-compatible CMake from https://cmake.org/download/ (the launcher detects the standard /Applications/CMake.app installation). CMake is not required for GUI/diagnostics.
3. Explicitly build the external CPU-only engine, pinned to upstream release tag b5046:

   ```bash
   ./setup-engine.sh
   ```

   It fetches source from https://github.com/ggml-org/llama.cpp and builds with two parallel jobs. The build/download is opt-in. The tag is an older compatibility candidate, not independently security-audited or physically validated. Do not load models from untrusted sources. If the build fails, send the error output. A separately built trusted compatible llama-cli can be supplied via NATIVEAI_ENGINE.

4. Download the publisher's **qwen2.5-1.5b-instruct-q4_k_m.gguf** (about 1.12 GB) from https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct-GGUF/tree/main and place it in the chosen workspace's IN/MODELS. No model is included in Git.
5. Refresh models in the GUI, choose it, and select Check requirements, then Generate. Equivalent CLI:

   ```bash
   ./run.sh inspect --model qwen2.5-1.5b-instruct-q4_k_m.gguf
   ./run.sh run --model qwen2.5-1.5b-instruct-q4_k_m.gguf --prompt "Explain what a CPU does."
   ```

The parser bounds header reads and supports little-endian v2/v3 GGUF metadata. The conservative estimate is limited to llama/qwen2 decoder architectures: file bytes + FP16 KV estimate + 25% of file bytes + 1 GiB margin. Unknown architecture/incomplete metadata or insufficient estimated memory denies execution. The estimator is heuristic and not a hard memory cap; full tensor validation remains the external engine's responsibility. Defaults: 1024 context, 128 generated tokens; CLI allows up to 8192 context / 256 tokens, subject to conservative prompt-byte guard and admission. No GPU offload, automatic model downloads, background inference, arbitrary tools, or persistent chat history. No OS-level filesystem/network sandbox yet; use only trusted local model files and engine.
