// MIT License
//
// Copyright (c) 2026 Advanced Micro Devices, Inc. All rights reserved.

#include "wkmi_topology.hpp"

#include <limits>

namespace rocprofiler
{
namespace platform
{
namespace windows
{
namespace
{
uint32_t
count_bits(uint8_t value)
{
    uint32_t result = 0;
    while(value != 0)
    {
        result += value & 1u;
        value >>= 1u;
    }
    return result;
}

bool
to_u32(uint64_t value)
{
    return value <= std::numeric_limits<uint32_t>::max();
}
}  // namespace

bool
wkmi_resolve_compute_topology(const wkmi_device_info& info,
                              wkmi_compute_topology&  out,
                              std::string&            error)
{
    out   = wkmi_compute_topology{};
    error = {};

    if(info.major <= 0 || info.minor < 0 || info.stepping < 0)
    {
        error = "wkmi reported an invalid GFX version";
        return false;
    }
    if(info.num_shader_engine == 0 || info.shader_array_per_shader_engine == 0)
    {
        error = "wkmi reported no shader engines or shader arrays";
        return false;
    }
    if(info.simd_per_cu == 0 || info.wavefront_size == 0 || info.wave_per_cu == 0)
    {
        error = "wkmi reported incomplete compute-unit limits";
        return false;
    }

    const auto gfx_version = static_cast<uint64_t>(info.major) * 10000 +
                             static_cast<uint64_t>(info.minor) * 100 +
                             static_cast<uint64_t>(info.stepping);
    if(!to_u32(gfx_version))
    {
        error = "wkmi GFX version does not fit the public topology field";
        return false;
    }

    uint64_t cu_count = info.compute_unit_count;
    if(cu_count == 0)
    {
        if(!info.wgp_masks_valid)
        {
            error = "wkmi supplied neither a CU count nor valid WGP masks";
            return false;
        }

        // The mask arrays have one [SE][SA] plane, not an XCC dimension.
        // Do not guess how a multi-XCC plane should be replicated.
        if(info.num_xcc > 1)
        {
            error = "WGP-mask topology is ambiguous for multiple XCCs";
            return false;
        }
        if(info.num_shader_engine > kMaxWkmiShaderEngines ||
           info.shader_array_per_shader_engine > kMaxWkmiShaderArraysPerSe)
        {
            error = "WGP-mask topology exceeds the wkmi mask dimensions";
            return false;
        }

        // This is the same architecture rule used by the SDK's DRM CU
        // bitmap code: GFX9 and gfx125x have one CU per WGP; other RDNA
        // parts have two. Tensor WGPs are deliberately not assigned a
        // universal CU count.
        const uint32_t cu_bits_per_wgp =
            (gfx_version < 100000 || gfx_version / 100 == 1205) ? 1u : 2u;
        uint64_t active_wgps = 0;
        for(uint32_t se = 0; se < info.num_shader_engine; ++se)
        {
            for(uint32_t sa = 0; sa < info.shader_array_per_shader_engine; ++sa)
            {
                const auto active = info.active_wgp[se][sa];
                if((active & info.is_twgp[se][sa]) != 0)
                {
                    error = "WGP-mask topology contains an active tensor WGP";
                    return false;
                }
                active_wgps += count_bits(active);
            }
        }
        if(active_wgps == 0)
        {
            error = "WGP masks contain no active WGPs";
            return false;
        }

        cu_count = active_wgps * cu_bits_per_wgp;
        if(!to_u32(cu_count))
        {
            error = "derived CU count overflows the public topology field";
            return false;
        }
    }

    const uint64_t array_count =
        static_cast<uint64_t>(info.num_shader_engine) * info.shader_array_per_shader_engine;
    const uint64_t simd_count = cu_count * info.simd_per_cu;
    if(!to_u32(array_count) || !to_u32(simd_count) || cu_count == 0)
    {
        error = "derived topology count is zero or overflows the public fields";
        return false;
    }

    auto result                  = wkmi_compute_topology{};
    result.gfx_target_version    = static_cast<uint32_t>(gfx_version);
    result.cu_count              = static_cast<uint32_t>(cu_count);
    result.simd_count            = static_cast<uint32_t>(simd_count);
    result.array_count           = static_cast<uint32_t>(array_count);
    result.num_shader_banks      = info.num_shader_engine;
    result.simd_arrays_per_engine = info.shader_array_per_shader_engine;
    result.cu_per_simd_array     = result.cu_count / result.array_count;
    result.cu_per_engine         = result.cu_count / result.num_shader_banks;
    result.max_waves_per_simd    = info.wave_per_cu / info.simd_per_cu;

    // These scalar fields are used as divisors by counter collection. Do not
    // publish a record which would immediately divide by zero. As with the
    // existing WSL/KFD mapping, asymmetric arrays use integer division; the
    // original masks remain available in wkmi_device_info for bitmap clients.
    if(result.cu_per_simd_array == 0 || result.cu_per_engine == 0)
    {
        error = "derived CU distribution is too small for a publishable agent";
        return false;
    }

    out = result;
    return true;
}
}  // namespace windows
}  // namespace platform
}  // namespace rocprofiler
