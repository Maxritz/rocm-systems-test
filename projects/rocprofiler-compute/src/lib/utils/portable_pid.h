// Copyright (c) Advanced Micro Devices, Inc.
// SPDX-License-Identifier:  MIT
#pragma once

#include <cstdint>

// Process id for unique temp-file naming. getpid() is POSIX; native Windows
// uses the process id from the OS API.
#ifdef _WIN32
#    include <windows.h>
inline uint64_t
current_pid()
{
    return static_cast<uint64_t>(::GetCurrentProcessId());
}
#else
#    include <unistd.h>
inline uint64_t
current_pid()
{
    return static_cast<uint64_t>(::getpid());
}
#endif
