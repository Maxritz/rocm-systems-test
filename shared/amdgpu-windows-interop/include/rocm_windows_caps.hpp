// MIT License
//
// Copyright (c) 2026 Advanced Micro Devices, Inc. All rights reserved.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.

#pragma once

#include "rocm_windows_caps.h"

#include <string_view>

namespace rocm::windows
{
using capabilities = rocm_windows_capabilities_t;

inline constexpr capabilities
get_capabilities() noexcept
{
    return capabilities{
        ROCM_WINDOWS_HAS_KFD,
        ROCM_WINDOWS_HAS_LIBDRM,
        ROCM_WINDOWS_HAS_PERF_EVENT,
        ROCM_WINDOWS_HAS_GDS,
        ROCM_WINDOWS_HAS_D3DKMT,
        (ROCM_WINDOWS_HAS_KFD ? "kfd" : (ROCM_WINDOWS_HAS_D3DKMT ? "d3dkmt" : "none")),
        "native Windows has no /dev/kfd character device or amdgpu_kfd ioctl ABI",
        "GDS counter programming is not available on the Windows WDDM driver stack",
    };
}

inline constexpr bool
has_kfd() noexcept
{
    return get_capabilities().kfd_available != 0;
}

inline constexpr bool
has_gds() noexcept
{
    return get_capabilities().gds_available != 0;
}

inline constexpr std::string_view
agent_backend() noexcept
{
    return get_capabilities().agent_backend;
}
}  // namespace rocm::windows
