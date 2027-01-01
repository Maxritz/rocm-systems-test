// MIT License
//
// Copyright (c) 2026 Advanced Micro Devices, Inc. All rights reserved.

#include "rocm_windows_caps.h"
#include "rocm_windows_caps.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>

int
main()
{
    const auto caps = rocm::windows::get_capabilities();

    // The capability macros in the header and the C++ view must agree with the
    // C accessor, on both Linux and Windows builds.
    assert(caps.kfd_available == rocm_windows_has_kfd());
    assert(caps.gds_available == rocm_windows_has_gds());
    assert(caps.kfd_available == ROCM_WINDOWS_HAS_KFD);
    assert(caps.gds_available == ROCM_WINDOWS_HAS_GDS);
    assert(caps.d3dkmt_available == ROCM_WINDOWS_HAS_D3DKMT);
    assert(caps.perf_event_available == ROCM_WINDOWS_HAS_PERF_EVENT);

#if defined(_WIN32)
    assert(caps.kfd_available == 0);
    assert(caps.libdrm_available == 0);
    assert(caps.perf_event_available == 0);
    assert(caps.gds_available == 0);
    assert(caps.d3dkmt_available == 1);
    assert(std::strcmp(rocm::windows::agent_backend().data(), "d3dkmt") == 0);
    assert(std::strstr(caps.kfd_unavailable_reason, "/dev/kfd") != nullptr);
    assert(std::strstr(caps.gds_unavailable_reason, "GDS") != nullptr);
#else
    assert(caps.kfd_available == 1);
    assert(caps.gds_available == 1);
    assert(std::strcmp(rocm::windows::agent_backend().data(), "kfd") == 0);
#endif

    std::printf("kfd=%d gds=%d d3dkmt=%d backend=%s\n",
                caps.kfd_available,
                caps.gds_available,
                caps.d3dkmt_available,
                caps.agent_backend);
    return 0;
}
