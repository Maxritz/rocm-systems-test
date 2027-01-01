#
#
if(WIN32)
    # These translation units include the Linux KFD UAPI headers
    # (details/kfd_ioctl.h) and issue AMDKFD_IOC_* ioctls on /dev/kfd, which do
    # not exist on native Windows. Agent discovery on Windows is provided by
    # platform/windows (D3DKMT, optionally WKMI). Compiling this directory on
    # Windows is expected to fail until a D3DKMT/AQL substitute implements the
    # same surface -- see shared/amdgpu-windows-interop/WINDOWS_PORTING.md.
    message(
        WARNING
            "rocprofiler-sdk: kfd/ requires Linux KFD ioctls and is not buildable on "
            "native Windows yet (see WINDOWS_PORTING.md, 'rocprofiler-sdk - partial')")
endif()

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

if(ROCPROFILER_BUILD_TESTS)
    add_subdirectory(tests)
endif()
