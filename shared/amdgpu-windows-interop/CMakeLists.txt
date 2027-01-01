# MIT License
#
# Copyright (c) 2026 Advanced Micro Devices, Inc. All rights reserved.
#
# Standalone entry point for the shared AMDGPU Windows interop layer so its host
# tests can be built and run independently of the profiler projects:
#
#   cmake -S shared/amdgpu-windows-interop -B build-interop
#   cmake --build build-interop
#   ctest --test-dir build-interop --output-on-failure

cmake_minimum_required(VERSION 3.16.0)

project(rocm-windows-interop LANGUAGES C CXX)

option(BUILD_TESTS "Build the capability-layer host tests" ON)

if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
