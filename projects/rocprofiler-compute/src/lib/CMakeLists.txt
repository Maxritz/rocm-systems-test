cmake_minimum_required(VERSION 3.21)
project(rocprofiler-compute-tool LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

list(APPEND CMAKE_PREFIX_PATH $ENV{ROCM_PATH} "/opt/rocm/")

# TheRock ROCm bundles elfutils and zlib under lib/rocm_sysdeps; prefer them
# when present, otherwise fall through to the distro packages.
foreach(rocm_root IN LISTS CMAKE_PREFIX_PATH)
    if(IS_DIRECTORY "${rocm_root}/lib/rocm_sysdeps/lib")
        list(PREPEND CMAKE_LIBRARY_PATH "${rocm_root}/lib/rocm_sysdeps/lib")
        set(ENV{PKG_CONFIG_PATH}
            "${rocm_root}/lib/rocm_sysdeps/lib/pkgconfig:$ENV{PKG_CONFIG_PATH}"
        )
        break()
    endif()
endforeach()

find_package(rocprofiler-sdk REQUIRED CONFIG)

# zlib backs the gzip output stream. Linux finds it through pkg-config (the
# SDK's find_package(ZLIB) can pick up ROCm headers without libz); native
# Windows ROCm installs ship zlib as a plain library, so use the CMake module
# there.
if(WIN32)
    find_package(ZLIB REQUIRED)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(zlib REQUIRED IMPORTED_TARGET zlib)
    if(NOT TARGET ZLIB::ZLIB)
        add_library(ZLIB::ZLIB ALIAS PkgConfig::zlib)
    endif()

    # libdw has no upstream CMake config and the SDK's bundled Findlibdw.cmake is
    # brittle across pkg-config / multiarch layouts. Define libdw::libdw via
    # pkg-config up front so the SDK's internal find_package(libdw) check finds
    # the target already present. Only the Linux PC-sampling collector consumes
    # it.
    pkg_check_modules(libdw REQUIRED IMPORTED_TARGET libdw)
    if(NOT TARGET libdw::libdw)
        add_library(libdw::libdw ALIAS PkgConfig::libdw)
    endif()

    # amd_comgr is consumed by the Linux PC-sampling collector's code-object
    # tooling; it is not a Windows build dependency.
    find_package(amd_comgr REQUIRED CONFIG)
endif()

add_subdirectory(external)
add_subdirectory(utils)
add_subdirectory(pc_sampling_collector)
add_subdirectory(rocprofiler_compute_tool)

if(WIN32)
    # The torch trace collector is a Python-module shim for the Linux torch
    # ABI (it links rocprofiler-sdk-roctx and uses a GNU ld version-script);
    # neither is available for a native MSVC build.
    message(
        STATUS
            "rocprofiler-compute: skipping torch_trace_collector on Windows "
            "(Linux torch ABI shim)")
else()
    add_subdirectory(torch_trace_collector)
endif()
