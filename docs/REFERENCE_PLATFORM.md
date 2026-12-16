# Reference platform 01 — physical Intel Mac
Source: operator-provided NativeAI output, macOS System Information and Activity Monitor (2026-12-16). No serial number, UUID, username or other device identifier is recorded.

- MacBookPro15,1, macOS Monterey (Darwin 21.5.0), x86_64.
- Intel Core i7-9750H, 2.6 GHz, 6 physical cores / 12 logical CPUs, 32 GB RAM.
- Intel UHD Graphics 630, 1536 MB dynamic maximum shared memory; AMD Radeon Pro 555X (dedicated VRAM capacity pending confirmation by device report).
- Activity Monitor snapshot: physical 32.00 GB, memory used 17.10 GB, cached 8.91 GB, app 12.16 GB, wired 3.29 GB, compressed 1.65 GB, swap 1012.3 MB; graph green.
- v0.0.1: startup and unit/CLI test suites passed on this Mac. v0.0.2 startup and unit/CLI test suites also passed. Metal reported both GPUs: Intel UHD Graphics 630 shared working set 1.50 GiB and AMD Radeon Pro 555X dedicated working set 4.00 GiB. Physical VRAM remains unverified.\n- v0.0.2 startup: free RAM 7.90 GiB, inactive 8.61 GiB, wired 3.51 GiB, compressed 1.64 GiB, estimated available 13.31 GiB, swap 0.99 GiB, workspace disk available 17.69 GiB, CPU load 4.7%, thermal nominal, reserve 25%, advisory ceiling 5.31 GiB, NORMAL.\n- Admission check: requested 8.00 GiB, estimated available 13.46 GiB, advisory ceiling 5.46 GiB, CRITICAL / DENIED; advice to close unused applications printed.\n- Compiler emitted a deprecation warning for kIOMasterPortDefault (not a compilation error). Follow-up uses kIOMainPortDefault for macOS Monterey; rerun pending.

These observations are reference data, not fixed hardware assumptions or a simultaneous measurement with the earlier CLI output. Activity Monitor and native VM counters may differ; compare fresh snapshots. Do not copy serial numbers or UUIDs into diagnostics.
