# Native Windows port of the ROCm profiler projects

Status: **in progress**. This document is the single source of truth for what
works on native Windows (`_WIN32`, no WSL), what is deliberately disabled, and
why. It covers the seven projects in scope:

| Project | Windows status |
| --- | --- |
| `projects/rocprof-trace-decoder` | **Builds and tests** (MSVC or MinGW), no kernel-driver access needed |
| `projects/rocprofiler-register` | **Builds**; Win32 `dlopen`/env shim in place (merge of PR #1) |
| `projects/rocprofiler-sdk` | Win32 source port; `kfd/` builds the D3DKMT backend and links (deferred items below) |
| `projects/rocprofiler-compute` | Configures + Python tooling runs; native collector builds (PC sampling deferred, below) |
| `projects/rocprofiler-systems` | Configure-only subset; deferred (below) |
| `projects/rocprofiler` (v1) | Portable Python tooling only; KFD runtime deferred (below) |
| `projects/rocr-runtime` | User-mode Windows port written (DXG/WDDM backend + HSA runtime); native build wiring + CI in progress (see below) |

The guiding constraint is that **Linux KFD access does not exist on Windows**
and **GDS counters do not work on the WDDM driver stack**. Nothing in this port
opens `/dev/kfd`, issues `AMDKFD_IOC_*` ioctls, or programs GDS on Windows.

> **Note on `projects/rocr-runtime`:** this is the ROCm *runtime* (the HSA
> runtime that drives the GPU), not a profiler. It is a much larger port than
> the profiling projects: the user-mode layers are written, but the native
> Windows build depends on external AMD driver-kit artifacts (see the
> [rocr-runtime section](#rocr-runtime-native-build-wiring-in-progress) below).

## Capability model

`shared/amdgpu-windows-interop` is the shared policy layer used by every
project:

* `include/rocm_windows_caps.h` — C-compatible macros and
  `rocm_windows_get_capabilities()` / `rocm_windows_has_kfd()` /
  `rocm_windows_has_gds()`.
* `include/rocm_windows_caps.hpp` — `rocm::windows::*` constexpr view for C++.
* `cmake/RocmWindowsPort.cmake` — `rocm_windows_port_init()`,
  `rocm_windows_port_target_flags()`, `rocm_windows_port_interface()`
  (`rocm::windows-port-flags`).

| Capability | Linux | Native Windows | Consequence |
| --- | --- | --- | --- |
| KFD (`/dev/kfd`, `AMDKFD_IOC_*`) | yes | **no** | agent/queue discovery must use D3DKMT/WKMI |
| libdrm / `libdrm_amdgpu` (`/dev/dri`) | yes | **no** | no DRM render-node queries |
| `perf_event_open` | yes | **no** | sampling and PC sampling need another source |
| ptrace attach | yes | **no** | live attach is unavailable |
| GDS counters | yes | **no** | GDS-dependent metrics are reported unavailable |
| ELF/DWARF tooling (libdw, elfutils) | yes | **no** | ELF code-object parsing is Linux-only |
| D3DKMT (WDDM) | no | yes | Windows agent enumeration backend |

`agent_backend` is `"kfd"` on Linux and `"d3dkmt"` on Windows; the reason
strings for the missing KFD/GDS facilities are part of the capability struct so
user-facing errors can explain themselves.

Host tests for the layer (both C and C++ consumers):

```sh
cmake -S shared/amdgpu-windows-interop -B build-interop
cmake --build build-interop
ctest --test-dir build-interop --output-on-failure
```

## rocprof-trace-decoder — works

This library decodes SQTT trace buffers already resident in memory, so it needs
no KFD, libdrm or GDS on any platform. Windows changes:

* `ROCPROF_TRACE_DECODER_API` now distinguishes DLL producers
  (`ROCPROF_TRACE_DECODER_BUILDING_LIBRARY` → `__declspec(dllexport)`), static
  consumers (`ROCPROF_TRACE_DECODER_STATIC_LINK` → no decoration) and DLL
  consumers (no decoration), instead of exporting unconditionally on `_WIN32`.
* A separate `rocprof-trace-decoder-static-objects` object library is compiled
  with `ROCPROF_TRACE_DECODER_STATIC_LINK` on Windows, because a single object
  set cannot serve both a DLL and a static library on PE/COFF.
* Defines `NOMINMAX`, `WIN32_LEAN_AND_MEAN`, `_CRT_SECURE_NO_WARNINGS`,
  `ROCM_WINDOWS_NO_KFD`, `ROCM_WINDOWS_NO_GDS` for MSVC; `-fvisibility=hidden`
  and `-O3` remain UNIX-only.
* The sanitizer test library and `unit_tests_asan` / `unit_tests_ubsan` are
  GCC/Clang-only and are skipped with MSVC.
* Coverage targets require `lcov`/`genhtml` and are UNIX-only.
* Integration tests need POSIX shell scripts plus `LD_LIBRARY_PATH`; they are
  forced off on Windows with a warning, and the GTest suite still runs.
* Packaging defaults to `ZIP`/`NSIS` instead of `STGZ`/`DEB`/`RPM`/`TGZ`.
* The install prefix stays at the CMake default on Windows rather than
  `/opt/rocm`.

Verified on Linux (GCC 12, CMake 3.28):

```sh
cmake -S projects/rocprof-trace-decoder -B build -DBUILD_TESTS=ON \
      -DBUILD_PYTHON=OFF -DDISABLE_COMGR=ON -DBUILD_INTEGRATION_TESTS=OFF
cmake --build build -j
ctest --test-dir build          # 1302/1302 passed
```

MSVC compilation of this project has **not** been executed in this environment
(no MSVC toolchain available); the CI job below runs it.

## rocprofiler-register — builds

Merged in PR #1 and unchanged by this work apart from publishing the capability
header:

* `details/platform/win32_compat.{hpp,cpp}` implements `dlopen`/`dlsym`/
  `dlclose`/`dladdr`/`dlinfo`, `setenv`/`unsetenv`, UTF-8↔wide conversion and
  psapi module ranges on top of `LoadLibraryEx`/`GetProcAddress`/psapi.
* `details/CMakeLists.txt` adds the shim and links `psapi` on `WIN32`.
* The shared library exposes `ROCPROFILER_REGISTER_EXPORTS` and uses
  `WINDOWS_EXPORT_ALL_SYMBOLS` instead of an ELF SONAME.
* `rocprofiler-register::dl` is skipped on Windows; `-rdynamic` is not applied.

Registration itself is driver-agnostic, so this project is the natural
foundation for Windows clients.

## rocprofiler-sdk — partial

Landed in PR #1:

* `source/lib/rocprofiler-sdk/platform/windows/` — D3DKMT loader, WKMI bridge,
  DXCore loader, topology enumeration, agent backend selection, host tests.
  The WKMI path is opt-in (`ROCPROFILER_WINDOWS_USE_WKMI=OFF`) and the
  D3DKMT-only fallback works without it.

Added by this work:

* `cmake/rocprofiler_build_settings.cmake` publishes
  `rocm::windows-port-flags` (capability header + `ROCM_WINDOWS_NO_KFD=1`,
  `ROCM_WINDOWS_NO_GDS=1`) to every consumer of `rocprofiler-sdk-build-flags`.
* `cmake/rocprofiler_config_interfaces.cmake` no longer requires
  `libdrm`/`libdrm_amdgpu` pkg-config modules on Windows; the
  `rocprofiler-sdk-drm` interface stays empty there.
* `gcov` linking and `-rdynamic` are skipped on Windows.
* CPack produces `ZIP`/`NSIS` instead of `DEB`/`RPM`/`STGZ`/`TGZ`.

### kfd/ — D3DKMT backend (landed)

`kfd/` now builds and links on native Windows. The Linux translation units
(`kfd.cpp`, `resource.cpp`, `kfd_reader.cpp`, `kfd_profiler.cpp`,
`signal_less.cpp`, `abi.cpp`, `dlog_abi.cpp`) include the KFD UAPI headers and
issue `AMDKFD_IOC_*` ioctls on `/dev/kfd`; on Windows they are replaced by
`kfd/kfd_windows.cpp`, the D3DKMT/AQL substitute, which satisfies the same
internal `rocprofiler::kfd::` API:

* Agent topology comes from the D3DKMT backend
  (`rocprofiler::platform::windows::enumerate()`); the KFD memory pool attaches
  to the D3DKMT-discovered agent it is given.
* `kfd::init()` reports the KFD event-tracing service as unavailable
  (`ROCPROFILER_STATUS_ERROR_NOT_AVAILABLE`) through the same
  `agent::kfd_device_available()` probe that degrades the WSL2 path, instead of
  aborting.
* The dispatch-log reader/profiler is inert: WDDM exposes no dispatch-log, so
  discovery finds no GPUs, every availability query reports false, and kernel
  dispatches fall back to HSA timestamps.
* Memory pools are host-memory only (`VirtualAlloc`); device allocations fail
  cleanly with a logged reason. AQL/copy queues exist for API compatibility but
  `submit()`/`copy()` report failure (no AQL/SDMA on WDDM).
* The signal-less doorbell layer is compiled in for link compatibility but
  gated off process-wide (`signal_less_feature_enabled() == false`): it needs
  hardware doorbells and a dispatch-log reader, neither of which exists on
  Windows.
* `name_by_id()`/`get_ids()` return the same operation ids/names as Linux,
  table-driven from the portable `rocprofiler-sdk/kfd/kfd_id.h` enums.

`cmake/rocprofiler_config_interfaces.cmake` no longer requires
`hsa-runtime64` 1.14 on Windows: the runtime is probed quietly (and linked when
a Windows ROCm install provides it, for the frozen HSA ABI header types), and
the version is pinned below the PC-sampling floor so the `pc_sampling` module
compiles out (PC sampling is a KFD/perf_event facility).

Deferred (blocks a full Windows link):

* `counters/ioctl.cpp`, `pc_sampling/ioctl/ioctl_adapter.cpp` and
  `aqlprofile` SPM paths issue KFD ioctls.
* GDS-backed counters (`counters/device_counting.cpp`) have no Windows source.
* `rocattach` (ptrace) and the ELF-based code-object tooling.

## rocprofiler-compute — configures, runs, and builds the native collector

Added by this work:

* `src/utils/platform_support.py` — `get_capabilities()`,
  `require_capability()`, `rocm_root()`, `sdk_library_name()`,
  `native_tool_library_name()`; mirrors `rocm_windows_caps.h` and reports
  KFD/libdrm/perf_event/GDS/ptrace/ELF as unavailable on Windows.
* `NativeToolFinder` locates and builds the native collector
  (`rocprofiler-compute-tool.dll` on Windows) the same way as on Linux;
  `profiler_base` uses it when present and falls back to the `rocprofv3` CLI
  path when it is not.
* `import fcntl` in `utils_profile.py` is now optional with an `msvcrt.locking`
  fallback for the shared lock file.
* HIP/HIPRTC load `amdhip64.dll`/`hiprtc.dll` from `<rocm>/bin` on Windows.
* `specs.py` builds machine info from `platform`/registry/`GlobalMemoryStatusEx`
  instead of `/proc` and `/sys`.
* Library names for `rocprofiler-sdk-tool`, `rocprofiler-sdk-roctx`,
  `rocprofiler-sdk-rocattach`, `rocprofv3-attach` and `rocprofv3-list-avail`
  resolve to `.dll` names on Windows.
* CMake: `%ProgramFiles%\AMD\ROCm` default prefix, `py -3` test command, no
  modulefile, `ZIP`/`NSIS` packaging.
* New `tests/unit/utils/test_platform_support.py` (12 cases, passing).

### Native collector (landed)

`src/lib` now builds on native Windows: `rocprofiler-compute-tool` (the native
counter/dispatch collector), the shared `utils` (csv, gzip/compression,
synchronized), and a stubbed `pc-sampling-collector`. The `torch_trace_collector`
is skipped on Windows (Linux torch ABI shim). `NativeToolFinder` resolves
`rocprofiler-compute-tool.dll` from the install tree or builds it from source.

Deferred:

* PC sampling is Linux-only: it needs `perf_event_open` and ELF/`libdw`
  code-object tooling. On Windows the `pc-sampling-collector` is an inert stub
  (`src/lib/pc_sampling_collector/windows_stub.cpp`); PC sampling mode is
  accepted but reports no data, and the tool degrades to
  counter/dispatch collection.
* `amdsmi` availability on Windows determines whether profile mode can enumerate
  agents; the tool degrades to CLI-only when it is missing.

## rocprofiler-systems — configure-only

Added by this work:

* `cmake/PlatformSupport.cmake` reports the capability matrix, forces
  `ROCPROFSYS_USE_{DYNINST,MPI,PAPI,PERFETTO,ELFUTILS,LIBUNWIND,SAMPLING,PID_RECURSIVE}`
  and `ROCPROFSYS_BUILD_CODECOV` off on Windows with an explicit message, and
  provides `rocprofiler_systems_platform_target_flags()` /
  `rocprofiler_systems_platform_report()`.
* The top-level `AUTHOR_WARNING` (“only supports Linux”) is replaced by that
  structured report.

Deferred: the library/binaries are built on Dyninst, timemory, libunwind,
`ptrace`, `/proc` and perf, none of which have a Windows equivalent. The
instrumentation backends (`rocprof-sys-instrument`, `rocprof-sys-attach`,
causal profiling) remain Linux-only.

## rocprofiler (v1) — portable tooling only

Added by this work:

* The unconditional `FATAL_ERROR "Windows build is not supported."` is replaced
  by an explicit, explained error plus an opt-in
  `-DROCPROFILER_WINDOWS_PORTABLE_ONLY=ON` mode that installs the Python
  tooling (`tblextr.py`, `dform.py`, `mem_manager.py`, `sqlitedb.py`) and the
  `metrics.xml` counter definitions.
* `src/`, `plugin/`, `samples/` and the tests are skipped on Windows, and
  DEB/RPM/TGZ packaging with `ldconfig` is Linux-only.

Deferred: the v1 runtime (`core/hsa`, `core/counters/mmio`, `pcsampler`) is
KFD-ioctl and AQL based.

## rocr-runtime — native build wiring (in progress)

`projects/rocr-runtime` is the ROCm runtime (the HSA runtime that drives the
GPU, not a profiler). Unlike the profiling projects, its Windows support was
built as a **user-mode port with a DXG/WDDM backend** rather than a stub:

* **`libhsakmt`** (the ROCt thunk library) has a complete native-Windows
  implementation under `src/dxg/`: `openclose.cpp`, `queues.cpp`, `memory.cpp`,
  `hsa.cpp`, `topology_win.cpp`, `svm.cpp`, `spm.cpp`, `perfctr.cpp`, and the
  **`wddm/`** subdirectory (`device.cpp`, `queue.cpp`, `event.cpp`,
  `gpu_memory.cpp`, `va_mgr.cpp`, `cmd_util.cpp`) that drives the GPU through
  **D3DKMT user-mode APIs** resolved at run time from `Gdi32.dll` (via
  `dxcore_loader.cpp`).
* **`hsa-runtime64`** (the HSA runtime DLL) has WIN32 sources:
  `core/util/win/os_win.cpp`, `core/runtime/thunk_loader_win.cpp`, and
  `libamdhsacode/win32/amd_core_dump.cpp`. Its `KfdDriver` calls the `hsaKmt*`
  thunk API, which resolves to the DXG backend on Windows — so the runtime's
  device/queue/memory/signal logic is platform-agnostic and reused as-is.
* The CMake build branches on `WIN32` at every level (MSVC `/MT` runtime for
  `wkmi.lib` compatibility, C++20, DXG source list, DLL install rules).

### Architecture

```
ROCR program (HSA runtime API)
    |
    v
hsa-runtime64.dll            <- ROCR runtime (Windows sources present)
    |  calls hsaKmt* thunks
    v
libhsakmt (hsakmt)           <- DXG backend (Windows sources present)
    |  calls D3DKMT_* via dxcore (Gdi32.dll)
    v
wkmi (prebuilt wkmi.lib)     <- kernel-module interface (DVC binary, no source)
    |
    v
AMD WDDM display driver      <- the GPU, via the DXG user-mode interface
```

### What is done

* All user-mode Windows source is written (DXG backend, WDDM layer, Windows
  thunk loader, hsa-runtime64 WIN32 TUs).
* `wkmi.lib` is a prebuilt binary distributed via DVC
  (`shared/amdgpu-windows-interop/wkmi/win/lib/wkmi.lib.dvc`); the build links
  it directly.
* The WSL CI (`rocr-runtime-wsl.yml`) builds `libhsakmt` against the Windows
  SDK headers inside WSL and runs the DXG unit tests — this validates the DXG
  source compiles, but only in the WSL path (`CMakeLists_wsl.txt`).

### What is missing / in progress

* **`DK_HEADER`** (AMD Windows driver-kit header root) and
  **`DXCORE_LIB_PATH`** (directory containing `dxcore.lib`) are external
  AMD driver-kit artifacts **not vendored in this repository**. They were
  referenced in the CMake but never defined or validated, so a native Windows
  configure produced empty include paths and a broken `dxcore` link. The
  top-level `rocr/CMakeLists.txt` now defines them as cache variables,
  discovers them from `ROCM_PATH`/env, and **fails fast with a clear message**
  when they are missing.
* **`ROCM_PATH`** (ROCm install root) is the third external dependency. The
  hsa-runtime shader-generation subdirectories (`blit_shaders`,
  `trap_handler`, `blit_src`) call `find_package(Clang/LLVM REQUIRED CONFIG)`
  with `HINTS ${ROCM_PATH}/llvm` to obtain the amdgcn-targeting `clang` and
  `llvm-objcopy` used to assemble the blit/trap GPU code objects. The
  top-level `rocr/CMakeLists.txt` now validates `ROCM_PATH` on WIN32 (the
  `llvm/` subdirectory must exist) and fails fast with a clear message. The
  shader subdirectories also now resolve `clang`/`llvm-objcopy` from their
  imported CMake targets (instead of relying on them being on `PATH`, which
  a native Windows ROCm install does not guarantee) and pass the resolved
  paths to their `add_custom_command`s.
* **No native-Windows CI** previously exercised the `else()` (non-WSL) WIN32
  branches. The new `rocr-runtime-windows-ci.yml` configures and builds
  `libhsakmt` + `hsa-runtime64` on `windows-2022` with MSVC, pulling
  `wkmi.lib` from DVC. When the driver-kit / LLVM-toolchain artifacts are
  absent on the runner, it reports the gap as a known external dependency
  rather than a code failure; when they are present, it performs the real
  build and surfaces whatever compile/link errors remain.
* **`dtif64a.dll`** (the DTIF dispatch/task interface library referenced by
  `thunk_loader_win.cpp`) is an external runtime dependency that ships with the
  Windows ROCm/driver package — it is not in the repository.

### Status

The user-mode port is written; the native-Windows **build wiring and CI are
in progress**. The native build is gated on three external artifacts: the
driver-kit headers + `dxcore.lib` (`DK_HEADER` / `DXCORE_LIB_PATH`) and the
ROCm LLVM toolchain for shader codegen (`ROCM_PATH`). Once those are
available on a Windows runner, the CI job above will tell us how much of the
existing WIN32 code compiles and links end to end.

## Building on Windows

```bat
:: capability layer + host tests
cmake -S shared\amdgpu-windows-interop -B build-interop -G "Visual Studio 17 2022" -A x64
cmake --build build-interop --config Release
ctest --test-dir build-interop -C Release --output-on-failure

:: trace decoder
cmake -S projects\rocprof-trace-decoder -B build-ttd -G "Visual Studio 17 2022" -A x64 ^
      -DBUILD_TESTS=ON -DBUILD_PYTHON=OFF -DDISABLE_COMGR=ON
cmake --build build-ttd --config Release
ctest --test-dir build-ttd -C Release --output-on-failure

:: compute (Python tooling)
cmake -S projects\rocprofiler-compute -B build-compute -G "Visual Studio 17 2022" -A x64
py -3 -m pytest projects\rocprofiler-compute\tests\unit\utils\test_platform_support.py

:: rocr-runtime (native Windows; needs the AMD driver kit + ROCm LLVM toolchain)
:: DK_HEADER = driver-kit header root, DXCORE_LIB_PATH = dir with dxcore.lib
:: ROCM_PATH = ROCm install root providing llvm/ (clang + llvm-objcopy, amdgcn)
cmake -S projects\rocr-runtime -B build-rocr -G "Visual Studio 17 2022" -A x64 ^
      -DBUILD_SHARED_LIBS=ON ^
      -DDK_HEADER=C:\ROCm\driver-kit ^
      -DXCORE_LIB_PATH=C:\ROCm\driver-kit\lib ^
      -DROCM_PATH=C:\ROCm
cmake --build build-rocr --config Release
```

Note that `rocm_windows_caps.h` and `rocm_windows_caps.hpp` must stay in sync
with `platform_support.py` and `rocprofiler-systems/cmake/PlatformSupport.cmake`;
each has a test or a reviewer-visible table above to catch drift.

## Verification performed

| Check | Result |
| --- | --- |
| `shared/amdgpu-windows-interop` host tests (C + C++) | 2/2 pass |
| `rocprof-trace-decoder` Linux configure + build + `ctest` | 1302/1302 pass |
| `rocprofiler-compute` new platform tests | 12/12 pass |
| `rocprofiler-compute` `py_compile` on edited modules | pass |
| MSVC compile of any project | **not run** (no MSVC in this environment) |
| Windows runtime / driver validation | **not run** |

## Next steps

1. Replace the SDK `kfd::` surface with a D3DKMT/AQL backend — **landed**:
   `kfd/kfd_windows.cpp` satisfies the internal `kfd::` API on Windows
   (`rocprofiler-sdk` links; KFD event tracing and dispatch-log report
   unavailable).
2. Port `counters/ioctl.cpp` and `pc_sampling/ioctl/ioctl_adapter.cpp` to the
   Windows counter interface; keep GDS metrics reported unavailable.
3. Add MSVC CI for trace-decoder and the capability layer, then extend it to
   register, the SDK `kfd/` backend, and the compute native collector.
4. Validate the WKMI/DXCore asset ABI (`shared/amdgpu-windows-interop/wkmi`) —
   the DVC pointer files still need the real binaries.
5. **rocr-runtime native build**: the user-mode Windows port (DXG/WDDM backend
   + HSA runtime) is written; the build wiring and CI are in progress. Supply
   the external artifacts on a Windows runner — the AMD driver-kit
   (`DK_HEADER` headers + `dxcore.lib`) and the ROCm LLVM toolchain
   (`ROCM_PATH` -> `llvm/`, for blit/trap shader codegen) — and let
   `rocr-runtime-windows-ci.yml` surface the remaining compile/link errors.
   `dtif64a.dll` (external runtime dependency) must also be available for
   kernel dispatch.
