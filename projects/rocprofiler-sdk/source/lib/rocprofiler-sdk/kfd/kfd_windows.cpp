// MIT License
//
// Copyright (c) 2026 Advanced Micro Devices, Inc. All rights reserved.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.

// Native Windows KFD backend: the D3DKMT/AQL substitute promised by
// shared/amdgpu-windows-interop/WINDOWS_PORTING.md.
//
// Native Windows has no /dev/kfd and no AMDKFD_IOC_* ioctls: GPU work is
// scheduled through D3DKMT on the WDDM driver stack. This translation unit
// satisfies the entire internal rocprofiler::kfd:: API so that rocprofiler-sdk
// links on Windows, with honest semantics for every facility the Linux backend
// provides through the kernel:
//
//  * Agent topology is discovered by the D3DKMT backend
//    (rocprofiler::platform::windows::enumerate()); the KFD memory pool attaches
//    to the D3DKMT-discovered agent it is given.
//  * KFD SVM event tracing has no WDDM equivalent: init() reports the service
//    as unavailable (ROCPROFILER_STATUS_ERROR_NOT_AVAILABLE) through the same
//    agent::kfd_device_available() probe that degrades the WSL2 path, instead
//    of aborting.
//  * The dispatch-log reader/profiler is inert: WDDM exposes no dispatch-log,
//    so discovery finds no GPUs and every availability query reports false.
//    Kernel dispatches fall back to HSA timestamps, exactly as documented.
//  * Memory pools are host-memory only; device allocations fail cleanly with
//    a logged reason rather than fabricating GPU-mapped memory.
//  * AQL/copy queues exist for API compatibility; submit()/copy() report
//    failure because there is no AQL packet submission or SDMA on WDDM.
//  * The signal-less doorbell layer is compiled in for link compatibility but
//    gated off process-wide (signal_less_feature_enabled() == false): it
//    requires hardware doorbells and a dispatch-log reader, neither of which
//    exists on Windows.

#ifdef _WIN32

#include "lib/common/logging.hpp"
#include "lib/common/static_object.hpp"
#include "lib/rocprofiler-sdk/agent.hpp"
#include "lib/rocprofiler-sdk/kfd/kfd.hpp"
#include "lib/rocprofiler-sdk/kfd/kfd_profiler.hpp"
#include "lib/rocprofiler-sdk/kfd/kfd_reader.hpp"
#include "lib/rocprofiler-sdk/kfd/resource.hpp"
#include "lib/rocprofiler-sdk/kfd/signal_less.hpp"
#include "lib/rocprofiler-sdk/kfd/signal_less_gate.hpp"
#include "lib/rocprofiler-sdk/platform/windows/agent.hpp"

#include <rocprofiler-sdk/agent.h>
#include <rocprofiler-sdk/kfd/kfd_id.h>

#include <fmt/format.h>

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <mutex>
#include <unordered_set>
#include <utility>
#include <vector>

namespace rocprofiler
{
namespace kfd
{
namespace
{
// Native Windows has no KFD device node. The constant exists so the init()
// diagnostic can name what is absent, mirroring the Linux KFD_DEVICE_PATH.
constexpr const char* KFD_DEVICE_PATH = "<none: native Windows has no /dev/kfd>";

// ---------------------------------------------------------------------------//
// KFD event ABI name tables
//
// The Linux backend derives these from the KFD UAPI headers via the
// SPECIALIZE_KFD_KIND_NAME specializations in kfd.def.cpp. The tables below
// carry the same operation ids and names from the public, portable
// rocprofiler-sdk/kfd/kfd_id.h enums, so name_by_id()/get_ids() return
// identical values on Windows without any UAPI dependency.
// ---------------------------------------------------------------------------//
struct kfd_op_name_t
{
    uint32_t id{};
    const char* name{};
};

struct kfd_kind_table_t
{
    uint32_t              kind{};
    const kfd_op_name_t* ops{};
    size_t                count{};
};

#define KFD_OP(IDEN) \
    { static_cast<uint32_t>(IDEN), #IDEN }

const kfd_op_name_t kfd_ops_event_page_migrate[] = {
    KFD_OP(ROCPROFILER_KFD_EVENT_PAGE_MIGRATE_PREFETCH),
    KFD_OP(ROCPROFILER_KFD_EVENT_PAGE_MIGRATE_PAGEFAULT_GPU),
    KFD_OP(ROCPROFILER_KFD_EVENT_PAGE_MIGRATE_PAGEFAULT_CPU),
    KFD_OP(ROCPROFILER_KFD_EVENT_PAGE_MIGRATE_TTM_EVICTION),
    KFD_OP(ROCPROFILER_KFD_EVENT_PAGE_MIGRATE_END),
};
const kfd_op_name_t kfd_ops_event_page_fault[] = {
    KFD_OP(ROCPROFILER_KFD_EVENT_PAGE_FAULT_START),
    KFD_OP(ROCPROFILER_KFD_EVENT_PAGE_FAULT_START_READ_FAULT),
    KFD_OP(ROCPROFILER_KFD_EVENT_PAGE_FAULT_START_WRITE_FAULT),
    KFD_OP(ROCPROFILER_KFD_EVENT_PAGE_FAULT_END_PAGE_MIGRATED),
    KFD_OP(ROCPROFILER_KFD_EVENT_PAGE_FAULT_END_PAGE_UPDATED),
};
const kfd_op_name_t kfd_ops_event_queue[] = {
    KFD_OP(ROCPROFILER_KFD_EVENT_QUEUE_EVICT_SVM),
    KFD_OP(ROCPROFILER_KFD_EVENT_QUEUE_EVICT_USERPTR),
    KFD_OP(ROCPROFILER_KFD_EVENT_QUEUE_EVICT_TTM),
    KFD_OP(ROCPROFILER_KFD_EVENT_QUEUE_EVICT_SUSPEND),
    KFD_OP(ROCPROFILER_KFD_EVENT_QUEUE_EVICT_CRIU_CHECKPOINT),
    KFD_OP(ROCPROFILER_KFD_EVENT_QUEUE_EVICT_CRIU_RESTORE),
    KFD_OP(ROCPROFILER_KFD_EVENT_QUEUE_RESTORE_RESCHEDULED),
    KFD_OP(ROCPROFILER_KFD_EVENT_QUEUE_RESTORE),
};
const kfd_op_name_t kfd_ops_event_unmap_from_gpu[] = {
    KFD_OP(ROCPROFILER_KFD_EVENT_UNMAP_FROM_GPU_MMU_NOTIFY),
    KFD_OP(ROCPROFILER_KFD_EVENT_UNMAP_FROM_GPU_MMU_NOTIFY_MIGRATE),
    KFD_OP(ROCPROFILER_KFD_EVENT_UNMAP_FROM_GPU_UNMAP_FROM_CPU),
};
const kfd_op_name_t kfd_ops_event_dropped_events[] = {
    KFD_OP(ROCPROFILER_KFD_EVENT_DROPPED_EVENTS),
};
const kfd_op_name_t kfd_ops_page_migrate[] = {
    KFD_OP(ROCPROFILER_KFD_PAGE_MIGRATE_PREFETCH),
    KFD_OP(ROCPROFILER_KFD_PAGE_MIGRATE_PAGEFAULT_GPU),
    KFD_OP(ROCPROFILER_KFD_PAGE_MIGRATE_PAGEFAULT_CPU),
    KFD_OP(ROCPROFILER_KFD_PAGE_MIGRATE_TTM_EVICTION),
};
const kfd_op_name_t kfd_ops_page_fault[] = {
    KFD_OP(ROCPROFILER_KFD_PAGE_FAULT_READ_FAULT_MIGRATED),
    KFD_OP(ROCPROFILER_KFD_PAGE_FAULT_READ_FAULT_UPDATED),
    KFD_OP(ROCPROFILER_KFD_PAGE_FAULT_WRITE_FAULT_MIGRATED),
    KFD_OP(ROCPROFILER_KFD_PAGE_FAULT_WRITE_FAULT_UPDATED),
};
const kfd_op_name_t kfd_ops_queue[] = {
    KFD_OP(ROCPROFILER_KFD_QUEUE_EVICT_SVM),
    KFD_OP(ROCPROFILER_KFD_QUEUE_EVICT_USERPTR),
    KFD_OP(ROCPROFILER_KFD_QUEUE_EVICT_TTM),
    KFD_OP(ROCPROFILER_KFD_QUEUE_EVICT_SUSPEND),
    KFD_OP(ROCPROFILER_KFD_QUEUE_EVICT_CRIU_CHECKPOINT),
    KFD_OP(ROCPROFILER_KFD_QUEUE_EVICT_CRIU_RESTORE),
};

#undef KFD_OP

const kfd_kind_table_t kfd_kind_tables[] = {
    {ROCPROFILER_BUFFER_TRACING_KFD_EVENT_PAGE_MIGRATE, kfd_ops_event_page_migrate,
     sizeof(kfd_ops_event_page_migrate) / sizeof(kfd_ops_event_page_migrate[0])},
    {ROCPROFILER_BUFFER_TRACING_KFD_EVENT_PAGE_FAULT, kfd_ops_event_page_fault,
     sizeof(kfd_ops_event_page_fault) / sizeof(kfd_ops_event_page_fault[0])},
    {ROCPROFILER_BUFFER_TRACING_KFD_EVENT_QUEUE, kfd_ops_event_queue,
     sizeof(kfd_ops_event_queue) / sizeof(kfd_ops_event_queue[0])},
    {ROCPROFILER_BUFFER_TRACING_KFD_EVENT_UNMAP_FROM_GPU, kfd_ops_event_unmap_from_gpu,
     sizeof(kfd_ops_event_unmap_from_gpu) / sizeof(kfd_ops_event_unmap_from_gpu[0])},
    {ROCPROFILER_BUFFER_TRACING_KFD_EVENT_DROPPED_EVENTS, kfd_ops_event_dropped_events,
     sizeof(kfd_ops_event_dropped_events) / sizeof(kfd_ops_event_dropped_events[0])},
    {ROCPROFILER_BUFFER_TRACING_KFD_PAGE_MIGRATE, kfd_ops_page_migrate,
     sizeof(kfd_ops_page_migrate) / sizeof(kfd_ops_page_migrate[0])},
    {ROCPROFILER_BUFFER_TRACING_KFD_PAGE_FAULT, kfd_ops_page_fault,
     sizeof(kfd_ops_page_fault) / sizeof(kfd_ops_page_fault[0])},
    {ROCPROFILER_BUFFER_TRACING_KFD_QUEUE, kfd_ops_queue,
     sizeof(kfd_ops_queue) / sizeof(kfd_ops_queue[0])},
};

const kfd_kind_table_t*
find_kind_table(uint32_t kind)
{
    for(const auto& table : kfd_kind_tables)
        if(table.kind == kind) return &table;
    return nullptr;
}

// Frozen HSA signal ABI helpers. The signal value lives in the amd_signal_t
// ABI the GPU would write on Linux; on Windows nothing ever writes it, so
// these are plain interlocked accesses to host memory. Interlocked intrinsics
// are used (instead of __atomic_* builtins) because this TU is MSVC-visible.
void
store_signal_value(amd_signal_t* signal, int64_t value)
{
    InterlockedExchange64(reinterpret_cast<volatile int64_t*>(&signal->value), value);
}

int64_t
load_signal_value(const amd_signal_t* signal)
{
    return InterlockedCompareExchange64(reinterpret_cast<volatile int64_t*>(&signal->value), 0, 0);
}

// ---------------------------------------------------------------------------//
// Signal-less bookkeeping (mirrors signal_less.cpp counters)
// ---------------------------------------------------------------------------//
std::atomic<uint64_t> g_signal_less_counters[static_cast<size_t>(signal_less_counter::kCount)] = {};
std::atomic<uint64_t> g_signal_less_losses{0};

// D3DKMT topology snapshot. The KFD backend's topology source on Windows is
// the D3DKMT agent enumeration; it is established once, best-effort, by
// init_kfd_profiler() and is only used for diagnostics -- WDDM exposes no
// dispatch-log, so no GPU can ever be dispatch-log capable.
struct d3dkmt_topology_t
{
    bool enumerated = false;
    size_t agent_count = 0;
};

d3dkmt_topology_t&
d3dkmt_topology()
{
    static d3dkmt_topology_t _v{};
    return _v;
}

void
note_signal_less_losses()
{
    g_signal_less_losses.fetch_add(1, std::memory_order_relaxed);
}

signal_less_counter_array
snapshot_counters()
{
    auto _out = signal_less_counter_array{};
    for(size_t i = 0; i < static_cast<size_t>(signal_less_counter::kCount); ++i)
        _out[i] = g_signal_less_counters[i].load(std::memory_order_relaxed);
    return _out;
}
}  // namespace

// ---------------------------------------------------------------------------//
// Public kfd:: API (kfd.hpp)
// ---------------------------------------------------------------------------//
rocprofiler_status_t
init()
{
    // Idempotent, mirroring the Linux contract. On native Windows the KFD
    // device probe is fixed-false, so the KFD event-tracing service reports
    // unavailable -- the caller of rocprofiler_configure_buffer_tracing_service
    // gets a clear status instead of a service that can never produce a record.
    static bool                 init_done{false};
    static rocprofiler_status_t retcode{ROCPROFILER_STATUS_ERROR};

    if(!init_done)
    {
        if(!::rocprofiler::agent::kfd_device_available())
        {
            ROCP_WARNING << fmt::format(
                "KFD device {} is not available on native Windows; KFD event tracing is "
                "unavailable for this run",
                KFD_DEVICE_PATH);
            retcode = ROCPROFILER_STATUS_ERROR_NOT_AVAILABLE;
        }
        else
        {
            retcode = ROCPROFILER_STATUS_SUCCESS;
        }
        init_done = true;
    }

    return retcode;
}

void
finalize()
{
    // No KFD state exists on Windows: the dispatch-log profiler is inert and
    // there is no event config to reset. Kept as a hook so the Linux/Windows
    // call sites stay identical.
    shutdown_kfd_profiler();
}

const char*
name_by_id(uint32_t kind, uint32_t id)
{
    const auto* table = find_kind_table(kind);
    if(table != nullptr)
    {
        for(size_t i = 0; i < table->count; ++i)
            if(table->ops[i].id == id) return table->ops[i].name;
    }
    ROCP_CI_LOG(WARNING) << fmt::format("KFD events name_by_id: Unknown Kind {} {}", kind, id);
    return "KFD events: Unknown Kind";
}

std::vector<uint32_t>
get_ids(uint32_t kind)
{
    auto _data = std::vector<uint32_t>{};
    const auto* table = find_kind_table(kind);
    if(table != nullptr)
    {
        _data.reserve(table->count);
        for(size_t i = 0; i < table->count; ++i) _data.push_back(table->ops[i].id);
    }
    else
    {
        ROCP_CI_LOG(WARNING) << fmt::format("KFD events get_ids: Unknown Kind {}", kind);
    }
    return _data;
}

// ---------------------------------------------------------------------------//
// Direct KFD resources (resource.hpp)
// ---------------------------------------------------------------------------//
struct kfd_memory_pool_t::impl
{
    uint32_t gpu_id              = 0;
    uint32_t gfx_target_version  = 0;  // D3DKMT exposes no gfx target: unknown
    std::mutex allocation_mu{};
    std::vector<void*> allocations{};
};

std::shared_ptr<kfd_memory_pool_t>
kfd_memory_pool_t::create(const rocprofiler_agent_t& agent)
{
    // The agent is a D3DKMT-discovered GPU (platform/windows enumeration).
    // KFD-only metadata (CWSR sizes, CU/wave counts, the /dev/kfd fd) has no
    // WDDM equivalent and is reported as zero / -1.
    auto _impl = std::make_unique<impl>();
    _impl->gpu_id = static_cast<uint32_t>(agent.gpu_id != 0 ? agent.gpu_id : agent.device_id);
    return std::shared_ptr<kfd_memory_pool_t>(new kfd_memory_pool_t(std::move(_impl)));
}

kfd_memory_pool_t::~kfd_memory_pool_t() = default;

kfd_memory_pool_t::kfd_memory_pool_t(std::unique_ptr<impl> state)
    : _impl(std::move(state))
{}

void*
kfd_memory_pool_t::allocate(size_t size, kfd_memory_kind_t kind, size_t /*alignment*/)
{
    if(kind == kfd_memory_kind_t::device)
    {
        // GPU-mapped memory requires /dev/kfd BO allocation; WDDM has no
        // equivalent. Fail cleanly instead of returning memory the GPU cannot
        // address.
        ROCP_WARNING << fmt::format(
            "kfd_memory_pool_t: device allocation of {} bytes is unavailable on native Windows "
            "(no /dev/kfd BO mapping)",
            size);
        return nullptr;
    }

    // Host allocations are backed by the Windows loader; alignment is honored
    // by VirtualAlloc (it is a multiple of the system page size).
    auto _ptr = ::VirtualAlloc(nullptr, size, PAGE_READWRITE, MEM_COMMIT | MEM_RESERVE);
    if(_ptr == nullptr)
    {
        ROCP_ERROR << fmt::format("kfd_memory_pool_t: VirtualAlloc of {} bytes failed", size);
        return nullptr;
    }

    auto _lk = std::lock_guard<std::mutex>{_impl->allocation_mu};
    _impl->allocations.push_back(_ptr);
    return _ptr;
}

void
kfd_memory_pool_t::deallocate(void* ptr)
{
    if(ptr == nullptr) return;
    auto _lk = std::lock_guard<std::mutex>{_impl->allocation_mu};
    auto _it = std::find(_impl->allocations.begin(), _impl->allocations.end(), ptr);
    if(_it == _impl->allocations.end())
    {
        ROCP_WARNING << "kfd_memory_pool_t::deallocate: pointer not owned by this pool";
        return;
    }
    _impl->allocations.erase(_it);
    ::VirtualFree(ptr, 0, MEM_RELEASE);
}

void
kfd_memory_pool_t::retain_until_exit(void* /*ptr*/)
{
    // Process-lifetime retention exists so Linux queue backing stores survive
    // KFD process teardown. There is no /dev/kfd teardown on Windows; the
    // pool's own destructor releases everything.
}

bool
kfd_memory_pool_t::is_device_pointer(const void* /*ptr*/) const
{
    return false;
}

amd_signal_t*
kfd_memory_pool_t::allocate_signal()
{
    // Signals live in a page from the host pool; the frozen HSA signal ABI is
    // honored but no HSA signal API is used.
    auto* _signal = static_cast<amd_signal_t*>(allocate(4096, kfd_memory_kind_t::host, 4096));
    if(_signal == nullptr) return nullptr;
    store_signal_value(_signal, 0);
    return _signal;
}

void
kfd_memory_pool_t::deallocate_signal(amd_signal_t* signal)
{
    deallocate(signal);
}

uint32_t
kfd_memory_pool_t::gpu_id() const
{
    return _impl->gpu_id;
}

uint32_t
kfd_memory_pool_t::gfx_target_version() const
{
    return _impl->gfx_target_version;
}

uint32_t
kfd_memory_pool_t::cwsr_size() const
{
    return 0;
}

uint32_t
kfd_memory_pool_t::ctl_stack_size() const
{
    return 0;
}

uint32_t
kfd_memory_pool_t::num_xcc() const
{
    return 0;
}

uint32_t
kfd_memory_pool_t::debug_memory_size() const
{
    return 0;
}

uint32_t
kfd_memory_pool_t::max_cu_id() const
{
    return 0;
}

uint32_t
kfd_memory_pool_t::max_wave_id() const
{
    return 0;
}

int
kfd_memory_pool_t::kfd_fd() const
{
    return -1;
}

std::unique_ptr<kfd_signal_t>
kfd_signal_t::create(const std::shared_ptr<kfd_memory_pool_t>& memory)
{
    auto* _signal = memory->allocate_signal();
    if(_signal == nullptr) return nullptr;
    return std::unique_ptr<kfd_signal_t>(new kfd_signal_t(memory, _signal));
}

kfd_signal_t::~kfd_signal_t() = default;

kfd_signal_t::kfd_signal_t(std::shared_ptr<kfd_memory_pool_t> memory, amd_signal_t* signal)
    : _memory(std::move(memory))
    , _signal(signal)
{}

hsa_signal_t
kfd_signal_t::handle() const
{
    // Portable construction (no designated initializer): the SDK is C++17 and
    // MSVC does not accept designated initializers before C++20.
    hsa_signal_t _sig{};
    _sig.handle = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(_signal));
    return _sig;
}

void
kfd_signal_t::reset(int64_t value)
{
    store_signal_value(_signal, value);
}

void
kfd_signal_t::wait(bool spin) const
{
    // The GPU never writes the signal on Windows, so this only returns when a
    // host-side reset() completed it. Mirror the Linux poll-with-diagnostics
    // contract so a caller that ignores submit()'s failure is not hung on a
    // spin with no output.
    auto t0 = std::chrono::system_clock::now();
    while(load_signal_value(_signal) == 0)
    {
        if(spin)
            ::Sleep(0);
        else
            ::Sleep(1);

        auto _elapsed = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now() - t0);
        if(_elapsed.count() >= 30)
        {
            ROCP_INFO << "Still waiting in kfd_signal_t::wait (30-second diagnostic): gpu_id="
                      << _memory->gpu_id() << ", signal=" << _signal
                      << ", value=" << load_signal_value(_signal);
            t0 = std::chrono::system_clock::now();
        }
    }
    std::atomic_thread_fence(std::memory_order_acq_rel);
}

struct kfd_aql_queue_t::impl
{
    std::shared_ptr<kfd_memory_pool_t> memory{};
};

std::unique_ptr<kfd_aql_queue_t>
kfd_aql_queue_t::create(std::shared_ptr<kfd_memory_pool_t> memory)
{
    // The queue object exists so API consumers can hold and close it; there is
    // no AQL packet submission on the WDDM stack.
    return std::unique_ptr<kfd_aql_queue_t>(
        new kfd_aql_queue_t(std::make_unique<impl>(impl{std::move(memory)})));
}

kfd_aql_queue_t::~kfd_aql_queue_t() = default;

kfd_aql_queue_t::kfd_aql_queue_t(std::unique_ptr<impl> state)
    : _impl(std::move(state))
{}

bool
kfd_aql_queue_t::submit(const hsa_ext_amd_aql_pm4_packet_t& /*packet*/, hsa_signal_t /*completion*/)
{
    // No AQL dispatch exists on WDDM: report failure so callers fall back to
    // the non-KFD path instead of waiting on a completion that never arrives.
    ROCP_WARNING << "kfd_aql_queue_t::submit: AQL packet submission is unavailable on native "
                 "Windows (no /dev/kfd AQL queues)";
    return false;
}

bool
kfd_aql_queue_t::close()
{
    return true;
}

bool
kfd_copy_queue_t::is_supported(uint32_t /*gfx_target_version*/)
{
    // Direct SDMA copies are a KFD/DRM facility; WDDM has no equivalent.
    return false;
}

std::shared_ptr<kfd_copy_queue_t>
kfd_copy_queue_t::create(const std::shared_ptr<kfd_memory_pool_t>& /*memory*/,
                         size_t /*max_copy_size*/)
{
    ROCP_WARNING << "kfd_copy_queue_t::create: direct copy queues are unavailable on native "
                 "Windows (no KFD SDMA)";
    return nullptr;
}

kfd_copy_queue_t::~kfd_copy_queue_t() = default;

kfd_copy_queue_t::kfd_copy_queue_t(std::unique_ptr<impl> state)
    : _impl(std::move(state))
{}

bool
kfd_copy_queue_t::submit(const hsa_ext_amd_aql_pm4_packet_t& /*packet*/, hsa_signal_t /*completion*/)
{
    return false;
}

bool
kfd_copy_queue_t::copy(void* /*dst*/, const void* /*src*/, size_t /*size*/)
{
    return false;
}

bool
kfd_copy_queue_t::close()
{
    return true;
}

// ---------------------------------------------------------------------------//
// Signal-less layer (signal_less.hpp / signal_less_gate.hpp)
//
// The full in-process machinery (DispatchHub, OwnerRegistry, DoorbellMap) is
// portable and linked here. signal_less_feature_enabled() is false on Windows,
// so the capture/hand-off path is inert: registrations are refused, proven
// payloads are ledger-abandoned, and the close/teardown hooks drain nothing.
// ---------------------------------------------------------------------------//
signal_less_hub_t&
signal_less_hub()
{
    static auto*& _v = common::static_object<signal_less_hub_t>::construct();
    return *_v;
}

OwnerRegistry&
owner_registry()
{
    static auto*& _v = common::static_object<OwnerRegistry>::construct();
    return *_v;
}

void
add_live_queue(uint64_t queue_token, uint32_t gpu_id, std::optional<uint32_t> doorbell_slot)
{
    const auto _result = owner_registry().add_queue(queue_token, gpu_id, doorbell_slot);
    if(_result == OwnerRegistry::add_result::collision && doorbell_slot.has_value())
        poison_slot(gpu_id, *doorbell_slot);
}

void
remove_live_queue(uint64_t queue_token)
{
    owner_registry().remove_queue(queue_token);
}

void
poison_slot(uint32_t gpu_id, uint32_t doorbell_slot)
{
    signal_less_hub().quarantine_slot(gpu_id, doorbell_slot);
    note_signal_less_losses();
}

void
signal_less_disable_permanently()
{
    // Latch the process-wide disable, then drain whatever the hub holds. No
    // lock is held by the caller.
    signal_less_disable_latch().store(true, std::memory_order_release);
    auto _drained = signal_less_hub().drain_for_teardown();
    note_signal_less_losses();
    (void)_drained;
}

uint64_t
close_drain_budget_ns()
{
    // ROCPROFILER_KFD_DISPATCH_LOG_CLOSE_DRAIN_MS, default 250 ms -- the same
    // knob as Linux. It only bounds a hardware drain that never runs here.
    const auto* _env = std::getenv("ROCPROFILER_KFD_DISPATCH_LOG_CLOSE_DRAIN_MS");
    uint64_t _ms = 250;
    if(_env != nullptr)
    {
        const auto _parsed = std::strtoull(_env, nullptr, 10);
        if(_parsed > 0) _ms = _parsed;
    }
    return _ms * 1'000'000ULL;
}

bool
submit_complete_signal_less_dispatch(signal_less_hub_t::proven& /*p*/)
{
    // There is no async task group on the Windows path; callers defer the
    // payload to the teardown thread instead.
    return false;
}

void
finalize_complete_signal_less_dispatch(signal_less_hub_t::proven&& /*p*/)
{
    // Only reachable from the deferred flush, which never accumulates entries
    // while the feature is disabled. The payload is released by the move.
}

void
drain_signal_less_interceptor()
{
    // No HSA interposition layer runs on Windows.
}

void
drain_signal_less_queues_hw(uint64_t /*deadline_ns*/)
{
    // No hardware queues exist on the WDDM stack.
}

uint64_t
join_signal_less_tasks(const uint64_t /*timeout_ns*/)
{
    return 0;
}

void
hand_off_proven(signal_less_hub_t::proven&& p)
{
    // Feature is disabled: the proven completion is abandoned and ledger-marked
    // so the correlation id is never reused, mirroring the Linux loss path.
    signal_less_hub().ledger_abandoned(p.correlation_id);
    note_signal_less_losses();
}

size_t
flush_deferred_completions()
{
    // Nothing is ever deferred while the feature is disabled.
    return 0;
}

uint64_t
peek_active_signal_less_packets()
{
    return signal_less_hub().pending_count();
}

bool
signal_less_feature_enabled()
{
    // Signal-less dispatch tracing requires hardware doorbells and a
    // dispatch-log reader; neither exists on the WDDM stack.
    return false;
}

void
signal_less_prime_env()
{
}

bool
signal_less_id_is_leaked(uint64_t correlation_id)
{
    return signal_less_hub().is_ledgered(correlation_id);
}

void
signal_less_teardown()
{
    auto _drained = signal_less_hub().drain_for_teardown();
    note_signal_less_losses();
    (void)_drained;
}

void
signal_less_fence_completions()
{
    // No in-flight completions exist while the feature is disabled.
}

uint64_t
drain_signal_less_completions(const uint64_t /*timeout_ns*/)
{
    return 0;
}

void
note_signal_less(signal_less_counter which, uint64_t n)
{
    if(!signal_less_feature_enabled()) return;
    g_signal_less_counters[static_cast<size_t>(which)].fetch_add(n, std::memory_order_relaxed);
}

signal_less_counter_array
signal_less_stats()
{
    return snapshot_counters();
}

const char*
signal_less_counter_name(signal_less_counter which)
{
    switch(which)
    {
        case signal_less_counter::entry_registered: return "registered";
        case signal_less_counter::eop_proven: return "eop-proven";
        case signal_less_counter::eop_unmatched: return "eop-unmatched";
        case signal_less_counter::finalizer_emitted: return "emitted";
        case signal_less_counter::finalizer_no_timing: return "no-timing";
        case signal_less_counter::register_refused: return "register-refused";
        case signal_less_counter::cap_evicted: return "cap-evicted";
        case signal_less_counter::kCount: break;
    }
    return "unknown";
}

void
signal_less_abandon_in_child()
{
    // Async-signal-safe: atomic scalar store only, no lock or allocation.
    signal_less_hub().abandon_in_child();
}

bool
signal_less_child_stale()
{
    return false;
}

// ---------------------------------------------------------------------------//
// Dispatch-log reader (kfd_reader.hpp)
//
// The reader thread owns the KFD dispatch-log data ring. WDDM exposes no
// dispatch-log, so the reader never starts: every query reports the reader as
// unavailable and the quiesce wait succeeds immediately (the documented
// "reader never started" case).
// ---------------------------------------------------------------------------//
bool
start_kfd_reader()
{
    return false;
}

void
stop_kfd_reader()
{
}

bool
kfd_reader_state_constructed()
{
    return false;
}

bool
reader_unavailable()
{
    return true;
}

bool
ensure_reader_session(uint32_t /*gpu_id*/)
{
    return false;
}

bool
arm_reader_session_early(uint32_t /*gpu_id*/)
{
    return false;
}

void
nudge_reader()
{
}

bool
wait_for_reader_quiesce(uint64_t /*timeout_ns*/)
{
    // Immediate success when the reader never started.
    return true;
}

// ---------------------------------------------------------------------------//
// Dispatch-log profiler (kfd_profiler.hpp)
//
// Topology discovery is performed against the D3DKMT agent enumeration (the
// Windows topology source); the dispatch-log itself has no WDDM equivalent, so
// every availability query reports false and dispatches fall back to HSA
// timestamps.
// ---------------------------------------------------------------------------//
std::unordered_set<uint32_t>
discover_stream_dispatch_log_gpus(const char* /*nodes_path*/)
{
    return {};
}

std::unordered_set<uint32_t>
discover_dispatch_log_gpus(uint32_t /*profiler_abi_version*/, const char* /*nodes_path*/)
{
    return {};
}

void
init_kfd_profiler()
{
    // Establish the D3DKMT topology snapshot once, best-effort. This is the
    // Windows replacement for the Linux /dev/kfd topology walk: agent
    // discovery runs through D3DKMT, and the dispatch-log capability probe
    // below reports the (absent) dispatch-log support.
    auto& _topology = d3dkmt_topology();
    if(_topology.enumerated) return;
    _topology.enumerated = true;
    try
    {
        const auto _agents = ::rocprofiler::platform::windows::enumerate();
        _topology.agent_count = _agents.size();
        ROCP_INFO << fmt::format(
            "kfd: D3DKMT topology enumerated {} agent(s); dispatch-log is unavailable on "
            "native Windows, kernel dispatches fall back to HSA timestamps",
            _topology.agent_count);
    }
    catch(const std::exception& e)
    {
        ROCP_WARNING << fmt::format("kfd: D3DKMT topology enumeration failed: {}", e.what());
    }
}

void
shutdown_kfd_profiler()
{
    // Nothing is acquired by init_kfd_profiler() beyond a best-effort snapshot.
}

void
disable_kfd_dispatch_log()
{
    // Async-signal-safe: atomic stores only. The dispatch-log is already
    // disabled on Windows; this is a no-op hook for the fork handler.
}

bool
kfd_dispatch_log_available()
{
    return false;
}

bool
kfd_dispatch_log_supported()
{
    return false;
}

void
note_kfd_reader_started()
{
}

bool
gpu_supports_dispatch_log(uint32_t /*gpu_id*/)
{
    return false;
}

void
arm_dispatch_log_sessions()
{
}

bool
kfd_profiler_state_constructed()
{
    return false;
}

}  // namespace kfd
}  // namespace rocprofiler

#endif  // _WIN32
