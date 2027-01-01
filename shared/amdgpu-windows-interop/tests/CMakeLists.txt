# MIT License
#
# Copyright (c) 2026 Advanced Micro Devices, Inc. All rights reserved.
#
# Host-side test for the shared platform capability layer. Builds on any host
# (Linux or native Windows) because rocm_windows_caps.h has no platform
# dependencies beyond the predefined _WIN32 macro.
#
#   cmake -S shared/amdgpu-windows-interop -B build-interop
#   cmake --build build-interop
#   ctest --test-dir build-interop --output-on-failure

cmake_minimum_required(VERSION 3.16.0)

project(rocm-windows-interop-tests LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(CTest)

get_filename_component(_interop_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

list(APPEND CMAKE_MODULE_PATH "${_interop_root}/cmake")
include(RocmWindowsPort)

add_executable(caps_test caps_test.cpp)
target_include_directories(caps_test PRIVATE "${_interop_root}/include")
rocm_windows_port_target_flags(caps_test)

if(NOT MSVC)
    target_compile_options(caps_test PRIVATE -Wall -Wextra -Werror)
endif()

add_test(NAME interop-caps COMMAND caps_test)

# The header must stay usable from C translation units, so compile a tiny C
# program against it as well; a C++-only regression would otherwise slip past.
set(_caps_c_test "${CMAKE_CURRENT_BINARY_DIR}/caps_c_check.c")
file(
    WRITE "${_caps_c_test}"
    "#include <rocm_windows_caps.h>\n
int main(void)\n
{\n
    rocm_windows_capabilities_t caps = rocm_windows_get_capabilities();\n
    if (caps.kfd_available && caps.d3dkmt_available) return 1;\n
    if (!caps.agent_backend || !caps.agent_backend[0]) return 2;\n
    if (rocm_windows_has_kfd() && rocm_windows_has_gds() == 0) return 3;\n
    return 0;\n
}\n")

add_executable(caps_c_check "${_caps_c_test}")
target_include_directories(caps_c_check PRIVATE "${_interop_root}/include")
if(MSVC)
    target_compile_options(caps_c_check PRIVATE /W4)
else()
    target_compile_options(caps_c_check PRIVATE -Wall -Wextra -Werror)
endif()

add_test(NAME interop-caps-c-header COMMAND caps_c_check)
