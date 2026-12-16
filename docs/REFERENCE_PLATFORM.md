# Reference platform 01 — physical Intel Mac
Source: operator-provided NativeAI output, macOS System Information and Activity Monitor (2026-12-16). No serial number, UUID, username or other device identifier is recorded.

- MacBookPro15,1, macOS Monterey (Darwin 21.5.0), x86_64.
- Intel Core i7-9750H, 2.6 GHz, 6 physical cores / 12 logical CPUs, 32 GB RAM.
- Intel UHD Graphics 630, 1536 MB dynamic maximum shared memory; AMD Radeon Pro 555X (dedicated VRAM capacity pending confirmation by device report).
- Activity Monitor snapshot: physical 32.00 GB, memory used 17.10 GB, cached 8.91 GB, app 12.16 GB, wired 3.29 GB, compressed 1.65 GB, swap 1012.3 MB; graph green.
- v0.0.1: startup and unit/CLI test suites passed on this Mac. v0.0.2 startup and unit/CLI test suites also passed. Metal reported both GPUs: Intel UHD Graphics 630 shared working set 1.50 GiB and AMD Radeon Pro 555X dedicated working set 4.00 GiB. Physical VRAM remains unverified.
- v0.0.2 startup: free RAM 7.90 GiB, inactive 8.61 GiB, wired 3.51 GiB, compressed 1.64 GiB, estimated available 13.31 GiB, swap 0.99 GiB, workspace disk available 17.69 GiB, CPU load 4.7%, thermal nominal, reserve 25%, advisory ceiling 5.31 GiB, NORMAL.
- Admission check: requested 8.00 GiB, estimated available 13.46 GiB, advisory ceiling 5.46 GiB, CRITICAL / DENIED; advice to close unused applications printed.
- Compiler emitted a deprecation warning for kIOMasterPortDefault (not a compilation error). Follow-up uses kIOMainPortDefault for macOS Monterey; subsequent v0.0.3 GUI startup succeeded.

These observations are reference data, not fixed hardware assumptions or a simultaneous measurement with the earlier CLI output. Activity Monitor and native VM counters may differ; compare fresh snapshots. Do not copy serial numbers or UUIDs into diagnostics.


## First CPU inference — v0.0.3 (operator-confirmed, 2026-12-16)

- llama.cpp b5046 setup completed on macOS with Apple Clang 14.0.0 x86_64; Accelerate/BLAS enabled. Engine reported commit 74d4f5b.
- Native GUI launched and generated a real response with Qwen2.5 1.5B Instruct Q4_K_M; GGUF v3 / qwen2 / 339 tensors, file 1.04 GiB, advisory estimate 2.33 GiB, ceiling 4.93 GiB at CLI inspection.
- One recorded CLI trial: context 1024, generation cap 128, CPU threads 9, GPU offload 0; prompt evaluation 15 tokens / 131.86 ms (113.76 tok/s), decode 127 runs / 5430.15 ms (23.39 tok/s), reported load time 1012.97 ms, reported total 5752.86 ms. KV buffer 28.00 MiB, compute buffer 74.94 MiB. This is one measurement, not a statistically controlled benchmark; reported buffers are not peak process RSS.
- v0.0.4 user-reported physical run: 23.13 tok/s generation, 112.83 tok/s prompt processing, 1.34 s engine total (Qwen2.5 1.5B Q4_K_M, CPU, 9 threads, context 2048). v0.0.5 needs a fresh test on macOS.


### v0.0.5 physical reference baseline (user-provided diagnostics, 2026-12-16)

- macOS Monterey Darwin 21.5.0, Intel i7-9750H, 32 GiB RAM, AMD Radeon Pro 555X reported Metal working set 4 GiB; not confirmed free VRAM.
- Qwen2.5 1.5B Q4_K_M, CPU only, 9 threads.
- Six context-2048, max-256-output short runs: 22.48, 22.36, 21.90, 22.15, 22.30, 22.45 tok/s; mean 22.27. Different prompts and random seeds.
- Long run: context 4096, max output 2048, 1934 eval runs, 20.67 tok/s, 95.05 s engine total. Thermal nominal to fair after approximately 50 s. 24 telemetry points, CPU load 78.28–86.72%, additional RAM budget 4.55–5.17 GiB.
- Journal had 305 valid JSON lines and seven matched completed inference events, all exit 0.
- v0.0.6 Metal is experimental, not physically validated; compare same prompt, context, seed, output limit and threads.


## v0.0.6 physical CPU and Metal comparison (16–17 December 2026)

Operator reports CPU and experimental Metal engine execution on the same reference Mac, including verified 29/29 offloaded layers on AMD. CPU 9/6/4 thread decode rates: 21.59/21.45/20.77 tok/s; two 2-thread runs: 16.54 and 17.02 tok/s. Metal 7/14/21/29 layers with 9 CPU threads: 15.26/12.03/10.16/8.72 tok/s; 29 layers with 6 threads: 8.53 tok/s. These are observed rates under one natural-language prompt, variable output lengths, not controlled fixed-token repeated benchmarks. See [systems engineering analysis](analysys.doc). Physical VRAM capacity remains unverified. v0.0.7 dynamic telemetry/API/calibration are proposed, not implemented.
