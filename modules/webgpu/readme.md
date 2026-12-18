# WebGPU

WebGPU support through Dawn on the desktop and Emdawnwebgpu in the browser.
The [WebAssembly viewer](../../apps/inviwo_webminimum/README.md) requires
Emscripten pthreads and uses asynchronous device initialization.
The following instructions cover the native backend.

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

To return that build directory to the preset's original dependency set, disable
all three optional modules.

```sh
cmake --preset web -DIVW_MODULE_WEBGPUQT=OFF -DIVW_MODULE_BASEWEBGPU=OFF -DIVW_MODULE_WEBGPU=OFF
```

To include processors, follow the [BaseWebGPU instructions](../basewebgpu/readme.md).
The [canvas regression](tests/regression/canvas/canvas.inv) displays a procedural
ripple from Base. Run it with the [processor regressions](../basewebgpu/readme.md#regression-tests).

The test starts two headless Inviwo applications in one process. Each registers
Core and WebGPU, reports the adapter and device limits, and checks two compute
passes against CPU results. Other cases cover an unavailable backend, invalid
input, recovery after shader and binding errors, and concurrent callers sharing
one device. On a machine without an adapter, omit `IVW_WEBGPU_REQUIRE_ADAPTER=1` to
allow hardware-dependent tests to skip.

## Data representations

The module registers `BufferWebGPU`, `LayerWebGPU` and `VolumeWebGPU` plus
converters to and from RAM. Use `getRepresentation<T>()` to read and
`getEditableRepresentation<T>()` before writing. The latter invalidates other
copies. Volume also accepts `getRep<kind::WebGPU>()`. Device copies and deep
clones stay on the GPU. Resizing a layer during a copy uses nearest sampling.

Texture storage accepts one to four channels of Float32 or signed and unsigned
8-, 16- and 32-bit integers. Depth requires Float32 values in [0, 1]. Picking
requires Vec4UInt8. Unsupported texture types fail without reducing precision.
Raw buffers preserve the underlying bytes, including 64-bit data.

[`VolumeWebGPU::readVoxel(size3_t pos)`](include/inviwo/webgpu/volume/volumewebgpu.h)
reads a zero-based voxel without creating a RAM representation. Its `value`
and `normalized` fields match `VolumeRAM::getAsDVec4` and
`VolumeRAM::getAsNormalizedDVec4` in storage order, before swizzling or
data range mapping. Each call waits for one texel. The transfer counters
`voxelReadbacks` and `voxelBytes` track these queries separately from
image pixels and full downloads. Byte counts exclude RGB padding and
buffer alignment.

`Runtime::transferStats()` reports cumulative representation transfers,
payload bytes, device copies, map operations and allocations. Resident bytes
include physical RGB padding and exclude driver overhead. One reusable readback
buffer per device is capped at 8 MiB. Direct GL interoperability uses the core
converter path through RAM. When GLFW and integration tests are enabled, check
that path separately with a working OpenGL context.

```sh
cmake --build ../builds/web --target inviwo-integrationtests-webgpu
IVW_WEBGPU_REQUIRE_ADAPTER=1 ctest --test-dir ../builds/web -R 'webgpu$' --output-on-failure
```

## Images and rendering

Use `getRepresentation<ImageWebGPU>()` and `getEditableRepresentation<ImageWebGPU>()`
on an image. The group references the current color, depth and picking layers.
Image copies and resizes stay on the device. `Image::readPixel` can read a
single texel without downloading the full layer.

[`webgpu::layerRanges`](include/inviwo/webgpu/image/layercompute.h) reduces
finite UInt8 or Float32 color samples in data units. The result has one
optional minimum and maximum pair per logical channel. A missing channel or
one with no finite samples returns an empty optional. This synchronous query
transfers eight bytes per channel. [`webgpu::volumeRange`](include/inviwo/webgpu/volume/volumecompute.h)
uses the same reduction with a single pair across all channels.

[`webgpu::render`](include/inviwo/webgpu/rendering/renderpass.h) accepts a
color target with optional depth and picking attachments. The WGSL entry points
default to `vertex` and `fragment`. Use `Draw::fragmentEntry` to select another
fragment function in the same shader. Omitting vertex buffers generates a
fullscreen triangle. Bind uniform data at group 0, binding 0, followed by the
textures used by that entry point from binding 1. The runtime caches graphics
pipelines per device and reports render passes, pipeline builds and pixel
queries through `transferStats()`.

Use `TransferFunctionProperty::getRepresentation<LayerWebGPU>()` to sample
the property's cached lookup table. [Volume Slice](../basewebgpu/wgsl/slice.wgsl)
uses this texture only for its `mapped` entry point.

The optional `Draw::viewport` sets the viewport and scissor together in image
pixels. A clear covers the entire target. Use `clear = false` for later panes.
`DepthMode` selects nearest, farthest, unconditional replacement or disabled
depth writes. `BlendMode` selects replacement, source-over or source alpha
weighting on all color components. Picking IDs always bypass blending.

## Meshes

`MeshWebGPU` groups the mesh's vertex and index buffers. Call
[`MeshDrawerWebGPU::draw`](include/inviwo/webgpu/rendering/meshdrawerwebgpu.h)
directly with the required semantics and their shader locations. The drawer
supports points, lines, triangles, line strips and triangle strips. It accepts
Float32 vertex attributes, UInt32 picking IDs and UInt32 indices. Fans, loops,
adjacency and non-native attribute formats need conversion before drawing.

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
describes the GPU-resident operations. For native macOS presentation enable
[WebGPUQt](../webgpuqt/readme.md) and connect an image to **Canvas (WebGPU)**.
