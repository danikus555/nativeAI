# NativeAI

Hardware-adaptive local AI runtime. Version **0.0.6 — experimental Metal backend, GPU admission and clean answer formatting**. v0.0.5 and v0.0.6 were physically exercised on the reference Intel Mac; Metal remains experimental.

## Start using Docker (Windows, macOS, Linux)

If Docker Engine with Compose is already installed and running (Docker Desktop on Windows/macOS), run from this checkout:

```sh
docker compose up --build
```

Open [http://127.0.0.1:8765](http://127.0.0.1:8765). Put your trusted GGUF files into `models/` and refresh the catalogue. The first build downloads dependencies **inside the container**, not onto the host. No host CMake, C++ tools, Java, Python or vcpkg are needed. Subsequent launches: `docker compose up`. Stop with `docker compose down`.

This optional **CPU-only container preview** uses the existing C++ core and HTML UI through a local REST adapter. Docker build and real inference in the image are not yet verified. See [Docker operation and limitations](docs/DOCKER.md). Native GPU inference remains a separate native execution option.

## Browser UI on Windows, Linux and macOS (native, v0.0.7 preview)

The C++ core now serves the same HTML/CSS/JS interface itself. No Python, Docker, Node or browser framework is needed.

```bash
./run.sh web          # macOS or Linux: opens http://127.0.0.1:8765/ in the default browser
run.cmd gui           # Windows: same interface in the default browser
./build/nativeai serve --port 8765 --open no   # service only
```

The service binds to 127.0.0.1 only. The browser receives an HttpOnly, SameSite=Strict cookie; other local programs can use the bearer token written to `SETTINGS/api-token` in the workspace (user-only permissions, new on every start, deleted on exit). Foreign Host, Origin and cross-site requests are rejected. One inference runs at a time and can be cancelled; on Windows the child runs in a job object, on POSIX in its own process group, so cancellation and Ctrl-C leave no orphaned processes. The API is the one documented in [docs/api/docker-openapi.yaml](docs/api/docker-openapi.yaml), with `transport: "native"` in `/v1/health`. Every action still runs the same NativeAI CLI command, so admission and policy are unchanged. Internal-network access, TLS and a persistent engine are not implemented yet. Linux tests pass (including ASan and TSan runs); the Windows build is compile- and link-checked with MinGW but not yet run on a physical Windows machine; macOS is not yet tested.

## Start natively on macOS or Linux

Open the cloned repository in Terminal, VS Code or IntelliJ IDEA and run:

```bash
./run.sh
```

For a source checkout, the first run builds locally if no executable exists; later runs use the cached executable. Use `./build.sh` after source updates and `./test.sh` for regression tests. On Windows x64 the equivalents are `build.cmd`, `test.cmd`, and `run.cmd` (PowerShell: `.\run.cmd`). End users of a complete portable archive do not need build tools. See [local build and packaging](docs/PACKAGING.md) for prerequisites, local archive creation, and limitations. No tools or models are downloaded automatically.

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
    ACTIVITY/
    ERROR/
  SETTINGS/      # settings.conf
  CACHE/
```

`start` creates missing directories and the initial settings file; it does not overwrite existing settings. Edit `reserve_percent=25` to a value from 10 through 90 (default 25). Lower values let larger models run on a busy computer but leave less memory for other programs. `status` reports the detected platform, CPU, logical CPU count, physical and OS-reported available RAM, and estimates a resource budget. The estimate subtracts the configured physical RAM reserve from currently available RAM and floors it at zero. macOS uses a Mach-based estimate (total less anonymous, wired and compressed RAM, bounded below by reported free pages); this is a heuristic, not Activity Monitor’s Memory Pressure nor a promise of allocatable memory. Linux uses MemAvailable. The worker recommendation is advisory. Neither is an enforced limit. GPU discovery reports Metal devices on macOS and DRM PCI devices on Linux where available. Dedicated VRAM is reported only when a recognized registry property is present; Metal recommended working set is a separate estimate. Shared GPU RAM is not added to physical RAM. `models` lists .gguf candidates; `inspect` reads bounded metadata, not full tensor validation. CPU inference requires the local engine. No AI sandbox or full adaptive controller is enabled.

## Architecture and roadmap

- C++20 native core; pure resource policy, platform adapter, workspace services, thin CLI.
- Optional CMake static library target `nativeai_core` for future desktop UI / CLI reuse.
- Hardware access via documented OS APIs; no kernel drivers, overclocking or disabling guards.
- Implemented experimentally: GGUF metadata and CPU subprocess adapter; macOS system WebView + HTML/CSS/Vanilla JS. Planned: resource enforcement, monitoring, adaptive scheduler, GPU/edge adapters.
- Planned parallelism: task dependency DAG, bounded worker pool and model-engine batching, subject to resource admission. No blind concurrent requests or duplicate model weights by default.
- Planned governance: default-deny network/tools, workspace isolation, independently enforced policies and fail-closed privileged actions.

See [architecture](docs/ARCHITECTURE.md), [AI engineering context](context.md), [Gherkin requirements](docs/requirements/README.md), [proposed local API](docs/api/openapi.yaml), and [calibration protocol](docs/benchmark/README.md). The v0.0.7 design and offline selector are not integrated runtime features. Gherkin scenarios are specifications, not implemented tests; `./run.sh --test` runs the actual prototype tests.

## Validation

Linux: v0.0.4 launcher, budget, GGUF metadata, UTF-8 streaming, subprocess adapter and CLI tests executed in development; JavaScript syntax checked. macOS Monterey: v0.0.1/v0.0.2 tests and v0.0.3 GUI, llama.cpp build and real CPU inference passed on the first physical Intel Mac. One measured v0.0.3 decode rate was 23.39 tok/s (see reference platform). v0.0.4 GUI displayed a real CPU result at 23.13 tok/s on the reference Mac. v0.0.5 macOS GUI and seven CPU runs were physically validated by the user. v0.0.6 Metal build and execution were physically exercised by the operator on the reference Intel Mac; CPU was faster on the measured 1.5B model. See [engineering analysis](docs/analysys.doc). Windows source adapter and local launcher are under development and not physically validated; Android and Raspberry Pi-specific builds are future work. No safety certification is claimed.

## Resource advisory commands (v0.0.2)

`start` / `status` print counters and a derived NativeAI resource state (not the OS Memory Pressure graph).
`check --required-mib N` compares a caller-supplied memory estimate with the planning ceiling; exits 0 for an advisory pass, 2 for denial or unknown memory, 1 for invalid arguments/configuration. It never allocates the requested memory and does not execute a task.
`watch --samples N` samples up to 120 times (default 5), with approximately one second between observations; stop with Ctrl-C. Escalation is immediate and recovery requires three consecutive lower-severity samples. Counters and resource states are printed to the terminal; no background process or persistent log is created.

Default advisory thresholds: CRITICAL when no RAM budget remains, requested memory exceeds it, or thermal state is critical; WARNING when remaining budget is at most 10% of physical RAM or thermal state is serious. UNKNOWN is fail-closed for memory checks. Warnings advise closing unused apps; NativeAI never terminates other apps. CPU load, swap used and available disk are diagnostic only. Thermal state is not a temperature, and Linux host counters may not represent cgroup limits. No live memory reservation or system-level enforcement is implemented. Experimental Metal admission is described in v0.0.6 below. Storage capacity/available is reported for the workspace file system; 5% and 15% warning thresholds are advisory.

## Desktop GUI — macOS Monterey

From the repository folder:

```bash
./run.sh gui
```

This builds and opens an AppKit window hosting local HTML/CSS/Vanilla JS via WKWebView. No browser server, Electron, Node or account is required. The window communicates with the same CLI/core via a fixed message allowlist and NSTask, with no shell evaluation. Refresh hardware, choose a workspace, list models, inspect requirements and generate a single response. Stop terminates the current NativeAI subprocess, not third-party applications. Output is streamed as available from stdout; stderr carries the technical log. Independent readers avoid blocking one stream on the other. The GUI is intentionally macOS-only at this stage; CLI remains macOS/Linux. UI files are local and external navigation is blocked, but this is not an OS sandbox.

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

The parser bounds header reads and supports little-endian v2/v3 GGUF metadata. The conservative estimate is limited to llama/qwen2 decoder architectures: file bytes + FP16 KV estimate + 25% of file bytes + 1 GiB margin. Unknown architecture/incomplete metadata or insufficient estimated memory denies execution. The estimator is heuristic and not a hard memory cap; full tensor validation remains the external engine's responsibility. Defaults: 1024 context, 128 generated tokens; CLI allows up to 8192 context / 2048 tokens, subject to conservative prompt-byte guard and admission. No GPU offload in v0.0.3–v0.0.5; experimental Metal is described below. No automatic model downloads, persistent model process, arbitrary tools, or persistent chat history. No OS-level filesystem/network sandbox yet; use only trusted local model files and engine.

## v0.0.4 update

Existing engine/model files in .deps and workspace are reused; no engine rebuild or model download is needed for this update. Launch `./run.sh gui`. The GUI supports:

- Separate streaming answer and technical logs, with bounded UTF-8 decoding; performance figures parsed from the engine's final diagnostics (generation and prompt tokens/sec, reported total seconds).
- Live telemetry every four seconds, using a distinct sample process without GPU discovery; CPU and RAM-budget history graphs show up to 60 recent samples, including during inference. Unavailable samples are not converted to zero. The state is advisory and does not change CPU frequency or terminate applications.
- Select context, max output tokens and explicit CPU worker count (never above the current policy recommendation). Default GUI context/output is 2048/256; actual output may stop earlier. Compare thread counts manually under the same conditions.
- Reserve policy of 10–90% (default 25%) saved atomically to the existing settings file, preserving comments. Changes are disabled in the GUI while inference runs.
- Optional Save answer and Save log through a native file picker both defaulting to OUT in v0.0.5; no automatic persistent prompt/output logging.
- CLI `telemetry`, `set-reserve --percent N`, and `run --threads N --context N --tokens N`.

Persistent model loading, conversation history, automatic thread benchmarking, watchdog-based enforcement and general OS isolation are not implemented. Every prompt still starts a fresh engine. Experimental Metal is new in v0.0.6. Live telemetry is observation, not guaranteed closed-loop real-time control.


## v0.0.5 — operational logging

The native logger writes JSON Lines for workspace initialization, model admission, resource samples, reserve changes, inference requests and GUI inference results/errors. An ordinary denial is an activity, not an engine failure. Automatic logs contain no prompts, response text, model filenames, raw engine output or absolute project paths. A manually exported raw diagnostic file can contain sensitive data; it defaults to OUT and requires explicit user action.

Example layout (local calendar date):

```text
LOGS/
  ACTIVITY/
    2026/
      122026/
        15122026.log.gz
        16122026.log
  ERROR/
    2026/
      122026/
        15122026.log.gz
        16122026.log
```

Only days with recorded events get files; ERROR does not get a daily file until an error occurs. Previous days are compressed on the first write of a new day or workspace start, including missed days. No retention deletion or size-based numbering. An interprocess lock serializes appends/rotation; a failed compression or archive collision preserves the original and reports a warning. A hidden lock file stores the last successful rotation day. Existing manually exported flat files are not moved or deleted. Log data values are strings with timestamp, session/request/task identifiers and event codes. The task ID corresponds to the request ID for this single-task prototype.

GUI answer streaming filters known end markers, including chunk boundaries; the same cleaned answer is saved. CLI inference still execs the engine directly, so CLI terminal output and completion are not postprocessed; completed inference metrics are recorded by the GUI. Errors before a workspace is resolved are reported to stderr only. No OS sandbox, cryptographic logging, or hard real-time guarantees are claimed.

Tests cover concurrent writers, day/month/year rollover, restart catch-up, gzip integrity, no overwrite, symlink skipping and split marker removal. 


## Experimental Vulkan GPU on Windows

The portable Windows package can include `bin\llama-cli-vulkan.exe`: llama.cpp b5046 built with `GGML_VULKAN=ON`, statically linked, importing only system DLLs and `vulkan-1.dll`, which NVIDIA, AMD and Intel graphics drivers install. No CUDA or SDK install. `run.cmd` sets `NATIVEAI_VULKAN_ENGINE` when that file is present.

A GPU is eligible when DXGI reports at least 1 GiB of dedicated video memory; smaller carve-outs are treated as integrated. llama.cpp's Vulkan backend uses every discrete GPU by default, so the smallest eligible card governs. Admission keeps 25% of driver-reported dedicated memory in reserve (a capacity, not free VRAM), places the requested share of the model estimate (`layers / (blocks + 1)`) on the GPU and the rest plus 256 MiB of staging in host RAM. When the GPU share does not fit, Check requirements names the largest layer count that does. Metal admission is unchanged. Status: cross-compiled and unit-tested here; not yet run on a physical Windows GPU.

## v0.0.6 — experimental Metal on macOS

Existing CPU operation remains the default. The separate Metal engine is built explicitly:

```bash
./setup-engine.sh --metal
./run.sh gui
```

The pinned b5046 source uses the system default Metal device upstream. NativeAI applies a small checked device-selection patch in a separate Git worktree (.deps/llama-metal), leaving .deps/llama.cpp and its CPU executable unchanged. It selects a dedicated eligible Metal device using registry ID, not the integrated GPU. No driver installation or system configuration changes. NativeAI uses an embedded Metal shader source build and disables BF16 as a compatibility experiment. Monterey, Radeon and actual supported operations are not confirmed until the physical run succeeds; a Metal build alone does not establish support. A model can still run some operators on CPU.

Start with CPU baseline, then select Metal with seven GPU layers. Run Check requirements before Generate. Set seed 42 for reproducible comparisons, keeping the prompt, context, output limit and thread count constant. For Qwen2.5 with 28 blocks, try 7, 14, 21 and 29 layers only after the previous run succeeds. The engine includes the output layer in its full offload count. Technical logs must show selected device and actual offloaded layers; this is placement evidence, not proof every operator executes on GPU. Watch macOS thermal state and memory pressure. If Metal fails, select CPU and retry manually. No automatic replay of a partially generated answer.

CLI example:

```bash
./run.sh inspect --model qwen2.5-1.5b-instruct-q4_k_m.gguf --context 2048 --gpu-layers 7
./run.sh run --model qwen2.5-1.5b-instruct-q4_k_m.gguf --prompt "Explain how a CPU works." --context 2048 --tokens 256 --threads 9 --gpu-layers 7 --seed 42
```

GPU admission uses 75% of the smaller available reported capacity and recommended working set (if both available), or the working set alone. It conservatively requires the *full* model estimate to fit even for partial offload, and still checks CPU RAM; shared/integrated devices are not selected. This is a fixed planning margin, not free VRAM, not an OS quota, and not dynamic thermal control. Unknown device or budget, missing Metal executable, or serious/critical thermal state denies Metal admission. GPU telemetry is not yet a live utilization measurement. Adaptive runtime control and robust stop-reason reporting remain future work.

The GUI formats a small safe Markdown subset using text nodes (no generated HTML, links, scripts or external libraries); raw answer saving is unchanged. Token-limit detection is explicitly heuristic from engine eval counters. GPU placement count is extracted from backend diagnostics when available.

Reference v0.0.5 measured on Intel i7-9750H, macOS Monterey: six CPU-only short tests mean generation 22.27 tok/s; one context-4096 long run 20.67 tok/s, 95.05 s, 9 threads, thermal nominal to fair after roughly 50 s. Different prompts/seeds, not a standardized benchmark.
