# MIT License
#
# Copyright (c) 2026 Advanced Micro Devices, Inc. All rights reserved.
#
# Shared CMake helpers for the native Windows port of the ROCm profiler
# projects. Source these from a project's root CMakeLists.txt with:
#
#   list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/<rel>/shared/amdgpu-windows-interop/cmake")
#   include(RocmWindowsPort)
#   rocm_windows_port_init()

include_guard(GLOBAL)

set(ROCM_WINDOWS_PORT_CMAKE_DIR "${CMAKE_CURRENT_LIST_DIR}")

# Central capability switches. These mirror rocm_windows_caps.h so CMake source
# selection and C/C++ preprocessor guards stay in sync.
function(rocm_windows_port_init)
    if(WIN32 AND NOT CMAKE_CROSSCOMPILING)
        set(ROCM_WINDOWS_PORT ON PARENT_SCOPE)
        set(ROCM_WINDOWS_HAS_KFD OFF PARENT_SCOPE)
        set(ROCM_WINDOWS_HAS_LIBDRM OFF PARENT_SCOPE)
        set(ROCM_WINDOWS_HAS_PERF_EVENT OFF PARENT_SCOPE)
        set(ROCM_WINDOWS_HAS_GDS OFF PARENT_SCOPE)
        set(ROCM_WINDOWS_HAS_D3DKMT ON PARENT_SCOPE)
        message(STATUS
            "[rocm-windows-port] native Windows: agent backend=D3DKMT, KFD=OFF, GDS=OFF")
    else()
        set(ROCM_WINDOWS_PORT OFF PARENT_SCOPE)
        set(ROCM_WINDOWS_HAS_KFD ON PARENT_SCOPE)
        set(ROCM_WINDOWS_HAS_LIBDRM ON PARENT_SCOPE)
        set(ROCM_WINDOWS_HAS_PERF_EVENT ON PARENT_SCOPE)
        set(ROCM_WINDOWS_HAS_GDS ON PARENT_SCOPE)
        set(ROCM_WINDOWS_HAS_D3DKMT OFF PARENT_SCOPE)
    endif()
endfunction()

# Apply portable MSVC settings to a target. Deliberately does not add GCC-only
# flags; callers keep their GCC/Clang flags under if(NOT MSVC).
function(rocm_windows_port_target_flags target)
    if(NOT MSVC)
        return()
    endif()

    target_compile_options(${target} PRIVATE
        /W4 /EHsc /utf-8 /bigobj /permissive- /Zc:__cplusplus /wd4068)
    target_compile_definitions(${target} PRIVATE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        _CRT_SECURE_NO_WARNINGS
        _CRT_NONSTDC_NO_DEPRECATE
        ROCM_WINDOWS_NO_KFD=1
        ROCM_WINDOWS_NO_GDS=1)
endfunction()

# Create an INTERFACE target carrying the shared capability header and the
# platform flags so every project can consume one consistent definition set.
function(rocm_windows_port_interface)
    if(TARGET rocm-windows-port-flags)
        return()
    endif()

    get_filename_component(_rocm_win_interop_root "${ROCM_WINDOWS_PORT_CMAKE_DIR}" DIRECTORY)
    add_library(rocm-windows-port-flags INTERFACE)
    add_library(rocm::windows-port-flags ALIAS rocm-windows-port-flags)
    target_include_directories(rocm-windows-port-flags INTERFACE
        $<BUILD_INTERFACE:${_rocm_win_interop_root}/include>)

    if(MSVC)
        target_compile_options(rocm-windows-port-flags INTERFACE
            /W4 /EHsc /utf-8 /bigobj /permissive- /Zc:__cplusplus /wd4068)
        target_compile_definitions(rocm-windows-port-flags INTERFACE
            NOMINMAX
            WIN32_LEAN_AND_MEAN
            _CRT_SECURE_NO_WARNINGS
            _CRT_NONSTDC_NO_DEPRECATE
            ROCM_WINDOWS_NO_KFD=1
            ROCM_WINDOWS_NO_GDS=1)
    endif()
endfunction()
