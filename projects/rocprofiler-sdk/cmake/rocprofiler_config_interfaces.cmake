# include guard
include_guard(DIRECTORY)

include(rocprofiler_config_nolink_target)

# ########################################################################################
#
# External Packages are found here
#
# ########################################################################################

target_include_directories(
    rocprofiler-sdk-headers
    INTERFACE $<BUILD_INTERFACE:${PROJECT_BINARY_DIR}/source/include>
              $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/source/include>
              $<BUILD_INTERFACE:${PROJECT_BINARY_DIR}/source>
              $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/source>
              $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

target_compile_definitions(
    rocprofiler-sdk-headers INTERFACE $<BUILD_INTERFACE:AMD_INTERNAL_BUILD=1>
                                      $<BUILD_INTERFACE:__HIP_PLATFORM_AMD__=1>)

# ensure the env overrides the appending /opt/rocm later
string(REPLACE ":" ";" CMAKE_PREFIX_PATH "$ENV{CMAKE_PREFIX_PATH};${CMAKE_PREFIX_PATH}")

list(APPEND CMAKE_PREFIX_PATH "$ENV{HOME}/.local")

set(ROCPROFILER_DEFAULT_ROCM_PATH
    /opt/rocm
    CACHE PATH "Default search path for ROCM")

if(EXISTS ${ROCPROFILER_DEFAULT_ROCM_PATH})
    get_filename_component(_ROCPROFILER_DEFAULT_ROCM_PATH
                           "${ROCPROFILER_DEFAULT_ROCM_PATH}" REALPATH)

    if(NOT "${_ROCPROFILER_DEFAULT_ROCM_PATH}" STREQUAL
       "${ROCPROFILER_DEFAULT_ROCM_PATH}")
        set(ROCPROFILER_DEFAULT_ROCM_PATH
            "${_ROCPROFILER_DEFAULT_ROCM_PATH}"
            CACHE PATH "Default search path for ROCM" FORCE)
    endif()
endif()

# ----------------------------------------------------------------------------------------#
#
# Threading
#
# ----------------------------------------------------------------------------------------#

set(CMAKE_THREAD_PREFER_PTHREAD ON)
set(THREADS_PREFER_PTHREAD_FLAG OFF)

find_library(pthread_LIBRARY NAMES pthread pthreads)
find_package_handle_standard_args(pthread-library REQUIRED_VARS pthread_LIBRARY)

find_library(pthread_LIBRARY NAMES pthread pthreads)
find_package_handle_standard_args(pthread-library REQUIRED_VARS pthread_LIBRARY)

if(pthread_LIBRARY)
    target_link_libraries(rocprofiler-sdk-threading INTERFACE ${pthread_LIBRARY})
else()
    find_package(Threads ${rocprofiler_FIND_QUIETLY} ${rocprofiler_FIND_REQUIREMENT})

    if(Threads_FOUND)
        target_link_libraries(rocprofiler-sdk-threading INTERFACE Threads::Threads)
    endif()
endif()

# ----------------------------------------------------------------------------------------#
#
# dynamic linking (dl) and runtime (rt) libraries
#
# ----------------------------------------------------------------------------------------#

foreach(_LIB dl rt)
    find_library(${_LIB}_LIBRARY NAMES ${_LIB})
    find_package_handle_standard_args(${_LIB}-library REQUIRED_VARS ${_LIB}_LIBRARY)

    if(${_LIB}_LIBRARY)
        target_link_libraries(rocprofiler-sdk-threading INTERFACE ${${_LIB}_LIBRARY})
    endif()
endforeach()

# ----------------------------------------------------------------------------------------#
#
# atomic library
#
# ----------------------------------------------------------------------------------------#

# ----------------------------------------------------------------------------------------#
#
# filesystem library
#
# ----------------------------------------------------------------------------------------#

if(NOT ROCPROFILER_BUILD_GHC_FS)
    if(CMAKE_CXX_COMPILER_IS_GNU AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9.1)
        target_link_libraries(rocprofiler-sdk-cxx-filesystem INTERFACE stdc++fs)
    elseif(CMAKE_CXX_COMPILER_IS_CLANG AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9.0)
        target_link_libraries(rocprofiler-sdk-cxx-filesystem INTERFACE c++fs)
    endif()
endif()

# ----------------------------------------------------------------------------------------#
#
# HIP
#
# ----------------------------------------------------------------------------------------#

find_package(rocm_version 6.2)

if(rocm_version_FOUND)
    list(APPEND CMAKE_PREFIX_PATH "${rocm_version_DIR}" "${rocm_version_DIR}/llvm")
    list(APPEND CMAKE_MODULE_PATH "${rocm_version_DIR}/hip/cmake"
         "${rocm_version_DIR}/lib/cmake")
endif()

find_package(
    hip
    REQUIRED
    CONFIG
    HINTS
    ${rocm_version_DIR}
    ${ROCM_PATH}
    PATHS
    ${rocm_version_DIR}
    ${ROCM_PATH})

if(hip_VERSION VERSION_LESS "6.2")
    message(FATAL_ERROR "HIP version is ${hip_VERSION}, requires at least 6.2")
endif()

target_link_libraries(rocprofiler-sdk-hip INTERFACE hip::host)
rocprofiler_config_nolink_target(rocprofiler-sdk-hip-nolink hip::host)

# ----------------------------------------------------------------------------------------#
#
# Advanced thread trace decoder
#
# ----------------------------------------------------------------------------------------#

find_package(rocprof-trace-decoder 0.2.1 CONFIG)

# The decoder is a runtime dlopen dependency and ships no version.h, so forward its SONAME
# version from the CMake package to consumers that dlopen it (thread_trace/dl.cpp).
if(rocprof-trace-decoder_FOUND AND DEFINED rocprof-trace-decoder_VERSION_MAJOR)
    # Some packages publish only MAJOR.MINOR.
    set(_rocprof_trace_decoder_patch 0)
    if(DEFINED rocprof-trace-decoder_VERSION_PATCH)
        set(_rocprof_trace_decoder_patch ${rocprof-trace-decoder_VERSION_PATCH})
    endif()
    target_compile_definitions(
        rocprofiler-sdk-rocprof-trace-decoder
        INTERFACE
            ROCPROFILER_ATT_DECODER_SOVERSION_MAJOR=${rocprof-trace-decoder_VERSION_MAJOR}
            ROCPROFILER_ATT_DECODER_SOVERSION_MINOR=${rocprof-trace-decoder_VERSION_MINOR}
            ROCPROFILER_ATT_DECODER_SOVERSION_PATCH=${_rocprof_trace_decoder_patch})
    unset(_rocprof_trace_decoder_patch)
else()
    message(
        WARNING
            "rocprof-trace-decoder package/version not found: "
            "ROCPROFILER_ATT_DECODER_SOVERSION_MAJOR/MINOR/PATCH will not be defined. The "
            "ATT decoder loader will only try the unversioned "
            "'librocprof-trace-decoder.so' and will fail to "
            "load the versioned decoder on runtime-only ROCm installs. Ensure the "
            "rocprof-trace-decoder CMake config is on CMAKE_PREFIX_PATH.")
endif()

# ----------------------------------------------------------------------------------------#
#
# HSA runtime
#
# HSA runtime 1.14 is the PC-sampling floor, and PC sampling is a KFD/
# perf_event facility: neither exists on the native Windows WDDM stack (see
# shared/amdgpu-windows-interop/WINDOWS_PORTING.md). A stock ROCm Windows
# install also ships no hsa-runtime64Config.cmake, so the find is not
# REQUIRED there: the runtime is probed quietly and linked when present (the
# frozen HSA ABI header types are used across the SDK), and the version is
# always pinned below the PC-sampling floor so the pc_sampling module compiles
# out. The rocprofiler-sdk-hsa-runtime interface stays empty when the probe
# finds nothing -- same treatment as the DRM interface below.
if(WIN32)
    find_package(
        hsa-runtime64
        CONFIG
        QUIET
        HINTS
        ${rocm_version_DIR}
        ${ROCM_PATH}
        PATHS
        ${rocm_version_DIR}
        ${ROCM_PATH})
    if(hsa-runtime64_FOUND)
        target_link_libraries(rocprofiler-sdk-hsa-runtime INTERFACE hsa-runtime64::hsa-runtime64)
        rocprofiler_config_nolink_target(rocprofiler-sdk-hsa-runtime-nolink
                                         hsa-runtime64::hsa-runtime64)
        string(REPLACE "." ";" HSA_RUNTIME_VERSION "${hsa-runtime64_VERSION}")
        # the following values are encoded into version.h
        list(GET HSA_RUNTIME_VERSION 0 HSA_RUNTIME_VERSION_MAJOR)
        list(GET HSA_RUNTIME_VERSION 1 HSA_RUNTIME_VERSION_MINOR)
        # The HSA include dirs are present, so the API-table version parse
        # (feeds ext_version.h) can run as on Linux.
        rocprofiler_parse_hsa_api_table_versions(rocprofiler-sdk-hsa-runtime-nolink)
    else()
        message(
            STATUS
                "rocprofiler-sdk: HSA runtime dev files not found on Windows; "
                "rocprofiler-sdk-hsa-runtime stays an empty interface")
        set(HSA_RUNTIME_VERSION "0;0;0")
        set(HSA_RUNTIME_VERSION_MAJOR 0)
        set(HSA_RUNTIME_VERSION_MINOR 0)
    endif()
    # PC sampling stays off on Windows regardless of the runtime version: it
    # needs KFD ioctls and perf_event_open, neither of which exists on WDDM.
    set(hsa-runtime64_VERSION "0.0.0")
else()
    find_package(
        hsa-runtime64
        1.14
        REQUIRED
        CONFIG
        HINTS
        ${rocm_version_DIR}
        ${ROCM_PATH}
        PATHS
        ${rocm_version_DIR}
        ${ROCM_PATH})

    string(REPLACE "." ";" HSA_RUNTIME_VERSION "${hsa-runtime64_VERSION}")

    # the following values are encoded into version.h
    list(GET HSA_RUNTIME_VERSION 0 HSA_RUNTIME_VERSION_MAJOR)
    list(GET HSA_RUNTIME_VERSION 1 HSA_RUNTIME_VERSION_MINOR)

    target_link_libraries(rocprofiler-sdk-hsa-runtime INTERFACE hsa-runtime64::hsa-runtime64)
    rocprofiler_config_nolink_target(rocprofiler-sdk-hsa-runtime-nolink
                                     hsa-runtime64::hsa-runtime64)

    rocprofiler_parse_hsa_api_table_versions(rocprofiler-sdk-hsa-runtime-nolink)
endif()

# ----------------------------------------------------------------------------------------#
#
# amd comgr
#
# ----------------------------------------------------------------------------------------#

find_package(
    amd_comgr
    REQUIRED
    CONFIG
    HINTS
    ${rocm_version_DIR}
    ${ROCM_PATH}
    PATHS
    ${rocm_version_DIR}
    ${ROCM_PATH}
    PATH_SUFFIXES
    lib/cmake/amd_comgr)

target_link_libraries(rocprofiler-sdk-amd-comgr INTERFACE amd_comgr)

# ----------------------------------------------------------------------------------------#
#
# PTL (Parallel Tasking Library)
#
# ----------------------------------------------------------------------------------------#

target_link_libraries(rocprofiler-sdk-ptl INTERFACE PTL::ptl-static)

# ----------------------------------------------------------------------------------------#
#
# libelf
#
# ----------------------------------------------------------------------------------------#

find_package(LibElf QUIET)
if(LibElf_FOUND)
    target_link_libraries(rocprofiler-sdk-elf INTERFACE elf::elf)
else()
    find_package(libelf REQUIRED)
    target_link_libraries(rocprofiler-sdk-elf INTERFACE libelf::libelf)
endif()

# ----------------------------------------------------------------------------------------#
#
# libdw
#
# ----------------------------------------------------------------------------------------#

find_package(libdw REQUIRED)
target_link_libraries(rocprofiler-sdk-dw INTERFACE libdw::libdw)

# ----------------------------------------------------------------------------------------#
#
# amd aql
#
# ----------------------------------------------------------------------------------------#

if(NOT ROCPROFILER_BUILD_AQLPROFILE)
    find_library(
        hsa-amd-aqlprofile64_library
        NAMES hsa-amd-aqlprofile64 hsa-amd-aqlprofile REQUIRED
        HINTS ${rocm_version_DIR} ${ROCM_PATH}
        PATHS ${rocm_version_DIR} ${ROCM_PATH})

    target_compile_definitions(rocprofiler-sdk-aqlprofile-external
                               INTERFACE ROCPROFILER_EXTERNAL_AQLPROFILE=1)
    target_link_libraries(rocprofiler-sdk-aqlprofile-external
                          INTERFACE ${hsa-amd-aqlprofile64_library})
endif()

# ----------------------------------------------------------------------------------------#
#
# HSAKMT
#
# ----------------------------------------------------------------------------------------#

find_package(
    hsakmt
    REQUIRED
    CONFIG
    HINTS
    ${rocm_version_DIR}
    ${ROCM_PATH}
    PATHS
    ${rocm_version_DIR}
    ${ROCM_PATH}
    PATH_SUFFIXES
    lib/cmake/hsakmt)

target_link_libraries(rocprofiler-sdk-hsakmt INTERFACE hsakmt::hsakmt)
rocprofiler_config_nolink_target(rocprofiler-sdk-hsakmt-nolink hsakmt::hsakmt)

# ----------------------------------------------------------------------------------------#
#
# drm
#
# ----------------------------------------------------------------------------------------#

# libdrm/libdrm_amdgpu talk to the /dev/dri render nodes and are Linux-only.
# On native Windows there is nothing to find, so the DRM interface target stays
# empty and the code paths that used it are compiled out via
# ROCM_WINDOWS_HAS_LIBDRM=0 (see shared/amdgpu-windows-interop).
if(WIN32)
    message(
        STATUS
            "rocprofiler-sdk: libdrm is unavailable on Windows; "
            "rocprofiler-sdk-drm stays an empty interface (ROCM_WINDOWS_HAS_LIBDRM=0)")
    set(rocprofiler_sdk_have_libdrm OFF)
else()
    set(rocprofiler_sdk_have_libdrm ON)
endif()

find_package(PkgConfig)

if(NOT rocprofiler_sdk_have_libdrm)
    # Nothing to do: rocprofiler-sdk-drm was created as an empty INTERFACE
    # target by rocprofiler_interfaces.cmake.
elseif(PkgConfig_FOUND)
    pkg_check_modules(DRM REQUIRED IMPORTED_TARGET libdrm)
    pkg_check_modules(DRM_AMDGPU REQUIRED IMPORTED_TARGET libdrm_amdgpu)

    target_include_directories(rocprofiler-sdk-drm SYSTEM
                               INTERFACE ${DRM_INCLUDE_DIRS} ${DRM_AMDGPU_INCLUDE_DIRS})
    target_link_libraries(rocprofiler-sdk-drm INTERFACE PkgConfig::DRM
                                                        PkgConfig::DRM_AMDGPU)
else()
    find_path(
        drm_INCLUDE_DIR
        NAMES drm.h
        HINTS ${rocm_version_DIR} ${ROCM_PATH} /opt/amdgpu
        PATHS ${rocm_version_DIR} ${ROCM_PATH} /opt/amdgpu
        PATH_SUFFIXES include/drm include/libdrm include REQUIRED)

    find_path(
        xf86drm_INCLUDE_DIR
        NAMES xf86drm.h
        HINTS ${rocm_version_DIR} ${ROCM_PATH} /opt/amdgpu
        PATHS ${rocm_version_DIR} ${ROCM_PATH} /opt/amdgpu
        PATH_SUFFIXES include/drm include/libdrm include REQUIRED)

    find_library(
        drm_LIBRARY
        NAMES drm
        HINTS ${rocm_version_DIR} ${ROCM_PATH} /opt/amdgpu
        PATHS ${rocm_version_DIR} ${ROCM_PATH} /opt/amdgpu
        PATH_SUFFIXES ${CMAKE_SYSTEM_PROCESSOR}-linux-gnu REQUIRED)

    find_library(
        drm_amdgpu_LIBRARY
        NAMES drm_amdgpu
        HINTS ${rocm_version_DIR} ${ROCM_PATH} /opt/amdgpu
        PATHS ${rocm_version_DIR} ${ROCM_PATH} /opt/amdgpu
        PATH_SUFFIXES ${CMAKE_SYSTEM_PROCESSOR}-linux-gnu REQUIRED)

    target_include_directories(rocprofiler-sdk-drm SYSTEM
                               INTERFACE ${drm_INCLUDE_DIR} ${xf86drm_INCLUDE_DIR})
    target_link_libraries(rocprofiler-sdk-drm INTERFACE ${drm_LIBRARY}
                                                        ${drm_amdgpu_LIBRARY})
endif()

# ----------------------------------------------------------------------------------------#
#
# ELFIO library
#
# ----------------------------------------------------------------------------------------#

# get_target_property(ELFIO_INCLUDE_DIR elfio::elfio INTERFACE_INCLUDE_DIRECTORIES)
# target_include_directories(rocprofiler-sdk-elfio SYSTEM INTERFACE ${ELFIO_INCLUDE_DIR})
target_link_libraries(rocprofiler-sdk-elfio INTERFACE elfio::elfio)

# ----------------------------------------------------------------------------------------#
#
# OTF2
#
# ----------------------------------------------------------------------------------------#

target_link_libraries(rocprofiler-sdk-otf2 INTERFACE otf2::otf2)

# ----------------------------------------------------------------------------------------#
#
# RCCL
#
# ----------------------------------------------------------------------------------------#

find_package(
    rccl
    CONFIG
    HINTS
    ${rocm_version_DIR}
    ${ROCM_PATH}
    PATHS
    ${rocm_version_DIR}
    ${ROCM_PATH}
    PATH_SUFFIXES
    lib/cmake/rccl)

if(NOT ROCPROFILER_INTERNAL_RCCL_API_TRACE
   AND rccl_FOUND
   AND rccl_INCLUDE_DIR
   AND EXISTS "${rccl_INCLUDE_DIR}/rccl/amd_detail/api_trace.h")
    set(rccl_API_TRACE_FOUND ON)
    rocprofiler_config_nolink_target(rocprofiler-sdk-rccl-nolink rccl::rccl)
else()
    set(rccl_API_TRACE_FOUND OFF)
    target_compile_definitions(rocprofiler-sdk-rccl-nolink
                               INTERFACE ROCPROFILER_SDK_USE_SYSTEM_RCCL=0)

endif()

# ----------------------------------------------------------------------------------------#
#
# ROCDecode
#
# ----------------------------------------------------------------------------------------#

find_package(rocdecode)

if(rocdecode_FOUND
   AND rocdecode_INCLUDE_DIR
   AND EXISTS "${rocdecode_INCLUDE_DIR}/rocdecode/amd_detail/rocdecode_api_trace.h")
    rocprofiler_config_nolink_target(
        rocprofiler-sdk-rocdecode-nolink rocdecode::rocdecode INTERFACE
        ROCPROFILER_SDK_USE_SYSTEM_ROCDECODE=1)
else()
    target_compile_definitions(rocprofiler-sdk-rocdecode-nolink
                               INTERFACE ROCPROFILER_SDK_USE_SYSTEM_ROCDECODE=0)

endif()

# ----------------------------------------------------------------------------------------#
#
# rocJPEG
#
# ----------------------------------------------------------------------------------------#

find_package(rocjpeg)

if(rocjpeg_FOUND
   AND rocjpeg_INCLUDE_DIR
   AND EXISTS "${rocjpeg_INCLUDE_DIR}/rocjpeg/amd_detail/rocjpeg_api_trace.h")
    rocprofiler_config_nolink_target(rocprofiler-sdk-rocjpeg-nolink rocjpeg::rocjpeg
                                     INTERFACE ROCPROFILER_SDK_USE_SYSTEM_ROCJPEG=1)
else()
    target_compile_definitions(rocprofiler-sdk-rocjpeg-nolink
                               INTERFACE ROCPROFILER_SDK_USE_SYSTEM_ROCJPEG=0)

endif()

# ----------------------------------------------------------------------------------------#
#
# rocSHMEM
#
# ----------------------------------------------------------------------------------------#

# rocSHMEM's installed config references MPI::MPI_CXX and
# rocprofiler-register::rocprofiler-register in roc::rocshmem's link interface, so both
# must be located first or find_package(rocshmem) will fail to define the imported target.
find_package(MPI COMPONENTS CXX)
find_package(rocprofiler-register CONFIG HINTS ${rocm_version_DIR} ${ROCM_PATH} PATHS
             ${rocm_version_DIR} ${ROCM_PATH})

if(MPI_CXX_FOUND AND rocprofiler-register_FOUND)
    find_package(rocshmem CONFIG HINTS ${rocm_version_DIR} ${ROCM_PATH} PATHS
                 ${rocm_version_DIR} ${ROCM_PATH})
endif()

if(rocshmem_FOUND
   AND TARGET roc::rocshmem
   AND rocshmem_INCLUDE_DIR
   AND EXISTS "${rocshmem_INCLUDE_DIR}/rocshmem/api_trace.h")
    target_include_directories(rocprofiler-sdk-rocshmem-nolink SYSTEM
                               INTERFACE ${rocshmem_INCLUDE_DIR})

    target_compile_definitions(rocprofiler-sdk-rocshmem-nolink
                               INTERFACE ROCPROFILER_SDK_USE_SYSTEM_ROCSHMEM=1)
else()
    target_compile_definitions(rocprofiler-sdk-rocshmem-nolink
                               INTERFACE ROCPROFILER_SDK_USE_SYSTEM_ROCSHMEM=0)
endif()

# ----------------------------------------------------------------------------------------#
#
# hipFILE
#
# ----------------------------------------------------------------------------------------#

find_package(hipfile QUIET CONFIG HINTS ${ROCM_PATH} PATHS ${ROCM_PATH}
             ${ROCPROFILER_DEFAULT_ROCM_PATH})

if(TARGET hip::hipfile)
    rocprofiler_config_nolink_target(rocprofiler-sdk-hipfile-nolink hip::hipfile)
    # hipFILE currently exports cxx_std_20, but rocprofiler-sdk is built as C++17. Keep
    # the header/include propagation without raising SDK targets to C++20.
    set_property(TARGET rocprofiler-sdk-hipfile-nolink
                 PROPERTY INTERFACE_COMPILE_FEATURES)
    target_compile_definitions(rocprofiler-sdk-hipfile-nolink
                               INTERFACE ROCPROFILER_SDK_USE_SYSTEM_HIPFILE=1)
else()
    target_compile_definitions(rocprofiler-sdk-hipfile-nolink
                               INTERFACE ROCPROFILER_SDK_USE_SYSTEM_HIPFILE=0)

endif()
