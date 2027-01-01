// MIT License
//
// Copyright (c) 2026 Advanced Micro Devices, Inc. All rights reserved.

#include "lib/rocprofiler-sdk/platform/windows/wkmi_topology.hpp"

#include <gtest/gtest.h>

#include <string>

namespace
{
using ::rocprofiler::platform::windows::wkmi_compute_topology;
using ::rocprofiler::platform::windows::wkmi_device_info;
using ::rocprofiler::platform::windows::wkmi_resolve_compute_topology;

wkmi_device_info
make_info()
{
    auto info                       = wkmi_device_info{};
    info.major                      = 11;
    info.minor                      = 5;
    info.num_shader_engine          = 2;
    info.shader_array_per_shader_engine = 2;
    info.simd_per_cu                = 2;
    info.wavefront_size             = 32;
    info.wave_per_cu                = 40;
    info.wgp_masks_valid            = true;
    return info;
}

TEST(wkmi_topology, derives_regular_wgp_masks_when_cu_count_is_zero)
{
    auto info = make_info();
    info.active_wgp[0][0] = 0x17;  // WGPs 0, 1, 2 and 4
    info.active_wgp[0][1] = 0x03;
    info.active_wgp[1][0] = 0x0f;

    auto topology = wkmi_compute_topology{};
    auto error    = std::string{};
    ASSERT_TRUE(wkmi_resolve_compute_topology(info, topology, error)) << error;
    EXPECT_EQ(topology.gfx_target_version, 110500u);
    EXPECT_EQ(topology.cu_count, 20u);
    EXPECT_EQ(topology.simd_count, 40u);
    EXPECT_EQ(topology.array_count, 4u);
    EXPECT_EQ(topology.cu_per_simd_array, 5u);
    EXPECT_EQ(topology.num_shader_banks, 2u);
    EXPECT_EQ(topology.cu_per_engine, 10u);
}

TEST(wkmi_topology, gfx125x_uses_one_cu_per_wgp)
{
    auto info = make_info();
    info.major = 12;
    info.num_shader_engine = 1;
    info.shader_array_per_shader_engine = 1;
    info.active_wgp[0][0] = 0x03;

    auto topology = wkmi_compute_topology{};
    auto error    = std::string{};
    ASSERT_TRUE(wkmi_resolve_compute_topology(info, topology, error)) << error;
    EXPECT_EQ(topology.gfx_target_version, 120500u);
    EXPECT_EQ(topology.cu_count, 2u);
}

TEST(wkmi_topology, nonzero_wkmi_count_is_authoritative)
{
    auto info = make_info();
    info.compute_unit_count = 64;
    info.wgp_masks_valid = false;

    auto topology = wkmi_compute_topology{};
    auto error    = std::string{};
    ASSERT_TRUE(wkmi_resolve_compute_topology(info, topology, error)) << error;
    EXPECT_EQ(topology.cu_count, 64u);
    EXPECT_EQ(topology.simd_count, 128u);
}

TEST(wkmi_topology, rejects_missing_or_ambiguous_topology)
{
    auto topology = wkmi_compute_topology{};
    auto error    = std::string{};

    auto missing = make_info();
    missing.wgp_masks_valid = false;
    EXPECT_FALSE(wkmi_resolve_compute_topology(missing, topology, error));
    EXPECT_EQ(topology.cu_count, 0u);
    EXPECT_FALSE(error.empty());

    auto tensor = make_info();
    tensor.active_wgp[0][0] = 0x03;
    tensor.is_twgp[0][0] = 0x01;
    EXPECT_FALSE(wkmi_resolve_compute_topology(tensor, topology, error));

    auto multi_xcc = make_info();
    multi_xcc.num_xcc = 2;
    EXPECT_FALSE(wkmi_resolve_compute_topology(multi_xcc, topology, error));
}
}  // namespace
