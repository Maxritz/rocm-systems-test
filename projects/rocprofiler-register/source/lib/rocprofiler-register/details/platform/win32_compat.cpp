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

#include "win32_compat.hpp"

#if defined(_WIN32)

#    ifndef WIN32_LEAN_AND_MEAN
#        define WIN32_LEAN_AND_MEAN
#    endif
#    ifndef NOMINMAX
#        define NOMINMAX
#    endif
#    include <Windows.h>
#    include <psapi.h>

#    include <algorithm>
#    include <cstdlib>
#    include <cwchar>
#    include <string>
#    include <string_view>
#    include <vector>

namespace
{
thread_local std::string last_error     = {};
thread_local std::string error_result   = {};

void
set_error(const std::string& message)
{
    last_error = message;
}

std::wstring
utf8_to_wide(std::string_view value)
{
    if(value.empty()) return {};
    const auto input = std::string{ value };
    const auto size  = ::MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, input.data(), static_cast<int>(input.size()), nullptr, 0);
    if(size <= 0) return {};
    auto result = std::wstring(static_cast<size_t>(size), L'\0');
    if(::MultiByteToWideChar(CP_UTF8,
                             MB_ERR_INVALID_CHARS,
                             input.data(),
                             static_cast<int>(input.size()),
                             result.data(),
                             size) == 0)
        return {};
    return result;
}

std::string
wide_to_utf8(std::wstring_view value)
{
    if(value.empty()) return {};
    const auto size = ::WideCharToMultiByte(CP_UTF8,
                                            0,
                                            value.data(),
                                            static_cast<int>(value.size()),
                                            nullptr,
                                            0,
                                            nullptr,
                                            nullptr);
    if(size <= 0) return {};
    auto result = std::string(static_cast<size_t>(size), '\0');
    if(::WideCharToMultiByte(CP_UTF8,
                             0,
                             value.data(),
                             static_cast<int>(value.size()),
                             result.data(),
                             size,
                             nullptr,
                             nullptr) == 0)
        return {};
    return result;
}

bool
has_dll_suffix(const std::wstring& name)
{
    constexpr std::wstring_view suffix = L".dll";
    if(name.size() < suffix.size()) return false;
    return ::CompareStringOrdinal(name.data() + name.size() - suffix.size(),
                                  static_cast<int>(suffix.size()),
                                  suffix.data(),
                                  static_cast<int>(suffix.size()),
                                  TRUE) == CSTR_EQUAL;
}

std::wstring
with_dll_suffix(const std::wstring& name)
{
    return has_dll_suffix(name) ? name : name + L".dll";
}

std::wstring
base_name(const std::wstring& path)
{
    const auto separator = path.find_last_of(L"\\/");
    return separator == std::wstring::npos ? path : path.substr(separator + 1);
}

bool
equal_no_case(const std::wstring& left, const std::wstring& right)
{
    return ::CompareStringOrdinal(left.data(),
                                  static_cast<int>(left.size()),
                                  right.data(),
                                  static_cast<int>(right.size()),
                                  TRUE) == CSTR_EQUAL;
}

std::wstring
module_path(HMODULE module)
{
    auto buffer = std::wstring(MAX_PATH, L'\0');
    while(true)
    {
        const auto written =
            ::GetModuleFileNameW(module, buffer.data(), static_cast<DWORD>(buffer.size()));
        if(written == 0) return {};
        if(written < buffer.size())
        {
            buffer.resize(written);
            return buffer;
        }
        buffer.resize(buffer.size() * 2);
    }
}

std::vector<HMODULE>
loaded_modules()
{
    // Start with a real buffer. A zero-size EnumProcessModulesEx probe is not
    // portable across Windows versions and, more importantly, must not be
    // mistaken for an empty module list before the API has been called.
    constexpr size_t kInitialModuleCount = 256;
    constexpr size_t kMaximumModuleCount = 4096;
    auto             result = std::vector<HMODULE>(kInitialModuleCount, nullptr);
    const auto       process = ::GetCurrentProcess();

    for(int attempt = 0; attempt < 6; ++attempt)
    {
        const auto bytes = static_cast<DWORD>(result.size() * sizeof(HMODULE));
        auto       needed = DWORD{ 0 };
        const auto status = ::EnumProcessModulesEx(
            process, result.data(), bytes, &needed, LIST_MODULES_ALL);

        if(status != 0 && needed <= bytes)
        {
            result.resize(needed / sizeof(HMODULE));
            return result;
        }

        // The list grew between the call and the response (or the buffer was
        // too small). Grow and retry. A failed call with no useful size is
        // fail-closed: a partial module list could bypass address validation.
        if(status == 0 && needed <= bytes) return {};
        if(result.size() >= kMaximumModuleCount) return {};

        const auto required = std::max<size_t>(needed / sizeof(HMODULE) + 1,
                                               result.size() * 2);
        result.resize(std::min(required, kMaximumModuleCount), nullptr);
    }
    return {};
}

HMODULE
find_loaded_module(const std::wstring& name, bool add_reference)
{
    if(name.empty()) return nullptr;

    // GetModuleHandleExW increments the module reference count unless
    // GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT is supplied. This matches
    // the dlopen(RTLD_NOLOAD)/dlclose pairing used by the register code.
    auto module = HMODULE{ nullptr };
    const auto flags = add_reference ? 0 : GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
    if(::GetModuleHandleExW(flags, name.c_str(), &module) != 0) return module;

    const auto wanted_name  = with_dll_suffix(name);
    const auto wanted_base  = base_name(wanted_name);
    const bool has_path     = wanted_name.find_first_of(L"\\/") != std::wstring::npos;
    for(auto candidate : loaded_modules())
    {
        if(candidate == nullptr) continue;
        const auto path = module_path(candidate);
        if(path.empty()) continue;
        const bool matches = has_path ? equal_no_case(path, wanted_name)
                                      : equal_no_case(base_name(path), wanted_base);
        if(!matches) continue;

        if(add_reference)
        {
            // The module is known to be loaded. LoadLibraryW takes the same
            // reference as GetModuleHandleExW without loading a new image.
            module = ::LoadLibraryW(path.c_str());
        }
        else
        {
            module = candidate;
        }
        return module;
    }
    return nullptr;
}

void*
open_module(const std::wstring& name, int flags)
{
    if(name.empty())
    {
        set_error("empty module name");
        return nullptr;
    }

    if((flags & RTLD_NOLOAD) != 0)
    {
        auto module = find_loaded_module(name, true);
        if(module == nullptr) set_error("module is not loaded: " + wide_to_utf8(name));
        return module;
    }

    auto module = ::LoadLibraryW(name.c_str());
    if(module == nullptr && !has_dll_suffix(name))
        module = ::LoadLibraryW(with_dll_suffix(name).c_str());
    if(module == nullptr) set_error("LoadLibraryW failed: " + wide_to_utf8(name));
    return module;
}
}  // namespace

std::string
win32_process_path()
{
    auto buffer = std::wstring(MAX_PATH, L'\0');
    while(true)
    {
        const auto written =
            ::GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if(written == 0) return {};
        if(written < buffer.size())
        {
            buffer.resize(written);
            return wide_to_utf8(buffer);
        }
        buffer.resize(buffer.size() * 2);
    }
}

std::vector<win32_module_address_range>
win32_module_address_ranges()
{
    auto result = std::vector<win32_module_address_range>{};
    for(auto module : loaded_modules())
    {
        if(module == nullptr) continue;
        auto info = MODULEINFO{};
        if(::GetModuleInformation(::GetCurrentProcess(), module, &info, sizeof(info)) == 0)
            continue;
        const auto path = module_path(module);
        if(path.empty()) continue;
        const auto address = reinterpret_cast<std::uintptr_t>(info.lpBaseOfDll);
        result.push_back(win32_module_address_range{ wide_to_utf8(path),
                                                     address,
                                                     address + info.SizeOfImage });
    }
    return result;
}

void*
dlopen(const char* name, int flags)
{
    if(name == nullptr)
    {
        set_error("null module name");
        return nullptr;
    }
    return open_module(utf8_to_wide(name), flags);
}

void*
dlopen(const wchar_t* name, int flags)
{
    if(name == nullptr)
    {
        set_error("null module name");
        return nullptr;
    }
    return open_module(name, flags);
}

void*
dlsym(void* handle, const char* name)
{
    if(name == nullptr)
    {
        set_error("null symbol name");
        return nullptr;
    }

    if(handle == RTLD_DEFAULT)
    {
        for(auto module : loaded_modules())
        {
            if(module == nullptr) continue;
            if(auto* symbol = ::GetProcAddress(module, name))
                return reinterpret_cast<void*>(symbol);
        }
        set_error(std::string{ "symbol not found in loaded modules: " } + name);
        return nullptr;
    }

    auto* symbol = ::GetProcAddress(reinterpret_cast<HMODULE>(handle), name);
    if(symbol == nullptr)
    {
        set_error(std::string{ "symbol not found: " } + name);
        return nullptr;
    }
    return reinterpret_cast<void*>(symbol);
}

int
dlclose(void* handle)
{
    if(handle == nullptr) return 0;
    return ::FreeLibrary(reinterpret_cast<HMODULE>(handle)) != 0 ? 0 : -1;
}

char*
dlerror()
{
    // Match dlerror()'s lifetime contract: the returned string remains valid
    // until the next dlerror() call. Returning last_error.data() and then
    // clearing last_error would invalidate the pointer immediately.
    error_result = last_error;
    last_error.clear();
    if(error_result.empty()) return nullptr;
    return error_result.data();
}

int
dladdr(const void* address, Dl_info* info)
{
    if(address == nullptr || info == nullptr) return 0;
    auto module = HMODULE{ nullptr };
    if(::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(address),
                            &module) == 0)
        return 0;

    info->storage = wide_to_utf8(module_path(module));
    if(info->storage.empty()) return 0;
    info->dli_fname = info->storage.c_str();
    info->dli_fbase = module;
    return 1;
}

int
dlinfo(void* handle, int request, void* argument)
{
    if(handle == nullptr || argument == nullptr || request != RTLD_DI_LINKMAP) return -1;
    const auto path = wide_to_utf8(module_path(reinterpret_cast<HMODULE>(handle)));
    if(path.empty()) return -1;

    thread_local std::string path_storage;
    thread_local link_map    map;
    path_storage   = path;
    map.l_name     = path_storage.c_str();
    *static_cast<link_map**>(argument) = &map;
    return 0;
}

int
setenv(const char* name, const char* value, int overwrite)
{
    if(name == nullptr || value == nullptr || *name == '\0') return -1;
    const auto wide_name  = utf8_to_wide(name);
    const auto wide_value = utf8_to_wide(value);
    if(wide_name.empty() || (!std::string_view{ value }.empty() && wide_value.empty()))
        return -1;

    if(overwrite == 0)
    {
        auto buffer = std::wstring(256, L'\0');
        const auto size = ::GetEnvironmentVariableW(
            wide_name.c_str(), buffer.data(), static_cast<DWORD>(buffer.size()));
        if(size != 0 && size < buffer.size()) return 0;
        if(size >= buffer.size())
        {
            buffer.resize(size + 1);
            if(::GetEnvironmentVariableW(
                   wide_name.c_str(), buffer.data(), static_cast<DWORD>(buffer.size())) != 0)
                return 0;
        }
        if(::GetLastError() != ERROR_ENVVAR_NOT_FOUND) return 0;
    }

    if(::SetEnvironmentVariableW(wide_name.c_str(), wide_value.c_str()) == 0) return -1;
    // Keep the CRT view coherent for clients which call getenv directly.
    if(!value || *value == '\0')
    {
        // SetEnvironmentVariableW represents an empty value without removing
        // the variable. Do not call _putenv_s here because it removes it.
    }
    else if(::_putenv_s(name, value) != 0)
    {
        return -1;
    }
    return 0;
}

int
unsetenv(const char* name)
{
    if(name == nullptr || *name == '\0') return -1;
    const auto wide_name = utf8_to_wide(name);
    if(wide_name.empty()) return -1;
    if(::SetEnvironmentVariableW(wide_name.c_str(), nullptr) == 0) return -1;
    return ::_putenv_s(name, "") == 0 ? 0 : -1;
}

#endif  // _WIN32
