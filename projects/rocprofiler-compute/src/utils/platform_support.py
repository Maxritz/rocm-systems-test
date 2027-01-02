# Copyright (c) Advanced Micro Devices, Inc.
# SPDX-License-Identifier:  MIT
"""Host platform capability detection for rocprofiler-compute.

The Linux build of rocprofiler-compute relies on interfaces that do not exist
on native Windows:

* ``/dev/kfd`` + the ``amdgpu_kfd`` ioctl ABI (queue/agent discovery),
* ``/dev/dri/*`` + libdrm/libdrm_amdgpu (device topology, memory info),
* ``perf_event_open`` and ``ptrace``-style attach,
* GDS (global data share) counter programming,
* ELF/``libdw`` based code-object tooling in the native counter library.

Rather than failing with ``FileNotFoundError``/``ImportError`` deep inside a
profiling run, callers use the helpers here to detect the host platform and to
obtain a consistent, user-facing explanation of what is unavailable.
"""

from __future__ import annotations

import os
import platform
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Optional

__all__ = [
    "PlatformCapabilities",
    "get_capabilities",
    "is_windows",
    "is_linux",
    "rocm_root",
    "shared_library_suffix",
    "native_tool_library_name",
    "sdk_library_name",
    "require_capability",
    "PlatformNotSupportedError",
]

_WINDOWS_ROCM_DEFAULT = Path("C:/Program Files/AMD/ROCm")


class PlatformNotSupportedError(RuntimeError):
    """Raised when a feature requires an interface the host does not provide."""


@dataclass(frozen=True)
class PlatformCapabilities:
    """Compile/runtime capability set for the current host.

    The fields mirror ``shared/amdgpu-windows-interop/include/rocm_windows_caps.h``
    so the Python tooling and the C/C++ libraries agree on what a platform can do.
    """

    windows: bool
    kfd: bool
    libdrm: bool
    perf_event: bool
    gds: bool
    d3dkmt: bool
    ptrace_attach: bool
    elf_tooling: bool

    @property
    def agent_backend(self) -> str:
        if self.kfd:
            return "kfd"
        if self.d3dkmt:
            return "d3dkmt"
        return "none"

    @property
    def platform_name(self) -> str:
        return "windows" if self.windows else "linux"

    def describe_missing(self, capability: str) -> str:
        reason = _CAPABILITY_REASONS.get(capability, "not available on this platform")
        return f"{capability} is unavailable: {reason}"


_CAPABILITY_REASONS = {
    "kfd": "native Windows has no /dev/kfd character device or amdgpu_kfd ioctl ABI",
    "libdrm": "libdrm/libdrm_amdgpu and /dev/dri nodes are Linux-only",
    "perf_event": "perf_event_open is a Linux syscall",
    "gds": "GDS counter programming is not available on the Windows WDDM driver stack",
    "ptrace": "ptrace-based attach/detach is a Linux facility",
    "elf_tooling": "ELF/libdw based code-object analysis is Linux-only",
}


def is_windows() -> bool:
    return sys.platform.startswith("win") or os.name == "nt"


def is_linux() -> bool:
    return sys.platform.startswith("linux")


def _detect() -> PlatformCapabilities:
    windows = is_windows()
    if windows:
        return PlatformCapabilities(
            windows=True,
            kfd=False,
            libdrm=False,
            perf_event=False,
            gds=False,
            d3dkmt=True,
            ptrace_attach=False,
            elf_tooling=False,
        )
    # WSL reports Linux and behaves like Linux for these interfaces.
    return PlatformCapabilities(
        windows=False,
        kfd=True,
        libdrm=True,
        perf_event=True,
        gds=True,
        d3dkmt=False,
        ptrace_attach=True,
        elf_tooling=True,
    )


_DETECTED: Optional[PlatformCapabilities] = None


def get_capabilities(refresh: bool = False) -> PlatformCapabilities:
    """Return (and cache) the capability set for the running host."""
    global _DETECTED
    if _DETECTED is None or refresh:
        _DETECTED = _detect()
    return _DETECTED


def require_capability(capability: str) -> None:
    """Raise :class:`PlatformNotSupportedError` unless ``capability`` exists."""
    caps = get_capabilities()
    if getattr(caps, capability, False):
        return
    raise PlatformNotSupportedError(
        f"{capability} is unavailable on {caps.platform_name}: "
        f"{_CAPABILITY_REASONS.get(capability, 'unsupported platform')}"
    )


def rocm_root() -> Path:
    """Best-effort ROCm installation root for the current platform.

    Honours ``ROCM_PATH`` first (both platforms), then falls back to the
    conventional install locations.
    """
    env = os.environ.get("ROCM_PATH")
    if env:
        return Path(env)
    if is_windows():
        program_files = os.environ.get("ProgramFiles", "C:/Program Files")
        candidate = Path(program_files) / "AMD" / "ROCm"
        return candidate if candidate.is_dir() else _WINDOWS_ROCM_DEFAULT
    return Path("/opt/rocm")


def shared_library_suffix() -> str:
    return ".dll" if is_windows() else ".so"


def shared_library_prefix() -> str:
    # PE/COFF has no ``lib`` prefix convention for DLLs.
    return "" if is_windows() else "lib"


def native_tool_library_name() -> str:
    """File name of the native counter-collection library.

    The library builds on both platforms. Its PC-sampling half is Linux-only
    (perf_event_open and ELF/libdw tooling); on native Windows it is an inert
    stub and counter/dispatch collection runs normally. The name is
    platform-aware so callers resolve the correct artifact.
    """
    if is_windows():
        return f"rocprofiler-compute-tool{shared_library_suffix()}"
    return f"librocprofiler-compute-tool.so"


def sdk_library_name(stem: str) -> str:
    """Shared-library file name of a rocprofiler-sdk component.

    ``lib<stem>.so`` on Linux, ``<stem>.dll`` on native Windows.
    """
    if is_windows():
        return f"{stem}{shared_library_suffix()}"
    return f"{shared_library_prefix()}{stem}.so"


def host_release() -> str:
    return platform.release()
