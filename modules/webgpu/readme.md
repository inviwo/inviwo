# WebGPU

Native WebGPU support through Dawn. The module provides a headless compute device
without requiring a canvas, OpenGL context or windowing toolkit.

## Building and testing

The module is disabled by default. Enable `IVW_MODULE_WEBGPU` and add `webgpu` to
the list of vcpkg manifest features. If managing dependencies separately, provide
a Dawn package exporting `dawn::webgpu_dawn` through `Dawn_DIR`.

For the local `web` configure preset, run these commands from the worktree root.
Keep the feature override on subsequent configurations to preserve Dawn along
with the preset's existing Python and Qt packages.

```sh
cmake --preset web -DVCPKG_MANIFEST_FEATURES='python;qt;webgpu' -DIVW_MODULE_WEBGPU=ON
cmake --build ../builds/web --target inviwo-unittests-webgpu --parallel 4
IVW_WEBGPU_REQUIRE_ADAPTER=1 ctest --test-dir ../builds/web \
    -R '^inviwo-unittests-webgpu$' --no-tests=error -V
```

To return that build directory to the preset's original dependency set, run
`cmake --preset web -DIVW_MODULE_WEBGPU=OFF`.

The test starts two headless Inviwo applications in one process. Each registers
Core and WebGPU, reports the adapter and device limits, and checks two compute
passes against CPU results. Other cases cover an unavailable backend, invalid
input, recovery after shader and binding errors, and concurrent callers sharing
one device. On a machine without an adapter, omit `IVW_WEBGPU_REQUIRE_ADAPTER=1` to
allow hardware-dependent tests to skip.

## Runtime contract

The **WebGPU** settings page selects Automatic, Metal, Vulkan or Direct3D 12
on the next application start. Automatic delegates selection to Dawn. Explicit
selections depend on the installed Dawn backends and drivers. A missing adapter
leaves the module loaded. Query `app.getCapabilitiesByType<WebGPUCapabilities>()`
and check `info().status` and `info().message` before using the device.

`WebGPUModule::getRuntime()` returns the application-owned runtime. The native
device uses its default limits and requires no optional device features. The
capability report distinguishes adapter support from enabled features. Device
loss stops subsequent submissions and requires a new runtime.

[`Runtime::dispatch`](include/inviwo/webgpu/webgpuruntime.h) takes WGSL,
a writable byte span and a count of workgroups along X. Supply a `main` compute
entry point with one read-write storage buffer at group 0, binding 0. The
span size must be a nonzero multiple of four within the device's binding limit.
Handle bounds in WGSL when the last workgroup is only partially occupied.
See the [headless test](tests/unittests/webgpuruntime-test.cpp) for an example.

This synchronous path compiles the pipeline, uploads the buffer, dispatches,
and maps a separate readback buffer. The caller's bytes change only on
successful completion. Calls are serialized and drive Dawn events on the calling
thread. Each native wait has a 30-second timeout. Avoid using this path in an
interactive render loop. The [backend design](../../docs/markdown/WebGPUBackend.md)
describes the later GPU-resident representations, processors and canvases.
