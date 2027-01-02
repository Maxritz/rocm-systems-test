// Copyright (c) Advanced Micro Devices, Inc.
// SPDX-License-Identifier:  MIT
//
// Native Windows stub for the PC-sampling collector.
//
// The Linux pc-sampling collector parses ELF code objects with libdw and
// samples via perf_event_open; neither exists on the native Windows WDDM
// stack. This translation unit provides the same pc_sampling_collector_t
// interface so the rocprofiler-compute-tool links and runs on Windows, with
// an inert collector: PC sampling mode is accepted but reports no data, and
// the tool degrades to counter/dispatch collection.

#ifdef _WIN32

#include "pc_sampling_collector.h"

#include <iostream>

namespace rocprofiler_compute_tool
{
namespace
{
class pc_sampling_collector_unsupported_t : public pc_sampling_collector_t
{
public:
    void on_code_object_load(
        const rocprofiler_callback_tracing_code_object_load_data_t& /*info*/) override
    {
    }

    void finalize(
        code_object_writer_t&                             /*writer*/,
        const std::set<std::pair<uint64_t, std::string>>& /*dispatched_symbols*/) override
    {
    }

    const std::set<std::filesystem::path>& get_source_paths() const override
    {
        static const std::set<std::filesystem::path> _empty{};
        return _empty;
    }
};

void
warn_once()
{
    static bool _warned = false;
    if(_warned) return;
    _warned = true;
    std::cerr << "[rocprofiler-compute] PC sampling is unavailable on native Windows "
                 "(perf_event_open and ELF code-object tooling are Linux-only); "
                 "PC sampling mode will not produce data."
              << std::endl;
}
}  // namespace

pc_sampling_collector_t::ptr
pc_sampling_collector_t::create()
{
    warn_once();
    return std::make_shared<pc_sampling_collector_unsupported_t>();
}

}  // namespace rocprofiler_compute_tool

#endif  // _WIN32
