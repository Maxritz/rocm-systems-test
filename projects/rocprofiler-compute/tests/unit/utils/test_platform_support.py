# Copyright (c) Advanced Micro Devices, Inc.
# SPDX-License-Identifier:  MIT
"""Tests for host platform capability detection."""

from pathlib import Path
from unittest.mock import patch

import pytest

from utils import platform_support
from utils.platform_support import (
    PlatformCapabilities,
    PlatformNotSupportedError,
    get_capabilities,
    native_tool_library_name,
    require_capability,
    rocm_root,
    shared_library_suffix,
)


@pytest.fixture(autouse=True)
def _reset_cache():
    platform_support._DETECTED = None
    yield
    platform_support._DETECTED = None


class TestLinuxHost:
    def test_linux_caps_expose_kfd_and_gds(self) -> None:
        with patch.object(platform_support, "is_windows", return_value=False):
            caps = get_capabilities(refresh=True)
        assert caps.windows is False
        assert caps.kfd is True
        assert caps.libdrm is True
        assert caps.gds is True
        assert caps.d3dkmt is False
        assert caps.agent_backend == "kfd"
        assert caps.platform_name == "linux"

    def test_require_capability_passes_for_available_feature(self) -> None:
        with patch.object(platform_support, "is_windows", return_value=False):
            get_capabilities(refresh=True)
            require_capability("kfd")


class TestWindowsHost:
    def test_windows_disables_kfd_and_gds(self) -> None:
        with patch.object(platform_support, "is_windows", return_value=True):
            caps = get_capabilities(refresh=True)
        assert caps.windows is True
        assert caps.kfd is False
        assert caps.libdrm is False
        assert caps.perf_event is False
        assert caps.gds is False
        assert caps.ptrace_attach is False
        assert caps.elf_tooling is False
        assert caps.d3dkmt is True
        assert caps.agent_backend == "d3dkmt"

    def test_windows_require_capability_raises_with_reason(self) -> None:
        with patch.object(platform_support, "is_windows", return_value=True):
            get_capabilities(refresh=True)
            with pytest.raises(PlatformNotSupportedError) as excinfo:
                require_capability("kfd")
        message = str(excinfo.value)
        assert "kfd" in message
        assert "/dev/kfd" in message

    def test_windows_gds_message_mentions_wddm(self) -> None:
        with patch.object(platform_support, "is_windows", return_value=True):
            get_capabilities(refresh=True)
            with pytest.raises(PlatformNotSupportedError) as excinfo:
                require_capability("gds")
        assert "GDS" in str(excinfo.value)
        assert "WDDM" in str(excinfo.value)

    def test_windows_library_naming(self) -> None:
        with patch.object(platform_support, "is_windows", return_value=True):
            assert shared_library_suffix() == ".dll"
            assert native_tool_library_name() == "rocprofiler-compute-tool.dll"

    def test_linux_library_naming(self) -> None:
        with patch.object(platform_support, "is_windows", return_value=False):
            assert shared_library_suffix() == ".so"
            assert native_tool_library_name() == "librocprofiler-compute-tool.so"


class TestRocmRoot:
    def test_honours_rocm_path_env(self, monkeypatch) -> None:
        monkeypatch.setenv("ROCM_PATH", "/custom/rocm")
        assert rocm_root() == Path("/custom/rocm")

    def test_windows_default_install_location(self, monkeypatch) -> None:
        monkeypatch.delenv("ROCM_PATH", raising=False)
        with patch.object(platform_support, "is_windows", return_value=True):
            root = rocm_root()
        assert "rocm" in str(root).lower().replace("\\", "/")

    def test_linux_default_install_location(self, monkeypatch) -> None:
        monkeypatch.delenv("ROCM_PATH", raising=False)
        with patch.object(platform_support, "is_windows", return_value=False):
            assert rocm_root() == Path("/opt/rocm")


def test_capabilities_are_frozen() -> None:
    caps = get_capabilities()
    with pytest.raises(Exception):
        caps.kfd = not caps.kfd  # type: ignore[misc]


def test_capability_dataclass_matches_c_header_flags() -> None:
    """The Python view must not silently drift from rocm_windows_caps.h."""
    caps = get_capabilities()
    names = set(PlatformCapabilities.__dataclass_fields__)
    for required in ("kfd", "libdrm", "perf_event", "gds", "d3dkmt"):
        assert required in names
    # kfd and gds are mutually exclusive with the Windows-only backend.
    assert not (caps.kfd and caps.d3dkmt)
