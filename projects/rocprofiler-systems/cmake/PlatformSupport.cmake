# Copyright (c) Advanced Micro Devices, Inc.
# SPDX-License-Identifier: MIT
#
# Platform capability reporting for rocprofiler-systems.
#
# rocprofiler-systems was written against Linux facilities that have no native
# Windows equivalent:
#
#   * KFD (/dev/kfd + amdgpu_kfd ioctls) for GPU queue/agent discovery,
#   * libdrm/libdrm_amdgpu and the /dev/dri render nodes,
#   * perf_event_open, ptrace/PEEKDATA, /proc/<pid>/maps and /proc/<pid>/task
#     for sampling and for the attach/detach subcommands,
#   * ELF/DWARF tooling (libdw, elfutils, libunwind) for symbolization and for
#     the Dyninst based binary rewriter,
#   * GDS (global data share) counter programming on the WDDM driver stack.
#
# Rather than failing somewhere inside a target, this module enumerates what the
# host can do, disables the options that cannot work, and defines the
# ROCM_WINDOWS_* capability macros that the sources use to select fallbacks.

include_guard(GLOBAL)

# Mirror shared/amdgpu-windows-interop/include/rocm_windows_caps.h
set(ROCPROFSYS_PLATFORM_WINDOWS OFF)
if(WIN32)
    set(ROCPROFSYS_PLATFORM_WINDOWS ON)
endif()

set(ROCPROFSYS_PLATFORM_HAS_KFD ON)
set(ROCPROFSYS_PLATFORM_HAS_LIBDRM ON)
set(ROCPROFSYS_PLATFORM_HAS_PERF_EVENT ON)
set(ROCPROFSYS_PLATFORM_HAS_PTRACE ON)
set(ROCPROFSYS_PLATFORM_HAS_ELF_TOOLING ON)
set(ROCPROFSYS_PLATFORM_HAS_GDS ON)
set(ROCPROFSYS_PLATFORM_HAS_DYNINST ON)

if(ROCPROFSYS_PLATFORM_WINDOWS)
    set(ROCPROFSYS_PLATFORM_HAS_KFD OFF)
    set(ROCPROFSYS_PLATFORM_HAS_LIBDRM OFF)
    set(ROCPROFSYS_PLATFORM_HAS_PERF_EVENT OFF)
    set(ROCPROFSYS_PLATFORM_HAS_PTRACE OFF)
    set(ROCPROFSYS_PLATFORM_HAS_ELF_TOOLING OFF)
    set(ROCPROFSYS_PLATFORM_HAS_GDS OFF)
    set(ROCPROFSYS_PLATFORM_HAS_DYNINST OFF)
endif()

# Options that cannot be satisfied on Windows. Each is forced OFF (with a
# cache entry so the user sees why) instead of failing later during the build.
set(_rocprofsys_unsupported_on_windows
    ROCPROFSYS_USE_DYNINST
    ROCPROFSYS_USE_MPI
    ROCPROFSYS_USE_PAPI
    ROCPROFSYS_USE_PERFETTO
    ROCPROFSYS_USE_ELFUTILS
    ROCPROFSYS_USE_LIBUNWIND
    ROCPROFSYS_USE_SAMPLING
    ROCPROFSYS_USE_PID_RECURSIVE
    ROCPROFSYS_BUILD_CODECOV)

if(ROCPROFSYS_PLATFORM_WINDOWS)
    foreach(_opt IN LISTS _rocprofsys_unsupported_on_windows)
        if(DEFINED ${_opt} AND ${_opt})
            message(
                STATUS
                "[rocprofiler-systems] forcing ${_opt}=OFF: not supported on native Windows"
            )
        endif()
        set(${_opt}
            OFF
            CACHE BOOL "${_opt} (forced OFF: unsupported on native Windows)" FORCE)
    endforeach()
endif()

function(rocprofiler_systems_platform_report)
    message(STATUS "[rocprofiler-systems] platform: ${CMAKE_SYSTEM_NAME}")
    foreach(
        _cap
        KFD
        LIBDRM
        PERF_EVENT
        PTRACE
        ELF_TOOLING
        GDS
        DYNINST)
        if(ROCPROFSYS_PLATFORM_HAS_${_cap})
            set(_state "yes")
        else()
            set(_state "no")
        endif()
        message(STATUS "[rocprofiler-systems]   ${_cap}: ${_state}")
    endforeach()
    if(ROCPROFSYS_PLATFORM_WINDOWS)
        message(
            STATUS
            "[rocprofiler-systems] Windows port: agent discovery uses the D3DKMT backend; "
            "KFD, libdrm, perf_event, ptrace-based attach, ELF/Dyninst rewriting and GDS "
            "counters are unavailable. Only the portable subset is configured.")
    endif()
endfunction()

function(rocprofiler_systems_platform_target_flags target)
    if(NOT TARGET ${target})
        message(FATAL_ERROR "rocprofiler_systems_platform_target_flags: unknown target ${target}")
    endif()
    if(ROCPROFSYS_PLATFORM_WINDOWS)
        target_compile_definitions(
            ${target}
            PRIVATE ROCM_WINDOWS_PORT=1
                    ROCM_WINDOWS_NO_KFD=1
                    ROCM_WINDOWS_NO_GDS=1
                    NOMINMAX
                    WIN32_LEAN_AND_MEAN
                    _CRT_SECURE_NO_WARNINGS)
        target_compile_definitions(${target} PRIVATE ROCPROFSYS_PLATFORM_WINDOWS=1)
    else()
        target_compile_definitions(${target} PRIVATE ROCPROFSYS_PLATFORM_WINDOWS=0)
    endif()
endfunction()
