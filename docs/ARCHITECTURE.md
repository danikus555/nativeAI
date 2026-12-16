# Architecture — initial implementation and target

## V0.0.1 (implemented)

CLI (`src/main.cpp`) → core policy (`budget.cpp`) / workspace service (`workspace.cpp`) → OS adapter (`platform/posix.cpp`). Public interfaces are in `include/nativeai`; the optional CMake library is a native static library, not a stable ABI yet. Linux uses `/proc` and macOS uses `sysctl`/Mach memory counters. No model is executed and no daemon runs. The telemetry snapshot is diagnostic; memory limits and worker counts are planning estimates, not physical resource locks. Workspace symlink checks are preventative checks only, not a sandbox or race-resistant authorization boundary.

## V0.0.2 (implemented, Linux and macOS Monterey tested)

The OS adapter exposes system memory counters, aggregate CPU load, physical cores where discoverable, swap used, workspace free space, and GPU discovery. A macOS-only Objective-C++ bridge reads Metal devices and NSProcessInfo thermal state through Apple frameworks; C++ policy is portable. Metal working-set recommendation and physical VRAM are kept separate. Linux DRM vendor/device IDs are reported where accessible. Missing telemetry is explicit.

`pressure.cpp` is a deterministic advisory policy; `check` denies an estimated request above its memory budget. `watch` uses a three-sample recovery filter. Linux tests exercise boundary values and denial, not actual allocation. Nothing kills external processes, changes CPU power settings or runs a model. No real-time deadline or OS quota is guaranteed.

## V0.0.3 (CPU inference physically validated on Intel Monterey)

The macOS AppKit/WKWebView frontend uses local HTML/CSS and JavaScript. The Objective-C++ bridge invokes the same native CLI with fixed argument arrays (no shell). A single process per window is tracked and can be stopped. No local HTTP server or web framework. GUI output is captured up to 1 MiB and reported upon exit. Access outside selected workspace is not guaranteed to be blocked at the OS level.

The new model module reads bounded GGUF metadata and computes an FP16 KV + file + runtime margin estimate for llama/qwen2. A resource admission check gates the external CPU-only llama-cli adapter; it uses execv without shell interpretation. Install is explicit and source tag b5046 is a compatibility candidate. The model reader is not a full GGUF validator or sandbox. Storage threshold warnings use statvfs volume data, not RAM. Tests use synthetic metadata and /bin/echo as an argv/launch fixture; real engine and GUI subsequently passed a physical test on Intel Monterey (see reference platform).

## V0.0.4 (implemented; user physical inference run reported)

Two independently drained process pipes carry engine answer and diagnostics. The GUI receives bounded UTF-8 text chunks without interpreting model text as HTML; performance measurements are parsed from final engine diagnostics. A separate low-frequency telemetry process samples without GPU discovery, plus a bounded graph history. Explicit reserve update uses a temporary file and atomic rename, and the CLI caps requested CPU threads according to the policy. User-initiated exports use the native file chooser. No actual OS-enforced quota, persistent engine or automatic adaptive tuning yet.

## Target (not implemented)

```mermaid
flowchart TD
  UI[Desktop WebView UI / CLI / API] --> UC[Application use cases]
  UC --> GOV[Governance and policy enforcement]
  GOV --> SCH[DAG scheduler / admission controller]
  SCH --> ENG[Inference engine interface]
  ENG --> CPU[CPU / GPU engine adapters]
  SCH <--> ACC[Adaptive compute controller / watchdog]
  ACC --> HAL[OS hardware abstraction]
  CPU --> HAL
  HAL --> OS[macOS / Linux / Windows / Android APIs]
```

The controller is software, inspired by embedded feedback systems; it targets soft real-time behavior on general-purpose OSes, not certified hard real-time. Hardware safety remains under firmware and OS control. Each inference engine exposes measured capabilities and cancellation, memory estimation and scheduling features. Independent DAG nodes may run concurrently only when memory, threads, deadline, thermal and engine concurrency constraints allow it. Data dependencies and policy/resource contention serialize tasks as needed. Model weights should be shared where the backend safely supports it. A deterministic policy core and simulator should precede automatic tuning. Never give raw shell or network access to a model by default. Detailed acceptance criteria live under `requirements/`.

## Proposed next milestones

1. V0.0.2 — telemetry and advisory policy implemented; Intel macOS Monterey diagnostics and unit/CLI tests passed. GGUF metadata parsing deferred to V0.0.3.
2. V0.0.3 — pinned inference dependency, CPU inference, cancellation, bounded context and memory admission.
3. V0.0.4 — streaming, telemetry, controls and measured outputs. Full controller, watchdog, scheduler, and persistent engine deferred to later releases.
4. V0.0.5 — native workspace isolation, governance controls and expanded WebView desktop UI.
5. Later — validated GPU backends, bounded parallel DAG execution, Raspberry Pi, Windows and Android adapters.


## V0.0.5 — operational log service

Core and macOS GUI reuse one C++ logger module with zlib compression and POSIX interprocess locking. There are separate ACTIVITY and ERROR streams with local calendar year/month-year/day paths, daily catch-up compression, non-destructive handling of failures and no automatic retention deletion. GUI sessions propagate a request ID into CLI subprocesses. No raw inference data is written automatically. The answer stream gains a bounded prefix filter for known engine end markers. This is diagnostic logging, not an OS security boundary or an immutable audit trail.


## V0.0.6 — experimental Metal

A separate pinned engine worktree and build isolates Metal from the baseline CPU binary. The hardware adapter exposes Metal registry IDs; a pure conservative GPU planner selects the eligible dedicated GPU and caps its planning ceiling at 75% of the smaller known capacity/recommended working set. Core admission keeps the full host RAM estimate, and engine argument delivery uses execv (no shell). An explicit registry ID patch binds the experimental engine to the GPU chosen by core. No automatic fallback/replay; user can rerun CPU mode. GPU utilization, operator-level GPU validation, live adaptive scheduling and OS-enforced limits are not implemented. 
