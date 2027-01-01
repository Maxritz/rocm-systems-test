# Native Windows D3DKMT agent enumeration and optional wkmi topology support.

# wkmi is an AMD-private, prebuilt dependency. Do not enable it merely because
# a header or a DVC pointer is present: the binary must also have an ABI that
# matches the loader translation unit below. The safe default is the D3DKMT-only
# enumerator, which does not require wkmi or the Windows Driver Kit.
option(ROCPROFILER_WINDOWS_USE_WKMI
       "Use a prebuilt wkmi library for detailed Windows GPU topology" OFF)
option(ROCPROFILER_WINDOWS_REQUIRE_WKMI
       "Fail configuration when requested wkmi assets are missing" OFF)
option(ROCPROFILER_WINDOWS_WKMI_ABI_VALIDATED
       "Confirm that wkmi.lib and wkmi_dxcore_loader.cpp use the same private ABI" OFF)

# This directory is seven levels below the super-repository root. The binary
# files in this tree are DVC pointers until the assets are pulled.
get_filename_component(_ROCPROFILER_REPO_ROOT
                       "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../../.." ABSOLUTE)
set(ROCPROFILER_WKMI_ROOT
    "${_ROCPROFILER_REPO_ROOT}/shared/amdgpu-windows-interop/wkmi"
    CACHE PATH "Directory containing wkmi.h and win/lib/wkmi.lib")
set(WKMI_PREBUILT_LIB
    ""
    CACHE FILEPATH "Explicit path to the wkmi.lib matching ROCPROFILER_WKMI_ROOT/wkmi.h")

add_library(rocprofiler-sdk-wkmi INTERFACE)
add_library(rocprofiler-sdk::rocprofiler-sdk-wkmi ALIAS rocprofiler-sdk-wkmi)
target_include_directories(rocprofiler-sdk-wkmi
                           INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}"
                                     "${CMAKE_CURRENT_SOURCE_DIR}/external/d3dkmt")

set(_rocprofiler_wkmi_header "${ROCPROFILER_WKMI_ROOT}/wkmi.h")
set(_rocprofiler_wkmi_lib "")
if(WKMI_PREBUILT_LIB)
    set(_rocprofiler_wkmi_lib "${WKMI_PREBUILT_LIB}")
elseif(EXISTS "${ROCPROFILER_WKMI_ROOT}/win/lib/wkmi.lib")
    set(_rocprofiler_wkmi_lib "${ROCPROFILER_WKMI_ROOT}/win/lib/wkmi.lib")
endif()

set(_rocprofiler_have_wkmi OFF)
if(_rocprofiler_wkmi_lib AND EXISTS "${_rocprofiler_wkmi_lib}"
   AND EXISTS "${_rocprofiler_wkmi_header}")
    set(_rocprofiler_have_wkmi ON)
endif()

set(_rocprofiler_wkmi_loader OFF)
if(ROCPROFILER_WINDOWS_USE_WKMI)
    if(NOT ROCPROFILER_WINDOWS_WKMI_ABI_VALIDATED)
        if(ROCPROFILER_WINDOWS_REQUIRE_WKMI)
            message(
                FATAL_ERROR
                    "wkmi was requested, but its private DxcoreLoader ABI has not been validated. "
                    "Set ROCPROFILER_WINDOWS_WKMI_ABI_VALIDATED=ON only after checking the "
                    "wkmi.lib symbols/layout with the matching ROCR loader; otherwise build "
                    "with ROCPROFILER_WINDOWS_USE_WKMI=OFF.")
        endif()
        message(
            WARNING
                "rocprofiler-sdk: wkmi was requested but its private loader ABI is not validated; "
                "building the D3DKMT-only fallback. Set "
                "ROCPROFILER_WINDOWS_WKMI_ABI_VALIDATED=ON only for a matching wkmi.lib/loader pair.")
    elseif(NOT _rocprofiler_have_wkmi)
        if(ROCPROFILER_WINDOWS_REQUIRE_WKMI)
            message(
                FATAL_ERROR
                    "ROCPROFILER_WINDOWS_REQUIRE_WKMI=ON but wkmi assets are unavailable. "
                    "Provide wkmi.h and win/lib/wkmi.lib under ROCPROFILER_WKMI_ROOT, or set "
                    "WKMI_PREBUILT_LIB to the actual library. DVC pointer files are not binaries.")
        endif()
        message(
            WARNING
                "rocprofiler-sdk: wkmi assets are missing; building D3DKMT-only enumeration. "
                "Expected: ${_rocprofiler_wkmi_header} and "
                "${ROCPROFILER_WKMI_ROOT}/win/lib/wkmi.lib")
    else()
        message(STATUS "rocprofiler-sdk: using validated wkmi from ${ROCPROFILER_WKMI_ROOT}")
        target_include_directories(rocprofiler-sdk-wkmi INTERFACE "${ROCPROFILER_WKMI_ROOT}")
        target_link_libraries(rocprofiler-sdk-wkmi INTERFACE "${_rocprofiler_wkmi_lib}")
        target_compile_definitions(rocprofiler-sdk-wkmi
                                   INTERFACE ROCPROFILER_WINDOWS_USE_WKMI=1)
        set(_rocprofiler_wkmi_loader ON)
    endif()
endif()

if(NOT _rocprofiler_wkmi_loader)
    target_compile_definitions(rocprofiler-sdk-wkmi
                               INTERFACE ROCPROFILER_WINDOWS_USE_WKMI=0)
endif()

set(ROCPROFILER_PLATFORM_WINDOWS_HEADERS
    agent.hpp d3dkmt_loader.hpp wkmi_bridge.hpp wkmi_topology.hpp)
set(ROCPROFILER_PLATFORM_WINDOWS_SOURCES
    agent.cpp d3dkmt_loader.cpp wkmi_bridge.cpp wkmi_topology.cpp)
if(_rocprofiler_wkmi_loader)
    list(APPEND ROCPROFILER_PLATFORM_WINDOWS_SOURCES wkmi_dxcore_loader.cpp)
endif()

target_sources(rocprofiler-sdk-object-library PRIVATE
               ${ROCPROFILER_PLATFORM_WINDOWS_SOURCES} ${ROCPROFILER_PLATFORM_WINDOWS_HEADERS})
target_link_libraries(rocprofiler-sdk-object-library
                      PRIVATE rocprofiler-sdk::rocprofiler-sdk-wkmi)

if(ROCPROFILER_BUILD_TESTS)
    add_subdirectory(tests)
endif()
