# Architecture — initial implementation and target

## V0.0.1 (implemented)

CLI (`src/main.cpp`) → core policy (`budget.cpp`) / workspace service (`workspace.cpp`) → OS adapter (`platform/posix.cpp`). Public interfaces are in `include/nativeai`; the optional CMake library is a native static library, not a stable ABI yet. Linux uses `/proc` and macOS uses `sysctl`/Mach memory counters. No model is executed and no daemon runs. The telemetry snapshot is diagnostic; memory limits and worker counts are planning estimates, not physical resource locks. Workspace symlink checks are preventative checks only, not a sandbox or race-resistant authorization boundary.

## V0.0.2 (implemented, Linux and macOS Monterey tested)

The OS adapter exposes system memory counters, aggregate CPU load, physical cores where discoverable, swap used, workspace free space, and GPU discovery. A macOS-only Objective-C++ bridge reads Metal devices and NSProcessInfo thermal state through Apple frameworks; C++ policy is portable. Metal working-set recommendation and physical VRAM are kept separate. Linux DRM vendor/device IDs are reported where accessible. Missing telemetry is explicit.

`pressure.cpp` is a deterministic advisory policy; `check` denies an estimated request above its memory budget. `watch` uses a three-sample recovery filter. Linux tests exercise boundary values and denial, not actual allocation. Nothing kills external processes, changes CPU power settings or runs a model. No real-time deadline or OS quota is guaranteed.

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
3. V0.0.4 — controller, watchdog and tests with injected telemetry, scheduler and serialized task execution.
4. V0.0.5 — native workspace isolation, governance controls and minimal WebView desktop UI.
5. Later — validated GPU backends, bounded parallel DAG execution, Raspberry Pi, Windows and Android adapters.
