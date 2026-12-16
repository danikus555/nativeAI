# NativeAI

Hardware-adaptive local AI runtime. Version **0.0.1 — diagnostic prototype**, not yet a working LLM runner.

## Start on macOS or Linux

Open the cloned repository in Terminal, VS Code or IntelliJ IDEA and run:

```bash
./run.sh
```

On an Intel Mac with macOS Monterey, the intended compiler is Apple Clang from the Command Line Tools. If they are not installed, run `xcode-select --install` once, complete the installation, then retry. Linux requires a C++20-capable compiler and Bash. No Docker, CMake, JVM, Node.js, Python, cloud services or paid CI are required by the launcher. No tools or models are downloaded automatically. The launcher rebuilds from source and runs the CLI.

```bash
./run.sh start --workspace "$HOME/Documents/NativeAI"
./run.sh status --workspace "$HOME/Documents/NativeAI"
./run.sh models --workspace "$HOME/Documents/NativeAI"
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

`start` creates missing directories and the initial settings file; it does not overwrite existing settings. Edit `reserve_percent=25` to a value from 25 through 90 for this prototype. `status` reports the detected platform, CPU, logical CPU count, physical and OS-reported available RAM, and estimates a resource budget. The estimate subtracts the configured physical RAM reserve from currently available RAM and floors it at zero. macOS currently counts free pages only (conservative, not full reclaimable memory). The worker recommendation is advisory. Neither is an enforced limit. No GPU probing, model validation, inference, AI sandbox or controller is enabled. `models` lists .gguf candidates only, without parsing or running them.

## Architecture and roadmap

- C++20 native core; pure resource policy, platform adapter, workspace services, thin CLI.
- Optional CMake static library target `nativeai_core` for future desktop UI / CLI reuse.
- Hardware access via documented OS APIs; no kernel drivers, overclocking or disabling guards.
- Planned: validated GGUF CPU inference backend adapter, resource enforcement, monitoring and adaptive scheduler; then lightweight system WebView + HTML/CSS/Vanilla JS and GPU/edge platform adapters.
- Planned parallelism: task dependency DAG, bounded worker pool and model-engine batching, subject to resource admission. No blind concurrent requests or duplicate model weights by default.
- Planned governance: default-deny network/tools, workspace isolation, independently enforced policies and fail-closed privileged actions.

See [architecture](docs/ARCHITECTURE.md) and [Gherkin requirements](docs/requirements/README.md). Gherkin scenarios are specifications, not implemented tests; `./run.sh --test` runs the actual prototype tests.

## Validation

Linux: launcher and unit/CLI smoke tests executed in development. macOS Monterey: target compatibility, not yet tested on physical hardware. Windows, Android, GPU/VRAM and Raspberry Pi-specific builds are future work. No safety certification is claimed.
