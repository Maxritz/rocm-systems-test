// MIT License
//
// Copyright (c) 2026 Advanced Micro Devices, Inc. All Rights Reserved.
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
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.

#pragma once

// A small, internal dlfcn/environment compatibility surface for the Windows
// build. The public register API does not include this header. Keeping the
// compatibility functions here lets the existing registration and attachment
// logic remain shared with POSIX instead of maintaining a second implementation.
#if defined(_WIN32)

#    include <cstddef>
#    include <cstdint>
#    include <string>
#    include <vector>

// Values are internal to this compatibility layer. Their exact POSIX numeric
// values are not part of the register ABI.
#    define RTLD_LAZY    0x0001
#    define RTLD_NOW     0x0002
#    define RTLD_GLOBAL  0x0004
#    define RTLD_LOCAL   0x0008
#    define RTLD_NOLOAD  0x0010
#    define RTLD_DEFAULT ((void*) 0)
#    define RTLD_DI_LINKMAP 1

struct Dl_info
{
    const char* dli_fname = nullptr;
    void*       dli_fbase = nullptr;
    // Owns the UTF-8 path until the next dladdr/dlinfo call on this thread.
    std::string storage = {};
};

struct link_map
{
    const char* l_name = nullptr;
};

void*
dlopen(const char* name, int flags);
void*
dlopen(const wchar_t* name, int flags);
void*
dlsym(void* handle, const char* name);
int
dlclose(void* handle);
char*
dlerror();
int
dladdr(const void* address, Dl_info* info);
int
dlinfo(void* handle, int request, void* argument);

// POSIX environment functions used by the existing register implementation.
int
setenv(const char* name, const char* value, int overwrite);
int
unsetenv(const char* name);

struct win32_module_address_range
{
    std::string   filepath = {};
    std::uintptr_t start   = 0;
    std::uintptr_t last    = 0;
};

std::vector<win32_module_address_range>
win32_module_address_ranges();
std::string
win32_process_path();

#else
#    include <dlfcn.h>
#    include <sys/types.h>
#    include <unistd.h>
#endif
