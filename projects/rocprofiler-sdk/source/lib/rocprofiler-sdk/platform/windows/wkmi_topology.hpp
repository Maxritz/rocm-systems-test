// MIT License
//
// Copyright (c) 2026 Advanced Micro Devices, Inc. All rights reserved.

#pragma once

#include "wkmi_bridge.hpp"

#include <cstdint>
#include <string>

namespace rocprofiler
{
namespace platform
{
namespace windows
{
// Plain topology values derived from wkmi_device_info. This type deliberately
// has no Windows or HSA dependencies so the conversion can be unit-tested on
// any host.
struct wkmi_compute_topology
{
    uint32_t gfx_target_version   = 0;
    uint32_t cu_count             = 0;
    uint32_t simd_count           = 0;
    uint32_t array_count          = 0;
    uint32_t num_shader_banks     = 0;
    uint32_t simd_arrays_per_engine = 0;
    uint32_t cu_per_simd_array    = 0;
    uint32_t cu_per_engine        = 0;
    uint32_t max_waves_per_simd   = 0;
};

// Resolve the scalar fields needed by rocprofiler_agent_t. If wkmi supplied a
// nonzero compute_unit_count it is authoritative. When wkmi supplies masks
// instead (compute_unit_count == 0), only a single-XCC, regular-WGP layout with
// a known CU-per-WGP rule is converted. Tensor/mixed and multi-XCC mask layouts
// return false rather than inventing a count. On failure out is reset and
// error contains a diagnostic suitable for logging.
bool
wkmi_resolve_compute_topology(const wkmi_device_info&   info,
                              wkmi_compute_topology&    out,
                              std::string&              error);
}  // namespace windows
}  // namespace platform
}  // namespace rocprofiler
