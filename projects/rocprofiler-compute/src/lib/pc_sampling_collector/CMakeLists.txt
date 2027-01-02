## Copyright (c) Advanced Micro Devices, Inc.
## SPDX-License-Identifier:  MIT
set(target pc-sampling-collector)

if(WIN32)
    # The Linux collector parses ELF code objects with libdw and samples via
    # perf_event_open; neither exists on native Windows. The Windows stub
    # provides the same pc_sampling_collector_t interface inertly, so the
    # rocprofiler-compute-tool links and PC sampling mode degrades to no data.
    # The PUBLIC include directory is unchanged so consumers (the tool's
    # pc_sampling_feature) keep resolving pc_sampling_collector.h.
    add_library(
        ${target}
        STATIC
        pc_sampling_collector.h
        windows_stub.cpp
    )

    # Mirror the Linux link set (minus libdw/amd_comgr, which the stub does not
    # use) so consumers keep the same usage requirements -- the tool's
    # pc_sampling_feature pulls pc_sampling_collector.h, which includes
    # nlohmann/json.hpp.
    target_link_libraries(
        ${target}
        PUBLIC
            rocprofiler-sdk::rocprofiler-sdk
            gsl_assert
            synchronized
            nlohmann_json
    )
else()
    add_library(
        ${target}
        STATIC
        pc_sampling_collector.h
        pc_sampling_collector.cpp
        sdk_wrapper.h
        sdk_wrapper.cpp
        filesystem_wrapper.h
        filesystem_wrapper.cpp
        code_object_translator.h
        code_object_translator.cpp
        code_object_writer.h
        code_object_writer.cpp
        source_snapshotter.h
        source_snapshotter.cpp
    )

    target_link_libraries(
        ${target}
        PUBLIC
            rocprofiler-sdk::rocprofiler-sdk
            gsl_assert
            synchronized
            libdw::libdw
            amd_comgr
            nlohmann_json
    )
endif()

target_include_directories(${target} PUBLIC .)

if(ENABLE_TESTS AND NOT WIN32)
    # The PC-sampling tests exercise the ELF code-object translator; there is
    # no equivalent on Windows.
    add_subdirectory(tests)
endif()
