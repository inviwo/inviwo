# WebGPU overview for Inviwo

WebGPU is a modern, cross-platform graphics and compute API that can be used both in browsers and native desktop applications. It is an interesting candidate for a future rendering backend in Inviwo, particularly because of its support for compute shaders on macOS and the possibility of sharing rendering code between desktop and web applications.

## 1. WebGPU vs OpenGL

WebGPU has a programming model closer to Vulkan, Direct3D 12 and Metal, while retaining a higher level of abstraction.

| Feature | OpenGL | WebGL 2 | WebGPU |
|---|---|---|---|
| Programming model | State machine | State machine | Explicit pipelines |
| Shader language | GLSL | GLSL ES | WGSL |
| Vertex shaders | ✅ | ✅ | ✅ |
| Fragment shaders | ✅ | ✅ | ✅ |
| Compute shaders | 4.3+ | ❌ | ✅ |
| Geometry shaders | ✅ | ❌ | ❌ |
| Tessellation shaders | ✅ | ❌ | ❌ |
| Storage buffers | 4.3+ | ❌ | ✅ |
| Storage textures | 4.2+ | ❌ | ✅ |
| 3D textures | ✅ | ✅ | ✅ |
| Explicit command buffers | ❌ | ❌ | ✅ |
| Native desktop | ✅ | — | ✅ |
| Browser | — | ✅ | ✅ |
| Compute on macOS | ❌ | ❌ | ✅ |

WebGPU handles much of the synchronization and memory management that would otherwise be required when using Vulkan directly.

### Architecture

```mermaid
flowchart TD
    A[Inviwo C++ WebGPU module]
    A --> B[Native Dawn]
    A --> C[Emscripten / WebAssembly]
    C --> D[Browser WebGPU]
    B --> E[Direct3D 12]
    B --> F[Metal]
    B --> G[Vulkan]
    B --> H[OpenGL]
    E --> I[Windows]
    F --> J[macOS]
    G --> K[Linux / Windows]
```

The same rendering algorithms, WGSL shaders and much of the C++ rendering code can be shared across these platforms.

## 2. Implementations and maturity

WebGPU is developed through the W3C with contributions from Google, Apple, Mozilla, Intel and Microsoft.

| Implementation | Developer | Language | Used by |
|---|---|---|---|
| [Dawn](https://github.com/google/dawn) | Google / Chromium | C++ | Chrome, Edge |
| [wgpu](https://github.com/gfx-rs/wgpu) | gfx-rs | Rust | Firefox, Bevy |
| [wgpu-native](https://github.com/gfx-rs/wgpu-native) | gfx-rs | Rust with C API | Native applications |
| WebKit WebGPU | Apple | C++ / Objective-C++ | Safari |
| [Emdawnwebgpu](https://github.com/google/dawn/tree/main/src/emdawnwebgpu) | Google | C/C++ bindings | Emscripten |

WebGPU has shipped in all major browser families. VTK also has a WebGPU rendering backend, although its native Dawn integration is still classified as highly experimental. [web.dev](https://web.dev/blog/webgpu-supported-major-browsers?utm_source=chatgpt.com)

**My assessment**

| Area | Maturity |
|---|---|
| WebGPU standard and ecosystem | High |
| Long-term viability | High |
| Dawn rendering implementation | High |
| Native C API stability | Relatively high |
| Dawn C++ wrapper stability | Moderate |
| Scientific visualization adoption | Emerging |
| OpenGL interoperability | Limited |

Dawn would be my first choice for a C++ project like Inviwo.

## 3. Dependency and build integration

Dawn is available through vcpkg and supports CMake directly.

**vcpkg.json**

```json
{
    "dependencies": [
        "dawn"
    ]
}
```

**CMakeLists.txt**

```cmake
find_package(Dawn CONFIG REQUIRED)

target_link_libraries(${target}
    PRIVATE dawn::webgpu_dawn
)
```

**C++**

```cpp
#include <webgpu/webgpu_cpp.h>
```

The vcpkg port supports individually selectable features.

| Feature | Purpose |
|---|---|
| `d3d12` | Direct3D 12 |
| `d3d11` | Direct3D 11 |
| `metal` | Apple Metal |
| `vulkan` | Vulkan |
| `gl` | Desktop OpenGL |
| `gles` | OpenGL ES |
| `wayland` | Wayland integration |
| `x11` | X11 integration |
| `tint-tools` | Standalone shader compiler tools |

Dawn includes its own shader compiler, **Tint**, which translates WGSL into backend-specific shader languages.

### Dependency size

Google's compressed prebuilt packages from December 2026 give an indication of the dependency size.

| Platform | Release | Debug |
|---|---:|---:|
| macOS | 11.3 MB | 237 MB |
| Linux | 24.5 MB | 621 MB |
| Windows | 104 MB | 285 MB |

These are download sizes. Actual installation size and application distribution overhead depend on build configuration and linkage. [github.com](https://github.com/google/dawn/releases?utm_source=chatgpt.com)

## 4. Programming model

Moving from OpenGL to WebGPU requires a substantial rewrite of the rendering infrastructure.

| OpenGL | WebGPU |
|---|---|
| OpenGL context | `Device` |
| GPU selection | `Adapter` |
| Shader program | `ShaderModule` + `RenderPipeline` |
| VAO | Vertex buffer layouts and bindings |
| VBO / SSBO / UBO | `Buffer` with usage flags |
| Texture | `Texture` + `TextureView` |
| Sampler object | `Sampler` |
| Texture units | Bind group entries |
| Uniform bindings | Bind groups |
| FBO | Render pass attachments |
| `glDrawArrays()` | `RenderPassEncoder::Draw()` |
| `glDispatchCompute()` | `ComputePassEncoder::DispatchWorkgroups()` |
| Implicit command stream | `CommandEncoder` |
| Command execution | `Queue::Submit()` |

### Typical rendering workflow

```mermaid
flowchart TD
    A[Instance] --> B[Adapter]
    B --> C[Device]
    C --> D[Buffers and textures]
    C --> E[Shader modules]
    C --> F[Command encoder]
    D --> G[Bind groups]
    E --> H[Render or compute pipeline]
    G --> I[Render or compute pass]
    H --> I
    F --> I
    I --> J[Command buffer]
    J --> K[Queue submission]
    K --> L[GPU execution]
```

An important architectural difference for Inviwo is that WebGPU pipelines encapsulate much of the state currently managed dynamically through OpenGL state changes.

## 5. GLSL vs WGSL

The mathematical operations are very similar. Most visualization algorithms should translate relatively directly.

### Numeric types

| GLSL | WGSL | Availability |
|---|---|---|
| `bool` | `bool` | Core |
| `int` | `i32` | Core |
| `uint` | `u32` | Core |
| `float` | `f32` | Core |
| `float16_t` | `f16` | Optional |
| `double` | — | Unsupported |
| `int64_t` | — | Unsupported |
| `int16_t` | — | Unsupported |
| `int8_t` | — | Unsupported |
| `vec3` | `vec3f` | Core |
| `ivec3` | `vec3i` | Core |
| `uvec3` | `vec3u` | Core |
| `mat3` | `mat3x3f` | Core |
| `mat4` | `mat4x4f` | Core |
| `dvec3` | — | Unsupported |

Both use column-major matrices and support vector swizzling.

### Language differences

| Feature | GLSL | WGSL |
|---|---|---|
| Preprocessor | ✅ | ❌ |
| User-defined function overloading | ✅ | ❌ |
| Structs | ✅ | ✅ |
| Arrays | ✅ | ✅ |
| Runtime-sized storage arrays | ✅ | ✅ |
| Explicit pointers | Limited | ✅ Restricted |
| Pipeline specialization constants | Limited in conventional OpenGL | `override` |
| Multiple shader stages in one module | Separate shader objects | ✅ |

The lack of a preprocessor is particularly relevant to Inviwo's current shader specialization and shader resource system.

### Example of volume sampling

**GLSL**

```glsl
uniform sampler3D volume;

float density(vec3 pos) {
    return textureLod(volume, pos, 0.0).r;
}
```

**WGSL**

```wgsl
@group(0) @binding(0)
var volume: texture_3d<f32>;

@group(0) @binding(1)
var volumeSampler: sampler;

fn density(pos: vec3f) -> f32 {
    return textureSampleLevel(
        volume, volumeSampler, pos, 0.0
    ).r;
}
```

Both support hardware trilinear interpolation. Explicit mip-level selection is particularly useful in raycasting loops with early ray termination.

## 6. Texture formats

WebGPU supports most of the texture formats relevant to scientific visualization, with some important limitations.

### Scalar textures

| OpenGL | WebGPU | Bits/voxel | Linear filtering |
|---|---|---:|---|
| `GL_R8` | `r8unorm` | 8 | ✅ |
| `GL_R8_SNORM` | `r8snorm` | 8 | ✅ |
| `GL_R8UI` | `r8uint` | 8 | ❌ |
| `GL_R8I` | `r8sint` | 8 | ❌ |
| `GL_R16` | `r16unorm` | 16 | Optional tier 1 |
| `GL_R16_SNORM` | `r16snorm` | 16 | Optional tier 1 |
| `GL_R16UI` | `r16uint` | 16 | ❌ |
| `GL_R16I` | `r16sint` | 16 | ❌ |
| `GL_R16F` | `r16float` | 16 | ✅ |
| `GL_R32F` | `r32float` | 32 | Optional |
| `GL_R32UI` | `r32uint` | 32 | ❌ |
| `GL_R32I` | `r32sint` | 32 | ❌ |

Storage texture access for compute shader writes has additional per-format requirements.

### Multichannel textures

| Channels | OpenGL | WebGPU |
|---|---|---|
| R | ✅ | ✅ |
| RG | ✅ | ✅ |
| RGB | ✅ | Limited to specialized formats |
| RGBA | ✅ | ✅ |

The lack of ordinary three-component texture formats is relevant for vector fields in Inviwo.

For example, `RGB32F` would typically need to become `RGBA32F`, increasing the nominal storage requirement by 33%. Some OpenGL implementations already pad RGB textures internally.

### Texture storage vs shader types

As in OpenGL, texture storage precision and shader arithmetic precision are independent.

```mermaid
flowchart LR
    A[r8unorm] --> D["texture_3d&lt;f32&gt;"]
    B[r16float] --> D
    C[r32float] --> D
    D --> E[f32 shader arithmetic]
```

An `r16float` texture can be sampled using `f32` arithmetic without enabling `shader-f16`.

## 7. Optional features

WebGPU calls additional capabilities **optional features**, similar to OpenGL extensions.

They must be explicitly requested during device creation.

Approximate availability based on Web3D Survey browser reports in December 2026.

| Feature | Purpose | Availability |
|---|---|---:|
| `timestamp-query` | GPU performance measurements | 99% |
| `shader-f16` | Half-precision arithmetic | 94% |
| `float32-blendable` | FP32 blending | 94% |
| `texture-formats-tier1` | Additional formats including normalized 16-bit | 93% |
| `float32-filterable` | FP32 linear filtering | 92% |
| `texture-compression-bc` | BC compression | 87% |
| `texture-compression-bc-sliced-3d` | BC compressed volumes | 86% |
| `texture-formats-tier2` | Additional storage texture access | 85% |
| `subgroups` | GPU subgroup operations | 67% |
| `texture-compression-astc-sliced-3d` | ASTC compressed volumes | 46% |

These percentages describe the survey sample. Native Dawn availability depends on the backend, GPU and driver. [web3dsurvey.com](https://web3dsurvey.com/webgpu?utm_source=chatgpt.com)

### Querying features in Dawn

```cpp
using Feature = wgpu::FeatureName;

bool normalized16 =
    adapter.HasFeature(Feature::TextureFormatsTier1);

bool filterable32 =
    adapter.HasFeature(Feature::Float32Filterable);

bool compressed3D =
    adapter.HasFeature(Feature::TextureCompressionBCSliced3D);
```

WebGPU also exposes numeric **limits**, similar to OpenGL's `glGetIntegerv()` queries.

## 8. Texture compression and volume memory

WebGPU has explicit support for compressed 3D textures through optional features.

| Compression | Channels | Bits/voxel | Suitable for |
|---|---:|---:|---|
| BC4 | 1 | 4 | Scalar volumes |
| BC5 | 2 | 8 | Two-component fields |
| BC6H | 3 | 8 | HDR vector/color data |
| BC7 | 4 | 8 | Color volumes |
| ASTC | Up to 4 | Variable | Primarily mobile and Apple GPUs |

BC and ASTC sliced 3D compression operate on individual 2D slices while preserving the 3D texture sampling interface.

### GPU memory requirements

Base mip level, excluding allocation overhead.

| Format | 512³ | 1024³ | 2048³ |
|---|---:|---:|---:|
| BC4 | 64 MiB | 512 MiB | 4 GiB |
| R8 | 128 MiB | 1 GiB | 8 GiB |
| R16F | 256 MiB | 2 GiB | 16 GiB |
| R32F | 512 MiB | 4 GiB | 32 GiB |
| RG16F | 512 MiB | 4 GiB | 32 GiB |
| RGBA16F | 1 GiB | 8 GiB | 64 GiB |
| RGBA32F | 2 GiB | 16 GiB | 128 GiB |

BC4 is particularly interesting for large scalar datasets where lossy compression is acceptable.

## 9. OpenGL interoperability

**This is probably the biggest obstacle to an incremental migration of Inviwo.**

Dawn supports externally allocated shared texture memory through platform-specific mechanisms.

| Platform | Sharing mechanism |
|---|---|
| Windows | DXGI shared handles |
| Linux | DMA-BUF / opaque file descriptors |
| macOS | IOSurface |

However, Dawn's `SharedTextureMemory` currently imposes the following restrictions.

- 2D textures only.
- Single mip level.
- Single array layer.
- Single sample.

Consequently, its standard sharing mechanism cannot directly share existing OpenGL 3D volume textures. [dawn.googlesource.com](https://dawn.googlesource.com/dawn/%2B/refs/heads/main/docs/dawn/features/shared_texture_memory.md?utm_source=chatgpt.com)

Potential approaches include the following.

| Approach | Additional volume memory | Complexity |
|---|---:|---|
| CPU-mediated conversion with both representations resident | 100% | Low |
| Keep only one representation resident | Minimal steady-state duplication | Moderate |
| Shared external 2D texture atlases | Potentially minimal | High |
| wgpu-hal wrapping native GL textures | Potentially zero | High |
| Vulkan external memory interoperability | Potentially zero | Very high |
| Entire volume-processing pipeline in WebGPU | Zero duplication required | Large migration |

The backend-specific zero-copy approaches still require practical verification.

## 10. Possible Inviwo architecture

Inviwo's existing representation system is well suited to introducing an additional GPU backend.

```mermaid
flowchart TD
    V[Volume] --> R[VolumeRAM]
    V --> G[VolumeGL]
    V --> W[VolumeWebGPU]

    R <-->|Upload / Download| G
    R <-->|Upload / Download| W
    G <-.->|Limited interoperability| W

    G --> GP[Existing OpenGL processors]
    W --> WP[WebGPU processors]
```

Potential new representations and abstractions would include:

| Existing | Proposed |
|---|---|
| `VolumeGL` | `VolumeWebGPU` |
| `LayerGL` | `LayerWebGPU` |
| `BufferGL` | `BufferWebGPU` |
| `ImageGL` | `ImageWebGPU` |
| `Shader` | WebGPU shader module |
| `Texture3D` | WebGPU texture wrapper |
| `FrameBufferObject` | Render pass abstraction |
| `RenderContext` | WebGPU device management |

Most CPU-side infrastructure could be retained, including the processor network, properties, ports, data structures, GLM mathematics, serialization and Qt GUI.

## 11. Overall assessment for Inviwo

| Advantages | Disadvantages |
|---|---|
| Compute shaders on macOS | Substantial rendering rewrite |
| Modern GPU programming model | Existing GLSL shaders require porting |
| Native and browser deployment | Limited OpenGL interoperability |
| Cross-platform graphics abstraction | No double-precision shader arithmetic |
| Strong industry backing | No geometry or tessellation shaders |
| Explicit resource management | Limited three-channel texture formats |
| Hardware-accelerated volume sampling | Some important formats require optional features |
| CMake and vcpkg integration | Native C++ API still evolving |
| Reduced reliance on deprecated macOS OpenGL | Additional dependencies and build time |

### My recommendation

I would consider WebGPU a strong candidate for a **long-term rendering backend for Inviwo**, introduced as a separate optional module.

I would start with the following milestones.

1. Integrate Dawn through vcpkg and CMake.
2. Implement headless device creation and capability reporting.
3. Implement `VolumeWebGPU`, `LayerWebGPU` and `BufferWebGPU`.
4. Implement a compute-based volume processor.
5. Implement a volume raycaster.
6. Investigate zero-copy 3D texture interoperability.
7. Evaluate Qt canvas integration and WebAssembly deployment.

The two most important questions to resolve before committing to a larger migration are **3D texture interoperability** and **how to replace Inviwo's existing GLSL shader specialization infrastructure**.

### References

- [WebGPU specification](https://www.w3.org/TR/webgpu/)
- [WGSL specification](https://www.w3.org/TR/WGSL/)
- [Dawn repository](https://github.com/google/dawn)
- [Dawn CMake quickstart](https://dawn.googlesource.com/dawn/+/refs/heads/main/docs/quickstart-cmake.md)
- [Dawn vcpkg package](https://vcpkg.io/en/package/dawn.html)
- [Dawn shared texture memory](https://dawn.googlesource.com/dawn/+/refs/heads/main/docs/dawn/features/shared_texture_memory.md)
- [WebGPU feature availability statistics](https://web3dsurvey.com/webgpu)
- [VTK WebGPU backend](https://docs.vtk.org/en/latest/modules/vtk-modules/Rendering/WebGPU/README.html)