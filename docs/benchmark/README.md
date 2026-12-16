# ACC-07 calibration protocol and acceptance tests

Design v0.0.7. The reference selector is an executable **offline example**, not integrated with NativeAI and not a hardware benchmark. The Gherkin file specifies future acceptance. Run `python3 -m unittest discover -s docs/benchmark -p 'test_*.py' -v` from repo root. Production policy must be ported to the C++ core with equivalent fixtures; Python is not a runtime dependency.

## Physical benchmark plan

1. Record OS, CPU physical/logical topology, GPU identities/capabilities, RAM, model SHA-256 + GGUF quantization/context, engine binary/commit, compiler and flags, policy version, power source, baseline load and temperature/thermal state. Use monotonic time; no personal identifiers in exported results. Require admission, nominal thermal baseline and sufficient storage. Set explicit overall deadline and cancellation; pause/skip if other workloads interfere. Never disable thermal controls.
2. Compare CPU threads 1, 2, 4, physical-core count, capped 75% logical count (9 on reference), deduplicated and within policy. Compare verified Metal 25/50/75/100% offload including output layer where relevant, CPU4/6 first, with CPU-only as baseline. Skip if no verified eligible GPU. Record requested and *actual* backend/layers/device. Avoid exhaustive grid; shortlist then refine. Test models separately (1.5B now; 3B when admitted; larger only after capacity checks).
3. Standardized performance workload: fixed 128-token prompt and 256 decode tokens, context 4096, same model/template/quantization, seed and batch, using pinned benchmark harness that demonstrably forces exact token counts (or rejects trials that stop early); measure prompt and decode independently. Secondary interactive test: same natural prompt with EOS allowed, record actual token count and first-token latency; not directly comparable wall times. Warm up once, then at least 3 measured trials per candidate, randomize candidate order and cool to nominal baseline; run 2-minute sustained trial on shortlist and 3 held-out repetitions. Separate cold-load latency from steady state and include build IDs. No profiling claims without measurements.
4. Capture each trial's successful exit, count, median generation/prompt tok/s, p95 first-token latency (report sample count; with 3 points p95 weak), normalized system and engine CPU load, peak RSS (not sum of mappings), RAM/VRAM admission and pressure, swap delta, per-GPU load and counters, thermal peak, deadline/cancel outcome. Missing optional metrics stay missing; power in watts only if measured. Record rejected trials and explanations; use same valid metrics for comparisons. Compare output correctness separately.
5. Proposed v1 policy (tunable by owner, not safety certification): reject failed/partial/stale/mismatched trials, invalid mandatory metrics or admission, critical/serious thermal, memory warning/critical, increasing swap above configurable tolerance (initial 128 MiB), device mismatch or GPU runtime unverified. For initial calibration require nominal thermal throughout (fair is diagnostic, not eligible for this strict profile). Require >=3 valid repetitions per candidate, all trials safe; reject unstable results (max/min decode >1.15), high background load or observed faults. Freshness: invalidate on engine/model/context/OS/driver/device/policy change, and after 30 days; revalidate before use. If no eligible candidate, abstain; don't auto-apply. Missing CPU usage or latency disqualifies candidate from metrics-based choice; missing optional GPU utilization does not prove zero, but lack of verified GPU binding disqualifies Metal.
6. Performance: maximum median decode rate (tie lower CPU). Balanced: lowest median CPU load among >=95% of fastest, with p95 TTFT <=1.25× fastest and no thermal/pressure violations. Eco: lowest median normalized CPU load among >=75% of fastest, TTFT <=2× fastest. CPU load is a proxy for system headroom, not energy; GPU candidates must also satisfy a user-set GPU load cap if comparing Eco/Balanced across GPU and CPU (missing GPU load disqualifies those GPU profiles). Recommendation contains measured rate, cost proxies, limitations, alternatives, rejection reasons and expiry. User may choose faster mode; re-admit each job. Thresholds are provisional requirements; validate on larger workloads before automatic use.

## Acceptance matrix

| ID | Test | Expected evidence |
|---|---|---|
| RES-07-01 | CPU deltas, first/reset/zero samples | valid normalized %, first/reset unavailable; zero interval invalid |
| RES-07-02 | No GPU / dual GPU / sleeping AMD | separate devices; missing utilization is unavailable, real zero valid |
| RES-07-03 | Plug/unplug same name, stale/overflow counter | correct identity; stale/invalid, GPU workload cancelled if removed |
| RES-07-04 | GART vs VRAM vs shared | separate counters; no double counting or fabricated free VRAM |
| RES-07-05 | Sampling under inference, slow consumer, provider failure | bounded history; no deadlock/unbounded queues; cadence measured |
| ACC-07-01 | Known safe fixture | selects expected profiles; explains thresholds |
| ACC-07-02 | Fast unsafe / failed trial / noisy measurements | rejects entire candidate; cannot win |
| ACC-07-03 | Insufficient runs / stale signature / missing metrics | abstains or excludes candidate; no automatic application |
| ACC-07-04 | Fixed workload/actual count mismatch | reject partial output, compare equal work |
| ACC-07-05 | Cancel or thermal critical during run | owned process stops; handles close; previous profile preserved |
| ACC-07-06 | Physical reference test and held-out verification | repeatable rates within chosen tolerance, report uncertainty; no automatic tuning if not repeatable |
| API-07-01 | Unauthorized, wrong scope/owner, non-loopback, bad Origin | denied, no engine launch |
| API-07-02 | Oversized, malformed, traversal, unknown model | 413/422; no filesystem escape or shell |
| API-07-03 | Concurrent GUI/CLI/API, queue full | one admitted engine, bounded queue, 409/429 |
| API-07-04 | SSE slow client/disconnect, timeout/cancel | bounded memory, terminal status, correct ownership |
| API-07-05 | Missing telemetry/admission/engine failure | 503 or job failure, no secret or stack leak |
| GOV-07-01 | Injected instructions in prompt/model text | no shell/network/tool execution, safe text rendering |
| GOV-07-02 | Log inspection and model provenance | no prompt/token/secret/path; version/hash/policy/outcome recorded |

Unit + fixture tests must run on Linux and macOS where possible; IOKit/Metal tests need real macOS hardware. Contract and integration tests must exercise the actual API server once implemented. Add fault injection, sanitizer, parser fuzzing, sustained-load and cancellation tests to release evidence. No physical benchmark is performed by the reference selector.
