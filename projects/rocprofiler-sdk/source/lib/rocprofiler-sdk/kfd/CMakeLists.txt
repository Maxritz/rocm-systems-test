#
#
if(WIN32)
    # Native Windows has no /dev/kfd and no AMDKFD_IOC_* ioctls: the Linux
    # translation units below include the KFD UAPI headers (details/kfd_ioctl.h,
    # kfd_dlog_uapi.h) and issue KFD ioctls, which do not exist on native
    # Windows. The D3DKMT/AQL substitute (kfd_windows.cpp) satisfies the same
    # internal rocprofiler::kfd:: API on the WDDM stack: agent topology comes
    # from platform/windows (D3DKMT), and every KFD-only facility (event
    # tracing, dispatch-log, device memory, AQL/SDMA queues, signal-less
    # doorbells) reports itself unavailable through the capability layer.
    # See shared/amdgpu-windows-interop/WINDOWS_PORTING.md.
    message(
        STATUS
            "rocprofiler-sdk: kfd/ builds the native Windows D3DKMT backend "
            "(kfd_windows.cpp); KFD event tracing and dispatch-log are unavailable "
            "on Windows (see WINDOWS_PORTING.md)")
    set(ROCPROFILER_LIB_KFD_EVENT_SOURCES
        doorbell_map.cpp
        kfd_correlation.cpp
        kfd_windows.cpp)
else()
    set(ROCPROFILER_LIB_KFD_EVENT_SOURCES
        abi.cpp
        dlog_abi.cpp
        kfd.cpp
        doorbell_map.cpp
        kfd_correlation.cpp
        kfd_profiler.cpp
        kfd_reader.cpp
        signal_less.cpp
        resource.cpp)
endif()

set(ROCPROFILER_LIB_KFD_EVENT_HEADERS
    capabilities.hpp
    defines.hpp
    resource.hpp
    kfd.hpp
    utils.hpp
    kfd_dlog_uapi.h
    dlog_drain.hpp
    record_pipe.hpp
    stream_geometry.hpp
    correlation_types.hpp
    doorbell_map.hpp
    env_parse.hpp
    kfd_correlation.hpp
    poll_reader.hpp
    kfd_profiler.hpp
    kfd_reader.hpp
    dispatch_hub.hpp
    owner_registry.hpp
    complete_signal_less_dispatch.hpp
    signal_less.hpp
    signal_less_gate.hpp)

target_sources(
    rocprofiler-sdk-object-library PRIVATE ${ROCPROFILER_LIB_KFD_EVENT_SOURCES}
                                           ${ROCPROFILER_LIB_KFD_EVENT_HEADERS})

if(ROCPROFILER_BUILD_TESTS AND NOT WIN32)
    # The kfd event parser test exercises the Linux UAPI event ABI
    # (kfd.def.cpp + utils.hpp); there is no equivalent parser on Windows.
    add_subdirectory(tests)
endif()
