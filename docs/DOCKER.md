# ADR — Optional local container distribution

## Decision and rationale

Owner requested a single source-checkout launch command without installing host compilers. Keep the existing C++ application and native packages. Add an optional local Docker Compose build and runtime. Reuse the HTML UI and native CLI as the application boundary; a Python 3 standard-library HTTP transport is installed **in the container only**. No pip packages, Java rewrite, external account, hosted build or automatic host installation. This preview is not the target full API.

## Run (Windows PowerShell, macOS/Linux terminal)

Prerequisite: running Docker with Compose (Linux containers, not Windows containers). Explicitly choose the feature/cross-platform-runtime branch rather than an old main ZIP. From the repository directory:

```sh
docker compose up --build
```

The first invocation builds locally and fetches Debian images/packages and llama.cpp b5046. It verifies the engine commit prefix used by the existing reference build. Base image and Debian package versions are not digest/snapshot locked; full reproducible dependency integrity is not established. No model is downloaded. Place licensed, trusted GGUF files directly in the repository's `models/` directory, open http://127.0.0.1:8765 and refresh models. On subsequent runs use `docker compose up`. Stop with `docker compose down`. Container workspace settings and logs persist in a named volume; don't delete the volume unless intentionally removing workspace data.

Native packages and launchers remain available. No Docker requirement for native builds. CPU only in container mode; no Metal/CUDA/Vulkan passthrough. Docker Desktop's Linux VM sees virtual resources, not full physical Windows/macOS hardware. Native accelerator validation is independent.

## Local API and security

The browser automatically receives an HttpOnly, SameSite=Strict cookie. The loopback service is deliberately single-owner: other local processes/users able to access the port can obtain a session by opening the UI. Do not use it as multi-user authentication or remotely expose it. Browser mutations require same-origin requests; foreign Host/Origin and Fetch-Site are rejected. External local trusted clients may read an ephemeral bearer token with:

```sh
docker compose exec -T nativeai cat /run/nativeai/token
```

Send it as an Authorization: Bearer header. Never put the token in URLs or logs. It changes on restart. The server binds inside the container, Compose publishes only 127.0.0.1:8765. No TLS on local loopback; no remote support. Internal Docker network, nonroot user, read-only root and model mount, dropped capabilities, no Docker socket. Actual isolation needs platform validation. The owner must trust model files and avoid concurrent edits while inference is running.

The adapter bounds requests, command duration, output and parallel command counts; permits one inference job and retains the most recent result. Cancels its process group. Job snapshots provide incremental browser output; no SSE, calibration endpoint, API-wide typed telemetry or multi-user authorization yet. The C++ CLI owns resource admission and reserve policy. Linux discovery now considers CPU affinity/root cgroup quota and memory limit minus current usage when available. Nested cgroup ancestor limits are not resolved generally. CPU aggregate counters describe the visible Linux kernel/VM; they are not per-job utilization. Unknown GPU/thermal metrics must not be interpreted as physical zero. The reserve remains advisory.

Contract: [Docker OpenAPI subset](api/docker-openapi.yaml). The original target API contract is not a claim of implementation.

## Validation

- Local Linux: native regression suite, HTTP fixture tests, JavaScript syntax check. HTTP tests use a mock executable, not real inference.
- Docker CLI/daemon unavailable in the development environment; container build, networking, end-to-end inference and Windows/macOS/ARM64 container execution remain unverified. Run `docker compose up --build` to execute CTest and HTTP fixture tests during image build, then manually test with a trusted small GGUF and verify cancellation and resource display.
- No claimed formal compliance, GPU acceleration or physical compatibility certification.
