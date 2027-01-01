# Native-Windows platform external dependencies

This directory holds the third-party dependencies used by the native Windows
D3DKMT agent enumerator.

## `d3dkmt/`

Vendored Microsoft D3DKMT thunk headers (see `d3dkmt/README.md`). They are
present in the tree and are confined to the Windows loader/bridge translation
units.

## `wkmi` (AMD-private, prebuilt only)

The AMD-private Windows Kernel Mode Interface library provides detailed
(KFD-parity) GPU topology fields. rocprofiler-sdk does **not** build wkmi from
source: doing so requires the libhsakmt/hsa-runtime build context, which this
project's standalone build does not set up.

The default is `ROCPROFILER_WINDOWS_USE_WKMI=OFF`. A build without wkmi still
compiles the D3DKMT loader and bridge stubs, but the enumerator does not publish
an agent with a zero or invented compute topology. Complete wkmi topology is
required before a GPU record is published.

To opt into a prebuilt wkmi library, all of the following must be true:

- `ROCPROFILER_WINDOWS_USE_WKMI=ON`
- `ROCPROFILER_WINDOWS_WKMI_ABI_VALIDATED=ON`, set only after checking that the
  library and `wkmi_dxcore_loader.cpp` use the same private `DxcoreLoader`
  layout and exported symbols
- a real `wkmi.h` and `wkmi.lib` are present (DVC pointer files are not
  binaries)
- `ROCPROFILER_WINDOWS_REQUIRE_WKMI=ON` may additionally be used to make missing
  assets a configuration error

The default asset root is:

    shared/amdgpu-windows-interop/wkmi

with `wkmi.h` at that root and the library at `win/lib/wkmi.lib`.
`ROCPROFILER_WKMI_ROOT` can override the root. `WKMI_PREBUILT_LIB` can select an
explicit library; its header is still read from `ROCPROFILER_WKMI_ROOT`, so set
both when using a different layout. A single library is used for all
configurations rather than guessing between debug and release binaries.

> **CRT/compiler match:** the prebuilt `wkmi.lib` CRT/runtime and compiler MUST
> match the rocprofiler-sdk Windows build (for example `/MT`) to avoid
> CRT-mismatch crashes at runtime. CMake cannot verify this; the packager must
> select a matching binary.
