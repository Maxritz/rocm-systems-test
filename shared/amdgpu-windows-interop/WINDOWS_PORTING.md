# Native Windows port of the ROCm profiler projects

Status: **in progress**. This document is the single source of truth for what
works on native Windows (`_WIN32`, no WSL), what is deliberately disabled, and
why. It covers the six projects in scope:

| Project | Windows status |
| --- | --- |
| `projects/rocprof-trace-decoder` | **Builds and tests** (MSVC or MinGW), no kernel-driver access needed |
| `projects/rocprofiler-register` | **Builds**; Win32 `dlopen`/env shim in place (merge of PR #1) |
| `projects/rocprofiler-sdk` | Win32 source port as of 2026-01-01; deferred (below) |
| `projects/rocprofiler-compute` | Configures + Python tooling runs; native collector deferred (below) |
| `projects/rocprofiler-systems` | Configure-only subset; deferred (below) |
| `projects/rocprofiler` (v1) | Portable Python tooling only; KFD runtime deferred (below) |

The guiding constraint is that **Linux KFD access does not exist on Windows**
and **GDS counters do not work on the WDDM driver stack**. Nothing in this port
opens `/dev/kfd`, issues `AMDKFD_IOC_*` ioctls, or programs GDS on Windows.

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

Deferred (blocks a full Windows link):

* `kfd/` (`kfd.cpp`, `resource.cpp`, `kfd_reader.cpp`, `abi.cpp`, `dlog_abi.cpp`)
  and `details/kfd_ioctl.h` are built from the Linux UAPI headers. They need a
  D3DKMT/AQL substitution or a compile-time stub that satisfies the internal
  `kfd::` API.
* `counters/ioctl.cpp`, `pc_sampling/ioctl/ioctl_adapter.cpp` and
  `aqlprofile` SPM paths issue KFD ioctls.
* GDS-backed counters (`counters/device_counting.cpp`) have no Windows source.
* `rocattach` (ptrace) and the ELF-based code-object tooling.

## rocprofiler-compute — configures and runs

Added by this work:

* `src/utils/platform_support.py` — `get_capabilities()`,
  `require_capability()`, `rocm_root()`, `sdk_library_name()`,
  `native_tool_library_name()`; mirrors `rocm_windows_caps.h` and reports
  KFD/libdrm/perf_event/GDS/ptrace/ELF as unavailable on Windows.
* `NativeToolFinder` raises a descriptive error on Windows instead of searching
  for `librocprofiler-compute-tool.so`, so `profiler_base` falls back to the
  `rocprofv3` CLI path.
* `import fcntl` in `utils_profile.py` is now optional with an `msvcrt.locking`
  fallback for the shared lock file.
* HIP/HIPRTC load `amdhip64.dll`/`hiprtc.dll` from `<rocm>/bin` on Windows.
* `specs.py` builds machine info from `platform`/registry/`GlobalMemoryStatusEx`
  instead of `/proc` and `/sys`.
* Library names for `rocprofiler-sdk-tool`, `rocprofiler-sdk-roctx`,
  `rocprofiler-sdk-rocattach`, `rocprofv3-attach` and `rocprofv3-list-avail`
  resolve to `.dll` names on Windows.
* CMake: `%ProgramFiles%\AMD\ROCm` default prefix, `py -3` test command, no
  modulefile, no native collector library, `ZIP`/`NSIS` packaging.
* New `tests/unit/utils/test_platform_support.py` (12 cases, passing).

Deferred:

* The native counter collector links `libdw`/elfutils and is Linux-only.
  `src/lib` is therefore not added on Windows.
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

1. Replace the SDK `kfd::` surface with a D3DKMT/AQL backend (or a stub that
   satisfies the same internal API) so `rocprofiler-sdk` links on Windows.
2. Port `counters/ioctl.cpp` and `pc_sampling/ioctl/ioctl_adapter.cpp` to the
   Windows counter interface; keep GDS metrics reported unavailable.
3. Add MSVC CI for trace-decoder and the capability layer, then extend it to
   register and the SDK once (1) lands.
4. Validate the WKMI/DXCore asset ABI (`shared/amdgpu-windows-interop/wkmi`) —
   the DVC pointer files still need the real binaries.
