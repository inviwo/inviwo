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

See the [design and test results](../../docs/markdown/WebGPUBackend.md#phase-3-results).
