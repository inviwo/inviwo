# BaseWebGPU

Compute and rendering processors using the native WebGPU module and standard Inviwo data ports.
Enable WebGPU and BaseWebGPU together with the optional `webgpu` vcpkg feature.

## Local build

```sh
cmake --preset web -DVCPKG_MANIFEST_FEATURES='python;qt;webgpu' \
    -DIVW_MODULE_WEBGPU=ON -DIVW_MODULE_BASEWEBGPU=ON
cmake --build ../builds/web --parallel 3 --target \
    inviwo-unittests-webgpu inviwo-unittests-basewebgpu \
    inviwo-integrationtests-webgpu inviwo-integrationtests-basewebgpu
IVW_WEBGPU_REQUIRE_ADAPTER=1 ctest --test-dir ../builds/web -R 'webgpu$' --output-on-failure
```

Keep both module overrides on subsequent configurations. The integration tests
require GLFW and OpenGL, with BaseGL for processor comparisons. Both unit test
targets run headlessly. Set `IVW_CFG_EMBED_SHADERS=ON` to compile the WGSL files
into the module. The default file-backed build monitors source edits through
Inviwo's file observer when the host supplies one.

## Volume operations

Connect a volume to **Vector Magnitude (WebGPU)** and its output to **Volume
Binary (WebGPU)**. Intermediate results remain on the device until a CPU
consumer requests RAM. The optional range reduction transfers eight bytes.
**Volume Difference (WebGPU)** samples its second input in normalized coordinates,
including manual trilinear interpolation.

The initial processors accept one to four Float32 or UInt8 channels, with
at least two voxels on each axis. UInt8 loads use normalized samples. Binary
matches BaseGL by mapping the threshold to normalized space and comparing it
against the raw texture sample. Its output bytes are 0 and 255. Scalar magnitude
passes through the signed scalar value. UInt8 masks and two-channel byte outputs
use a packed scratch buffer with 256-byte row alignment, bounded by the device's
storage binding limit. Unsupported formats or sizes produce an error.

## Offscreen rendering

Connect **Vector Magnitude (WebGPU)** to **Analytic Volume Raycaster (WebGPU)**
and **Background (WebGPU)**. Select a channel, transfer function, sampling rate
and camera. The raycaster intersects the transformed volume bounds, composites
premultiplied color and writes first-hit depth. **Volume Slice (WebGPU)** reads
a single axis-aligned slice. These processors accept UInt8 or Float32 data.

**Image Invert (WebGPU)** and **Background (WebGPU)** preserve extra colors,
depth and picking. **Layer Invert (WebGPU)** operates on a single color layer.
**Red Green Processor (WebGPU)** and **First Processor (WebGPU)** demonstrate
clearing multiple outputs and drawing vertex buffers.

With the PNG module enabled, run this test to save the example in the build tree.

```sh
IVW_WEBGPU_REQUIRE_ADAPTER=1 IVW_WEBGPU_TEST_PNG=../builds/web/webgpu-volume.png \
    ../builds/web/bin/inviwo-unittests-basewebgpu --gtest_filter=WebGPUImage.VolumeToImage
```

To use a proxy, connect Base's cube proxy geometry to **Entry Exit Points
(WebGPU)**. Connect its two RGBA Float32 outputs and the original scalar
volume to **Volume Raycaster (WebGPU)**. Link the camera properties and keep
the image dimensions equal. Both raycasters use the same sampling and
compositing code. Proxy near-plane capping assumes a closed mesh with data
coordinates equal to texture coordinates.

## Mesh rendering

**Mesh 2D Renderer (WebGPU)** uses an orthographic frustum. **Mesh Renderer
(WebGPU)** uses a camera, depth test and face culling. Both render unlit meshes
with optional vertex colors, UInt32 picking IDs and a background image. **Mesh
Picking (WebGPU)** registers a picking action for one mesh, highlights it on
hover and moves it on drag. The renderer currently supports RGBA UInt8 and
Float32 backgrounds, with alpha blending for 2D UInt8 targets.

See the [design and test results](../../docs/markdown/WebGPUBackend.md#phase-5b-results).
