# ROCm Systems

Welcome to the **ROCm Systems super-repo**. This repository consolidates
multiple ROCm systems projects into a single repository to streamline
development, CI, and integration. The first set of projects focuses on
requirements for building PyTorch, with the full ROCm runtime, profiling,
tracing, and emulation stack consolidated alongside them.

> **For AI agents:** this README and the linked docs are the intended entry
> points. Each `projects/<name>/` directory is a self-contained project with
> its own README, build system, and tests — read the one you are working on
> before making changes. See [Guidance for AI agents](#guidance-for-ai-agents).

## What's in this repository

| Directory | Contents |
| --- | --- |
| `projects/` | One folder per ROCm systems project (formerly standalone repos, released as distinct packages). Each has its own README, build system, and tests. |
| `shared/` | Code shared by multiple projects that does not produce its own released package (e.g. `amdgpu-windows-interop`, `ctest`, `cuid`, `kpack`, `rocm-trace`). |
| `runtimes/` | Early-access ROCm runtime components: a Cargo workspace plus a standalone CMake build (`api-headers`, `ddi/rocddi`, loader, image tooling). Not part of the default build yet. |
| `profilers/` | `profiler-hub` — the rocpd (SQLite) storage layer for ROCm profiling data. |
| `emulation/` | GPU emulation: `rocjitsu` (JIT-based AMD GPU emulator) and `mirage` (CLI/UX that drives it). |
| `python/` | Python tooling (`rocm-bootstrap`, `rocshmem`). |
| `experimental/` | Experimental work (e.g. `perf-dkms`, `python`). |
| `test/` | Cross-cutting test infrastructure (`therock`). |
| `docs/` | Top-level documentation (CI, gardening). |
| `.github/workflows/` | CI for every component, including the Windows-port CI. |

### Profiling and tracing projects

- **`rocprofiler-sdk`** — AMD's profiling/tracing infrastructure behind
  `rocprofv3`: hardware counters, dispatch/device counter collection, PC
  sampling, thread trace, and API tracing.
- **`rocprofiler-compute`** — ROCm Compute Profiler (`rocprof-compute`) for
  ML/HPC workloads on MI GPUs.
- **`rocprofiler`** (v1) and **`roctracer`** — legacy profiling tools, in
  maintenance phase.
- **`rocprofiler-register`**, **`rocprof-trace-decoder`**,
  **`rocprofiler-systems`** — supporting profiling libraries and tooling.
- **`profiler-hub`** — rocpd (SQLite) storage layer used by the profilers.

### Runtime and compute projects

`amdsmi`, `aqlprofile`, `clr`, `hip`, `hip-tests`, `hipfile`, `hipother`,
`hrr`, `rccl`, `rccl-tests`, `rdc`, `rocdbgapi`, `rocdecode`, `rocjpeg`,
`rocm-core`, `rocm-smi-lib`, `rocminfo`, `rocr-debug-agent`, `rocr-runtime`,
`rocshmem`.

## Quick start

### Clone

Clone the full super-repo:

```bash
git clone https://github.com/ROCm/rocm-systems.git
cd rocm-systems
```

For a faster, partial checkout of just the projects you need, use
sparse-checkout with a blob-filtered clone:

```bash
git clone --no-checkout --filter=blob:none https://github.com/ROCm/rocm-systems.git
cd rocm-systems
git sparse-checkout init --cone
git sparse-checkout set projects/rocprofiler-sdk shared/amdgpu-windows-interop
git checkout develop
```

You can change the set of checked-out projects at any time:

```bash
git sparse-checkout set projects/hip projects/clr projects/hip-tests
```

### Initialize submodules and large files

Many projects vendor dependencies as Git submodules, and large binaries are
tracked with DVC. Initialize both after cloning:

```bash
git submodule update --init --recursive
dvc pull                              # if DVC is installed and a .dvc cache is configured
```

See [CONTRIBUTING.md](./CONTRIBUTING.md) for DVC setup details.

### Build and test a project

Each project builds with CMake from its own directory. A typical flow:

```bash
# configure, build, and test rocprofiler-sdk
cmake -S projects/rocprofiler-sdk -B build/rocprofiler-sdk \
      -DBUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/rocprofiler-sdk --parallel
ctest --test-dir build/rocprofiler-sdk --output-on-failure
```

Python-based projects (e.g. `rocprofiler-compute`) are driven from their
`src/` trees with `pip install` + `pytest`; each project's README documents
its exact configure flags and test invocation.

### Pull requests

All development happens on the super-repo. See
[CONTRIBUTING.md](./CONTRIBUTING.md) for the branch model, PR guidelines,
auto-labeling, and CI expectations.

## Super-repo Status and CI Health

This table provides the current status of the migration of specific ROCm
systems projects as well as a pointer to their current CI health.

**Key:**
- **Completed**: Fully migrated and integrated. This super-repo should be considered the source of truth for this project. The old repo may still be used for release activities.
- **In Progress**: Ongoing migration, tests, or integration. Please refrain from submitting new pull requests on the individual repo of the project, and develop on the super-repo.
- **Pending**: Not yet started or in the early planning stages. The individual repo should be considered the source of truth for this project.

| Component              | Source of Truth | Migration Status | Component CI Status                   |
|------------------------|-----------------|------------------|---------------------------------------|
| `amdsmi`               | Public          | Completed        | [![AMDSMI CI](https://github.com/ROCm/rocm-systems/actions/workflows/amdsmi-build.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/amdsmi-build.yml) |
| `aqlprofile`           | Public          | Completed        | [![CodeQL](https://github.com/ROCm/rocm-systems/actions/workflows/aqlprofile-codeql.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/aqlprofile-codeql.yml) <br> [![Continuous Integration](https://github.com/ROCm/rocm-systems/actions/workflows/aqlprofile-continuous_integration.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/aqlprofile-continuous_integration.yml) |
| `clr`                  | Public          | Completed         |                                       |
| `hip`                  | Public          | Completed         |                                       |
| `hipfile`              | Public          | Completed         | [![hipFile CI](https://github.com/ROCm/rocm-systems/actions/workflows/hipfile-ci-toplevel.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/hipfile-ci-toplevel.yml) |
| `hipother`             | Public          | Completed         |                                       |
| `hip-tests`            | Public          | Completed         |                                       |
| `rdc`                  | Public          | Completed         |                                       |
| `rocdbgapi`            | Public          | Completed         | None                                  |
| `rocdecode`            | Public          | Completed         | [![Media Libs CI](https://github.com/ROCm/rocm-systems/actions/workflows/media-libs-ci.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/media-libs-ci.yml) |
| `rocjpeg`              | Public          | Completed         | [![Media Libs CI](https://github.com/ROCm/rocm-systems/actions/workflows/media-libs-ci.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/media-libs-ci.yml) |
| `rocm-core`            | Public          | Completed         |                                       |
| `rocminfo`             | Public          | Completed         |                                       |
| `rocm-smi-lib`         | Public          | Completed         |                                       |
| `rocprofiler`          | Public          | Completed         |                                       |
| `rocprofiler-compute`  | Public          | Completed         | [![Continuous Integration](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-compute-continuous-integration.yml/badge.svg?event=schedule)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-compute-continuous-integration.yml) <br> [![Formatting](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-compute-formatting.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-compute-formatting.yml) <br> [![rhel](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-compute-rhel.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-compute-rhel.yml) <br> [![Sanitizers](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-compute-sanitizers.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-compute-sanitizers.yml) <br> [![ubuntu jammy](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-compute-ubuntu-jammy.yml/badge.svg)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-compute-ubuntu-jammy.yml) |
| `rocprofiler-register` | Public          | Completed         | [![Continuous Integration](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-register-continuous_integration.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-register-continuous_integration.yml) |
| `rocprofiler-sdk`      | Public          | Completed         | [![Code Coverage Integration](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-sdk-code_coverage.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-sdk-code_coverage.yml) <br> [![CodeQL](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-sdk-codeql.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-sdk-codeql.yml) <br> [![Continuous Integration](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-sdk-continuous_integration.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-sdk-continuous_integration.yml) <br> [![Documentation](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-sdk-docs.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-sdk-docs.yml) <br> [![Formatting](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-sdk-formatting.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-sdk-formatting.yml) <br> [![Python Linting](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-sdk-python.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-sdk-python.yml) <br> [![Restrictions](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-sdk-restrictions.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-sdk-restrictions.yml) <br> [![Release Compatibility](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-sdk-rocm_release_compatibility.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-sdk-rocm_release_compatibility.yml) |
| `rocprofiler-systems`  | Public          | Completed         | [![Containers](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-systems-containers.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-systems-containers.yml) <br> [![rocprofiler-systems GHCR Packages for CI Images](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-systems-ghcr.yml/badge.svg)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-systems-ghcr.yml) <br> [![Formatting](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-systems-formatting.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-systems-formatting.yml) <br> [![Python Linting](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-systems-python.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-systems-python.yml) <br> [![RedHat Linux](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-systems-redhat.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-systems-redhat.yml) <br> [![Ubuntu Jammy](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-systems-ubuntu-jammy.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-systems-ubuntu-jammy.yml) <br> [![Ubuntu Noble](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-systems-ubuntu-noble.yml/badge.svg?branch=develop)](https://github.com/ROCm/rocm-systems/actions/workflows/rocprofiler-systems-ubuntu-noble.yml) |
| `rocr-debug-agent`     | Public          | Completed         | None                                  |
| `rocr-runtime`         | Public          | Completed         |                                       |
| `rocshmem`             | Public          | Completed         |                                       |
| `roctracer`            | Public          | Completed         |                                       |

### Tentative migration schedule

| Component              | Tentative Date |
|------------------------|----------------|

*Remaining schedule to be determined.

## TheRock CI Status

Note TheRock CI performs multi-component testing on top of builds leveraging [TheRock](https://github.com/ROCm/TheRock) build system.

[![The Rock CI](https://github.com/ROCm/rocm-systems/actions/workflows/therock-multi-arch-ci.yml/badge.svg?branch%3Adevelop+event%3Apush)](https://github.com/ROCm/rocm-systems/actions/workflows/therock-multi-arch-ci.yml?query=branch%3Adevelop+event%3Apush)

---

## Native Windows port

A cross-platform port of the ROCm profiler stack to **native Windows**
(`_WIN32`, no WSL) is in progress. `shared/amdgpu-windows-interop/WINDOWS_PORTING.md`
is the **single source of truth** for what builds and runs on Windows, what
is deliberately disabled, and why.

The guiding constraint is that **Linux KFD access does not exist on Windows**
and **GDS counters do not work on the WDDM driver stack**. Ported components
use the D3DKMT/WKMI agent-discovery path, and KFD-only facilities (event
tracing, dispatch-log, PC sampling, GDS metrics) are reported unavailable
through a shared capability layer (`shared/amdgpu-windows-interop`).

Current status by project:

| Project | Windows status |
| --- | --- |
| `projects/rocprof-trace-decoder` | Builds and tests (MSVC or MinGW), no kernel-driver access needed |
| `projects/rocprofiler-register` | Builds; Win32 `dlopen`/env shim in place |
| `projects/rocprofiler-sdk` | Win32 source port; `kfd/` builds the D3DKMT backend and links |
| `projects/rocprofiler-compute` | Configures + Python tooling runs; native counter collector builds (PC sampling stubbed) |
| `projects/rocprofiler-systems` | Configure-only subset |
| `projects/rocprofiler` (v1) | Portable Python tooling only |

Windows CI runs in
[`.github/workflows/profiler-windows-port-ci.yml`](.github/workflows/profiler-windows-port-ci.yml)
and `profiler-hub-windows-ci.yml`. Before working on any Windows port code,
read `WINDOWS_PORTING.md` for the capability model and per-project status.

## Nomenclature

Project names have been standardized to match the casing and punctuation of
released packages. This removes inconsistent camel-casing and underscores
used in legacy repositories.

## Documentation

- **[CONTRIBUTING.md](./CONTRIBUTING.md)** — setup, sparse-checkout, the
  branch model, PR guidelines, and DVC/large-file workflows. Start here to
  contribute.
- **[shared/amdgpu-windows-interop/WINDOWS_PORTING.md](./shared/amdgpu-windows-interop/WINDOWS_PORTING.md)** —
  the native Windows port: capability model, per-project status, deferred
  items.
- **Per-project READMEs** — every `projects/<name>/`, `shared/<name>/`,
  `runtimes/`, `emulation/`, and `profilers/` directory has its own README
  with build options, usage, and testing details for that component.
- **[docs/](./docs/)** — top-level CI and gardening documentation.

## Guidance for AI agents

Agents working in this repository should follow these conventions:

1. **Read the component README first.** Each project under `projects/`,
   `shared/`, `runtimes/`, `emulation/`, and `profilers/` is self-contained
   with its own build system, options, and tests. Do not assume the top-level
   tree is a single unified build.
2. **For Windows-related changes, read `WINDOWS_PORTING.md`** before
   touching `kfd/`, counter collection, GDS, or anything that opens
   `/dev/kfd` or issues `AMDKFD_IOC_*` ioctls. The capability layer in
   `shared/amdgpu-windows-interop` is the policy source — new Windows code
   should report capabilities through it rather than hard-coding platform
   assumptions.
3. **Sparse checkout is normal.** A working tree may contain only a subset of
   `projects/`; missing directories are usually sparse-checkout exclusions,
   not deletions. Use `git sparse-checkout list` to inspect what is checked
   out before assuming a file is missing.
4. **Initialize submodules before building.** Many `external/` directories
   are Git submodules; a fresh clone or sparse checkout will have empty
   submodule directories until `git submodule update --init --recursive` is
   run.
5. **All C++ projects build with CMake** from their own directory. There is
   no top-level configure for `projects/` as a whole. Python projects run
   from their `src/` trees with `pip install` + `pytest`.
6. **Follow the existing branch model and PR guidelines** in
   [CONTRIBUTING.md](./CONTRIBUTING.md): develop on the super-repo, branch
   from `develop`, and keep PRs scoped to a single project where possible.
7. **Large binaries are tracked with DVC**; do not commit large generated
   artifacts. Prefer the repository's existing ignore/external-storage
   conventions.

## Goals

- Enable unified build and test workflows across ROCm libraries.
- Facilitate shared tooling, CI, and contributor experience.
- Improve integration, visibility, and collaboration across ROCm library teams.

## License

This super-repo contains multiple subprojects, each of which retains the
license under which it was originally published.

📁 Refer to the `LICENSE`, `LICENSE.md`, or `LICENSE.txt` file within each `projects/` or `shared/` directory for specific license terms.
📄 Refer to the header notice in individual files outside `projects/` or `shared/` folders for their specific license terms.

> **Note**: The root of this repository does not define a unified license across all components.

## Questions or Feedback?

- 💬 [Start a discussion](https://github.com/ROCm/rocm-systems/discussions)
- 🐞 [Open an issue](https://github.com/ROCm/rocm-systems/issues)

We're happy to help!
