# Agent instructions

Read [context.md](context.md) first; it defines the project's engineering and assurance rules. Read [architecture](docs/ARCHITECTURE.md) and relevant requirements before changes. Preserve existing behavior and distinguish planned work from tested implementation. Do not merge or publish releases without the owner's instruction.

## Mandatory architecture and delivery constraints

- Git/GitHub is source storage and version control only. Do not add GitHub Actions, cloud builds, hosted CI/CD, or mandatory external services.
- Clone and run locally with one command: `./run.sh` on macOS/Linux, `run.cmd` on Windows. A source launcher can build only when its executable is absent; explicit build/test/package commands own developer work. Packaged launchers never invoke compilers, CMake or vcpkg. Never require manual CMake commands for normal use. Obtain consent before downloading dependencies or changing system configuration.
- Maintain one C++ core for Windows, Linux and macOS, targeting x86_64 and ARM64. Select OS-specific adapters automatically at startup or through platform-specific linking; keep OS APIs outside the core. Preserve existing working functionality.
- API First: reuse a common application service/API across GUI, CLI and external clients. Inspect existing implementation before modifying it. Local authentication must work without external accounts; provide automatic secure credential provisioning and a connection test. Default to loopback; never silently disable authentication or expose the network.
- Discover CPU, RAM, all GPUs, VRAM and supported backends locally; select compatible CPU/Metal/CUDA/Vulkan backends based on measured performance and resource safety. Provide explicit CPU fallback and report unavailable metrics as unknown.
- Run regression tests and benchmarks locally. Distinguish implemented, locally tested, physically validated and planned features. Never claim unsupported platform compatibility or successful tests.
- Preserve clean code, RAII, bounded resources, secure defaults, and existing engineering assurance requirements. Update architecture and requirements alongside implementation. Do not merge without owner approval.
- Before each change inspect current branch, source and existing functionality; do not recreate already implemented components. Report actual commits, test results and blockers, not plans as completed work.

- Portable archives are generated locally per OS/architecture, bundling verified local inference engine and redistributable dependencies; no model/user data. See docs/PACKAGING.md.

- Optional Docker path approved by owner: `docker compose up --build` builds locally within Docker; `docker compose up` runs the existing image. Never require Docker for native execution; never install host dependencies implicitly. Keep Docker CPU-only until accelerator access and telemetry are verified. See docs/DOCKER.md.
