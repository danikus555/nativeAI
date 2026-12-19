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

## V0.0.7 — proposed: live hardware telemetry, API and adaptive calibration

Status: design only. v0.0.6 was physically exercised on the reference Intel Mac on 16–17 December 2026; see [engineering analysis](analysys.doc) and [benchmark protocol](benchmark/README.md). CPU-only 4 threads is the provisional daily choice for the measured Qwen2.5 1.5B Q4_K_M workload, not a global default. See [agent engineering context](../context.md) and [API contract](api/openapi.yaml).

### Functional boundaries

```mermaid
flowchart TD
  GUI[Desktop UI] --> UC[Application service]
  CLI[CLI] --> UC
  EXT[External local client] --> API[Authenticated loopback REST / SSE]
  API --> UC
  UC --> POL[Governance + admission policy]
  POL --> Q[Bounded single-flight coordinator]
  Q --> ENG[CPU / Metal engine adapter]
  Q --> CAL[Calibration runner]
  CAL --> REC[Deterministic recommendation policy]
  ENG --> TEL[Telemetry sampler]
  REC --> TEL
  POL --> TEL
  TEL --> HAL[Native hardware providers]
  HAL --> OS[Mach / IOKit / Metal / Linux proc + DRM]
  UC --> LOG[Redacted event journal]
  Q --> LOG
```

Keep a modular monolith and stable interfaces, not microservices. Extract application use cases from CLI/GUI into core before exposing HTTP. One owner of inference admission/cancellation and a shared single-flight queue across frontends; no competing independent CLI and daemon jobs. When API service is running, GUI/CLI submit via its authenticated transport or an equivalent shared coordinator; stand-alone CLI retains offline operation with an interprocess workspace lease that denies concurrent service ownership. Scope all state by workspace, with separate immutable hardware/model capability snapshots. Lifecycle: queued → admitted → running → completed/failed/cancelled; deny or timeout before start; no silent replay or fallback (explicit user retry).

### RES-07: continuous CPU and GPU telemetry

- Sample total CPU (0–100% across logical CPUs) and NativeAI engine process-tree CPU (explicit normalization and denominator), RAM estimate/free/pressure, swap delta, disk and thermal state; elapsed monotonic time and wall UTC. Use delta counters, first sample unavailable, counter reset/wrap invalidates interval. Optional per-core CPU metrics. Distinguish OS thermal status from temperature; report temperature/power only where trustworthy and available.
- Discover every GPU separately: integrated, dedicated and external, stable per-session ID (Metal registry ID or platform device identity), vendor, memory class, backend eligibility; enumerate at start and on topology changes/manual refresh. macOS: Metal capability discovery + IOKit IOAccelerator performance statistics via native APIs, match registry identity rather than label/order, release all handles; Linux: DRM/sysfs/proc where supported. No shell parsing in production; test driver-specific adapters against sanitized fixtures. Handle no GPU, sleeping GPU, hotplug/unplug, duplicate names, unsupported driver and permission failure. Keep Intel and AMD utilization separate; never infer GPU inference from graphics/UI activity.
- Per GPU: optional utilization with metric kind (overall vs current p-state vs engine unit), dedicated capacity, driver-reported VRAM used, GART mapped bytes, recommended working set, actual backend allocations if verified, and recovery count. Do not add GART, buffers and VRAM or shared memory to host RAM; no free-VRAM assertion from working set. Reject overflow/wrapped counters (e.g. unsigned-near-max), impossible ranges, mismatched device ID and stale data. Missing != zero; sleeping state distinct from unknown unless OS proves it. Never fabricate utilization. All values carry unit, source, timestamp, status (`valid`, `unavailable`, `stale`, `invalid`) and optional reason. Never emit raw serials or globally persistent device identifiers to API/logs.
- Proposed sample interval 2 s active and 5 s idle; refresh topology less frequently/event-driven. Use one sampler per process/service, bounded ring buffer (e.g. 300 samples), monotonic timestamp; mark stale after 3 intervals; configurable limits. GUI/API consume snapshots, no independent heavy polling. Render CPU, process CPU, RAM, thermal and one card per GPU even if not selected; show no-GPU/unavailable states honestly. CPU and GPU metrics remain visible during inference/calibration. Log transitions, not every raw metric by default; opt-in bounded diagnostic export.
- Admission preserves >=25% host reserve and existing conservative GPU planning reserve. Unknown critical host memory denies new inference; unknown GPU eligibility/capacity denies Metal calibration, CPU remains eligible if host checks pass. Thermal serious/critical, memory pressure escalation or device removal stops calibration; critical runtime condition cancels owned workload, never external apps. Hysteresis/recovery with three valid safe samples; no automatic restart. Device/OS firmware retain safety control. Resource estimates are not enforced quotas; actual OS containment remains a separate milestone.

### ACC-07: empirical profile calibration

Opt-in runner measures CPU 1,2,4,6,9 and physical/logical core-aware capped alternatives; Metal candidate layer counts 0,25%,50%,75%,100% only on verified eligible device, with CPU thread variants. Cap combinations/time and use a shortlist. Fixed prompt/token counts, warm-up, repeated trials, controlled load, cooldown and held-out verification. Track latency, generation and prompt speed, CPU/process load, peak RSS, swap delta, per-device usage, thermal, successful completion and cancellation; no energy claim without measured power. Reject unsafe/invalid trials before scoring. Recommend Eco/Balanced/Performance using transparent constraints; include evidence, reason, uncertainty, sample count, policy version, hardware/profile signature and expiry. No result or stale/mismatched model/engine/device → safe existing CPU policy and recommendation unavailable, not a guessed optimum. Apply only after owner selects profile (or explicitly opts into between-request automatic recommendations); no runtime layer migration. [Protocol and executable offline reference](benchmark/README.md).

### API-07: API-first local integration

The proposed OpenAPI 3.1 file is a contract, not shipped service. Explicit launch binds 127.0.0.1 only by default; no LAN/public bind, CORS or unauthenticated inference. Authenticate all operational methods using locally generated bearer credentials stored with restrictive permissions in OS credential storage / protected config; never in URLs/logs or model prompts. Enforce host/origin validation and authorization by scope (`read`, `infer`, `calibrate`, `cancel`), ownership of requests, request size, quotas, deadlines and single-flight admission; reject arbitrary engine args, model paths and commands. Expose opaque model IDs from allowlisted local catalogue. Use JSON error envelope and request ID; 401/403/409/413/422/429/503 semantics; never leak paths/stack traces. SSE progress/output uses bounded queues/backpressure with explicit terminal event and safe JSON encoding; disconnect cancels only with explicit configured ownership policy or deadline, not another user's request. Retain bounded job metadata, no prompt persistence by default. Version `/v1`, document breaking changes; external clients can submit, observe and cancel inference. OpenAI-compatible routes are deferred until separately specified and tested. No network access for model itself.

### Hazard and verification register (initial)

| ID | Hazard | Control | Verification |
|---|---|---|---|
| H-01 | Memory exhaustion / thermal overload | conservative admission, sampling, bounded cancellation | RES-07 pressure and thermal fixtures; physical stress test |
| H-02 | GPU misidentification or unplug | per-device binding, freshness/validity, abort on removal | dual-GPU, sleep, unplug tests |
| H-03 | Untrusted client bypass or overload | auth/scope, bounded requests, shared coordinator | API-07 negative and race tests |
| H-04 | Stale or biased calibration recommends unsafe profile | repeated valid trials, constraints, expiry, user approval | ACC-07 failure/selection fixtures + physical repeats |
| H-05 | Prompt injection / leakage / untrusted model | tool deny, allowlist, redacted logs, untrusted output rendering | GOV-07 injection and log tests |
| H-06 | Lost child, locked resource, corrupted state | RAII, deadline, cancellation, atomic writes | fault injection and restart recovery |

Residual risk remains open until controls and acceptance evidence are reviewed; project owner accepts residual noncritical risk, not the AI. No certification asserted. Implement in order: telemetry contracts/provider tests → calibration + recommendation policy → shared coordinator + OpenAPI/HTTP adapter → physical regression/independent review. No version release until acceptance gates pass.

## Cross-platform distribution boundary (PR #9)
Source build and tests are separate from packaging and execution. Portable consumer launchers resolve bundled executables relative to their own directory; no compiler fallback for incomplete bundles. CPU engine and app-local runtime dependencies are staged independently of the mutable workspace. See [ADR-PKG-01 and verification gates](PACKAGING.md). Windows and macOS packages require native target verification; API/GUI scope is unchanged.

## Optional Docker distribution (implemented source preview)

Browser → loopback-published HTTP adapter → existing native CLI → shared C++ policy and Linux platform adapter → bundled CPU llama.cpp. Native macOS UI/CLI remain separate transports over the same policy. This is not the full planned REST service; see [Docker ADR and operations](DOCKER.md) and [implemented subset contract](api/docker-openapi.yaml). Container telemetry describes visible Linux VM/cgroup resources rather than Windows/macOS physical sensors.


## V0.0.7 — native local web service (implemented, Linux-tested)

`nativeai serve` replaces the macOS-only window and the Python Docker transport as the common front end. `src/server.cpp` holds the portable HTTP/1.1 service, request validation, single-flight job coordinator and token handling; `include/nativeai/os_service.hpp` is the OS boundary (loopback sockets, child processes, executable path, stop signal, secure random, private files) with `posix_service.cpp` (POSIX sockets, fork/exec, process groups, /dev/urandom) and `windows_service.cpp` (Winsock, CreateProcessW with an explicit inherited-handle list, job objects with kill-on-close, BCryptGenRandom, ShellExecuteW). `json_lite.cpp` parses only flat request objects and emits ASCII-escaped JSON; `sha256.cpp` provides opaque model IDs and will back the model allowlist.

```mermaid
flowchart LR
  B[Browser: ui/index.html + web-bridge.js] -->|cookie, same origin| S[nativeai serve on 127.0.0.1]
  C[Local client] -->|bearer token| S
  S -->|fixed argv, no shell| CLI[nativeai CLI: status, inspect, run, set-reserve]
  CLI --> ENG[llama-cli]
```

The CLI stays the application boundary, so admission and policy are identical for GUI, CLI and API. The macOS AppKit window remains available. Not yet: persistent engine, internal-network listener with TLS, OS sandbox, typed telemetry schema. The Docker image still uses the Python transport and can move to the native service once a container-only listener option exists.
