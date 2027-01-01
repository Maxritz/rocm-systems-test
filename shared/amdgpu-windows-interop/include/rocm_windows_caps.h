/* MIT License
 *
 * Copyright (c) 2026 Advanced Micro Devices, Inc. All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

/**
 * @file rocm_windows_caps.h
 * @brief Platform capability flags shared by the ROCm profiler projects.
 *
 * Windows does not expose the Linux KFD character device (/dev/kfd), its
 * ioctl ABI, libdrm/amdgpu DRM nodes, perf_event, or GDS counter programming.
 * Profiler code that relies on those interfaces must degrade gracefully on
 * Windows instead of attempting to open files or issue ioctls that cannot
 * exist. This header has no dependency on <windows.h> and can be included
 * by both C and C++ translation units on any host.
 */

#pragma once

#ifdef __cplusplus
extern "C"
{
#endif

/* Set to 1 when compiling for native Windows (not WSL, which runs Linux). */
#if defined(_WIN32)
#    define ROCM_WINDOWS_PORT 1
#else
#    define ROCM_WINDOWS_PORT 0
#endif

/* Linux-style KFD (/dev/kfd + amdgpu_kfd ioctl ABI) is unavailable on
 * native Windows. Windows agent enumeration uses D3DKMT (and optionally
 * the AMD-private wkmi bridge) instead. */
#if ROCM_WINDOWS_PORT
#    define ROCM_WINDOWS_HAS_KFD        0
#    define ROCM_WINDOWS_HAS_LIBDRM     0
#    define ROCM_WINDOWS_HAS_PERF_EVENT 0
#    define ROCM_WINDOWS_HAS_GDS        0
#    define ROCM_WINDOWS_HAS_D3DKMT     1
#else
#    define ROCM_WINDOWS_HAS_KFD        1
#    define ROCM_WINDOWS_HAS_LIBDRM     1
#    define ROCM_WINDOWS_HAS_PERF_EVENT 1
#    define ROCM_WINDOWS_HAS_GDS        1
#    define ROCM_WINDOWS_HAS_D3DKMT     0
#endif

/* Convenience macros for guarding code that cannot compile or run without
 * KFD / GDS. Overridable by the build system (e.g. to model a driver that
 * lacks GDS support on Linux as well). */
#ifndef ROCM_WINDOWS_NO_KFD
#    define ROCM_WINDOWS_NO_KFD (!ROCM_WINDOWS_HAS_KFD)
#endif

#ifndef ROCM_WINDOWS_NO_GDS
#    define ROCM_WINDOWS_NO_GDS (!ROCM_WINDOWS_HAS_GDS)
#endif

typedef struct rocm_windows_capabilities
{
    int kfd_available;        /* /dev/kfd ioctl surface */
    int libdrm_available;     /* /dev/dri + libdrm_amdgpu */
    int perf_event_available; /* Linux perf_event_open */
    int gds_available;        /* Global Diff/Sample counter programming */
    int d3dkmt_available;     /* D3DKMT/WDDM agent enumeration */
    const char* agent_backend;
    const char* kfd_unavailable_reason;
    const char* gds_unavailable_reason;
} rocm_windows_capabilities_t;

/** Returns the compile-time capability set for the current platform. */
static inline rocm_windows_capabilities_t
rocm_windows_get_capabilities(void)
{
    rocm_windows_capabilities_t caps;
    caps.kfd_available = ROCM_WINDOWS_HAS_KFD;
    caps.libdrm_available = ROCM_WINDOWS_HAS_LIBDRM;
    caps.perf_event_available = ROCM_WINDOWS_HAS_PERF_EVENT;
    caps.gds_available = ROCM_WINDOWS_HAS_GDS;
    caps.d3dkmt_available = ROCM_WINDOWS_HAS_D3DKMT;
    caps.agent_backend =
        (caps.kfd_available ? "kfd" : (caps.d3dkmt_available ? "d3dkmt" : "none"));
    caps.kfd_unavailable_reason =
        "native Windows has no /dev/kfd character device or amdgpu_kfd ioctl ABI";
    caps.gds_unavailable_reason =
        "GDS counter programming is not available on the Windows WDDM driver stack";
    return caps;
}

/** True when the active platform can open /dev/kfd. */
static inline int
rocm_windows_has_kfd(void)
{
    return rocm_windows_get_capabilities().kfd_available;
}

/** True when the active platform can program GDS counters. */
static inline int
rocm_windows_has_gds(void)
{
    return rocm_windows_get_capabilities().gds_available;
}

#ifdef __cplusplus
}
#endif
