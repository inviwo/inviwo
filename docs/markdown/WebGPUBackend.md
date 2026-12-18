# A WebGPU backend for Inviwo

**Design and implementation plan** · Reference snapshot `d5ad180c53` · Companion to
the local WebGPU overview in `webgpu.md`.

**Implementation status.** The [WebGPU module](../../modules/webgpu/readme.md)
implements the [native foundation](#phase-1-results) and
[data transfers](#phase-2-results). It exposes
the device through [`webgpu::Runtime`](../../modules/webgpu/include/inviwo/webgpu/webgpuruntime.h)
and exercises synchronous compute in a headless test. The
[BaseWebGPU module](../../modules/basewebgpu/readme.md) implements
[volume compute](#phase-3-results) and
[offscreen rendering](#phase-4-results). [Mesh drawing](#phase-5b-results)
uses a direct WebGPU drawer. The optional
[WebGPUQt module](../../modules/webgpuqt/readme.md) provides
[native macOS presentation](#phase-5a-results).
The [WebAssembly viewers and network editor](../../apps/inviwo_webminimum/README.md)
run self-contained networks on one HTML canvas.
The [first common workflows](#phase-6-common-workflows) include four self-contained
examples, image processing and interactive views. BaseWebGPU now registers
44 experimental processors. The [processor regressions](#processor-regressions)
cover all 44 and the WebGPU canvas.
The inventory below describes the wider migration. A registration can still
have a smaller supported feature set than its BaseGL counterpart.

To try the native backend, [build the macOS editor](#build-and-distribution)
and open [Tornado speed](../../modules/basewebgpu/data/workspaces/webgpu-tornado.inv).
The example generates its own 96³ vector field. Rotate the camera on the
canvas or change the transfer function on the analytic raycaster.
In [Tornado speed and axial slice](../../modules/basewebgpu/data/workspaces/webgpu-tornado-views.inv),
drag in the left pane to rotate the volume and scroll over the right pane to
step through the slices. In [Tornado comparison](../../modules/basewebgpu/data/workspaces/webgpu-tornado-compare.inv),
drag the divider to compare color and grayscale, then scroll inside the inset.
In [Tornado and linked slices](../../modules/basewebgpu/data/workspaces/webgpu-tornado-slices.inv),
click in any slice to move the crosshairs in all three planes.

## Recommendation

Add two opt-in modules. **WebGPU** owns the device, representations, transfers and
rendering primitives. **BaseWebGPU** implements processors on the existing Inviwo ports.
Start with native Dawn on macOS and exercise both compute and rendering before scaling
up the port. Keep OpenGL available in the same process and in existing workspaces.

The first useful network is a vector field rendered without pulling the intermediate
scalar volume back to the CPU.

```mermaid
flowchart LR
    A["Volume source · RAM"] -->|one upload| B["Vector magnitude · compute"]
    B -->|Float32 volume| C["Analytic raycaster · render"]
    C -->|Image| D["Background"]
    D -->|selected layer| E["WebGPU canvas"]
    D -.->|explicit readback| F["RAM image writer"]
    D -.->|via RAM| G["Existing GL canvas"]
```

Use the writer for headless comparison first. The GL canvas is a useful compatibility
test. A native WebGPU canvas is the way to measure interactive performance without an
image download every frame. For scalar sources, bypass vector magnitude. The analytic
raycaster intersects the volume box directly, so this first network needs neither a
mesh renderer nor entry/exit images.

**Two questions determine whether to expand the effort.**

1. Can a realistic network stay on one device? Measure transfer count, bytes, stalls
   and peak memory for the network above, then repeat with a GL volume processor
   inserted. Keep the high-volume part on one backend. Treat native sharing as a
   separate experiment with a measurable benefit.
2. Can Inviwo still specialize shaders without losing composability? Implement an
   analytic raycaster and a proxy-geometry raycaster with the same WGSL sampling,
   classification and compositing functions. Change the ray setup, transfer function,
   lighting and optional background independently. Measure rebuilds and verify error
   locations after a shader edit.

### Reading guide

- For backend authors, start with [module boundaries](#module-boundaries),
  [device execution](#backend-objects-and-execution) and [data transfers](#data-and-transfers).
- For renderer authors, see [shader design](#shader-design) and
  [rendering and presentation](#rendering-and-presentation).
- The [processor migration](#processor-migration) covers
  [15 volume operations](#volume-processing), [36 layer, image and layout processors](#layers-images-and-layout),
  [19 mesh and interaction processors](#meshes-glyphs-and-interaction) and
  [21 slice and raycasting processors](#slices-entryexit-and-raycasting).
- For implementation order and acceptance criteria, see
  [delivery and validation](#delivery-and-validation).

## Module boundaries

The [OpenGL registration code](../../modules/opengl/src/openglmodule.cpp) is the
starting point for the low-level module. The [BaseGL constructor](../../modules/basegl/src/baseglmodule.cpp)
registers processor types, properties and visualizers separately. Preserve that division.

| Proposed module | Dependencies beyond core | Responsibilities |
|---|---|---|
| `modules/webgpu` | Native Dawn behind a private adapter | `WebGPUModule`, settings and capabilities, device and queue, resource and pipeline caches, WGSL library, data representations, RAM converters, image and mesh commands, `CanvasProcessorWebGPU` and presentation logic independent of a window system. Headless use requires no surface. |
| `modules/basewebgpu` | `InviwoWebGPUModule`, `InviwoBaseModule`, `InviwoBrushingAndLinkingModule` when needed | Reuse Base sources, geometry and volume caching. Own processor bases, algorithms, raycasting components, WGSL resources, workspace versions and visualizers. |
| `modules/webgpuqt` | `InviwoWebGPUModule`, `InviwoQtWidgetsModule` | A native Qt surface, event translation and widget registration for the WebGPU canvas. Add a WGSL editor with its own property semantics when shader processors arrive. |
| Optional later integrations | Each depends on WebGPU and its own host | A GLFW surface for a small native app, a browser host, or a separately enabled GL sharing experiment. Keep platform handles and GL includes here. |

The [OpenGLQt](../../modules/openglqt/src/openglqtmodule.cpp) and
[GLFW](../../modules/glfw/src/glfwmodule.cpp) modules supply a default GL context.
[OpenCL](../../modules/opencl/depends.cmake) also requires `OpenGLSupplier`. WebGPU
should neither satisfy that alias nor install a default `RenderContext`. This permits
headless compute and avoids competing with the active GL supplier. A WebGPU GLFW host
would need a window created without a GL client API and coordinated ownership of GLFW.

[BaseGL's dependencies](../../modules/basegl/depends.cmake) include
[FontRendering](../../modules/fontrendering/depends.cmake), which pulls in OpenGL.
Keep labels out of the first renderers. For layout text and glyph labels, extract CPU
font metrics and rasterization into a shared dependency, then upload an atlas per
backend. Similarly, share line settings, splitter state, gizmo data and interaction
math only after isolating their GL rendering code. Register each shared property or
port type exactly once. Preserve its serialized identifier and test old workspaces
before moving ownership.

### Build and distribution

The local `web` **configure** preset selects native Ninja, `RelWithDebInfo`, shared
libraries and vcpkg with `python;qt`. It enables existing GL modules and writes to
`../builds/web`. There is no matching build preset. Use these commands from
the worktree root for the desktop editor and all three WebGPU modules.
Keep the feature and module overrides when reconfiguring.

```sh
cmake --preset web -DVCPKG_MANIFEST_FEATURES='python;qt;webgpu' \
    -DIVW_MODULE_WEBGPU=ON -DIVW_MODULE_BASEWEBGPU=ON -DIVW_MODULE_WEBGPUQT=ON
cmake --build ../builds/web --parallel 3 --target inviwo \
    inviwo-unittests-core inviwo-unittests-base inviwo-unittests-opengl \
    inviwo-unittests-webgpu inviwo-integrationtests-webgpu \
    inviwo-unittests-basewebgpu inviwo-integrationtests-basewebgpu \
    inviwo-integrationtests-webgpuqt
IVW_WEBGPU_REQUIRE_ADAPTER=1 ctest --test-dir ../builds/web \
    -R '^(inviwo-unittests-(core|base|opengl)|.*webgpu(qt)?|inviwo-integrationtests-macos-bundle)$' \
    --no-tests=error --output-on-failure --timeout 120
```

The Qt tests briefly open windows. Set `IVW_WEBGPU_TORNADO_PNG`,
`IVW_WEBGPU_VIEWS_PNG`, `IVW_WEBGPU_COMPARE_PNG` and `IVW_WEBGPU_SLICES_PNG`
to absolute file paths to keep the exported frames.
The default configuration
uses editable WGSL files. Set `IVW_CFG_EMBED_SHADERS=ON` at configure time
to package the shader sources in the module.

On macOS, the shared editor and module libraries resolve Qt and FFmpeg
through their build RPATHs. vcpkg's app-local script rewrites the executable
alone, causing duplicate libraries at startup, so the shared macOS build
disables that step. [Qt deployment](../../cmake/globalutils.cmake) copies
the matching plugins to `Contents/PlugIns` and includes a relative
[`qt.conf`](../../resources/inviwo/qt.conf) in `Contents/Resources`.
The [bundle test](../../apps/inviwo/CMakeLists.txt) starts the editor with
`--version` and clears Qt plugin overrides to exercise Cocoa initialization.
The WebGPUQt tests use their own plugin path since they run outside the bundle.

1. The optional `webgpu` feature in [vcpkg.json](../../vcpkg.json) adds `dawn`.
   The local port exports
   `find_package(Dawn CONFIG REQUIRED)` and `dawn::webgpu_dawn`. Keep
   `<webgpu/webgpu_cpp.h>` in the WebGPU implementation. Export small Inviwo-owned
   handles, pass descriptors and binding helpers to processor modules. If a public
   header exposes Dawn types, revisit target visibility and the installed SDK together.
   See the [Dawn port](https://vcpkg.io/en/package/dawn.html) and
   [Dawn CMake guide](https://dawn.googlesource.com/dawn/+/refs/heads/main/docs/quickstart-cmake.md).
2. The [WebGPU CMake target](../../modules/webgpu/CMakeLists.txt) follows
   [OpenGL's module layout](../../modules/opengl/CMakeLists.txt). Dawn discovery
   happens only when WebGPU is enabled. Keep the BaseWebGPU switch
   separate and default-off. Test packaged shaders, licenses and dynamic
   libraries on a clean machine.
3. For the headless runtime alone, the following commands enable only the
   low-level WebGPU module from the three new modules.

```sh
cmake --preset web -DVCPKG_MANIFEST_FEATURES='python;qt;webgpu' \
    -DIVW_MODULE_WEBGPU=ON -DIVW_MODULE_BASEWEBGPU=OFF -DIVW_MODULE_WEBGPUQT=OFF
cmake --build ../builds/web --target inviwo-unittests-webgpu --parallel 4
IVW_WEBGPU_REQUIRE_ADAPTER=1 ctest --test-dir ../builds/web \
    -R '^inviwo-unittests-webgpu$' --no-tests=error -V
```

The first target is a native macOS/Metal build. Add Windows/D3D12 and Linux/Vulkan
checks early. A web deployment requires its own toolchain and host. The
[top-level CMake configuration](../../CMakeLists.txt) enables desktop apps and pulls
GLFW into integration tests. A small headless test executable should link only the
modules it exercises. A future GL-free distribution also needs a manifest and
application dependency audit, since the current manifest includes GL dependencies.

## Backend objects and execution

### What carries over from OpenGL

| Reference in `modules/opengl` | WebGPU design |
|---|---|
| `OpenGLModule`, `OpenGLCapabilities`, `OpenGLSettings` | Register a module-owned runtime, settings, capabilities, factories and converters. Report adapter, backend, enabled features and device limits. Keep the application usable if an adapter cannot be created. |
| `RenderContext` and a supplier's shared canvas | One runtime per application, initially one adapter, device and ordered queue, independent of the number of canvases. No current-context state. A surface is a presentation endpoint. |
| `BufferObject`, `BufferObjectArray` and observers | Typed buffer allocation with logical size, usages and generation. Build vertex layouts from mesh descriptors and bind buffers when encoding a draw. Rebuild cached bindings on replacement. |
| `TextureBase`, `Texture1D/2D/2DArray/3D`, `BufferTexture` | Texture allocation plus dimension-specific views and a separate sampler cache. Use a single-row 2D transfer-function texture and a read-only storage buffer for indexed tables. |
| `PixelUnpackBuffer` and texture upload/download | A transfer service for queue writes, chunked staging copies, mapped readback and completion tracking. |
| `GLFormats`, `StorageFormat` and `utilgl` range maps | A capability-aware format table and explicit data-to-shader conversion parameters. Logical data type, physical storage and sampling semantics are separate decisions. |
| `FrameBufferObject`, `RenderBufferObject` and GL state guards | Build pass attachments with explicit load, store and clear operations. Put blend, cull, topology and depth policy into immutable pipeline descriptors. Viewports and scissors belong to the pass. |
| `TextureUnitContainer`, `UniformTraits`, `Shader::setUniform` | A typed binding schema generates compatible WGSL declarations, bind group layouts, parameter packing and resource bindings. |
| `ShaderManager`, `ShaderObject`, `ShaderSegment`, `LineNumberResolver` | Module-scoped WGSL sources, dependencies, composition, source maps, compiler diagnostics and caches for shader modules and render/compute pipelines. |
| `SharedOpenGLResources`, `TextureQuadRenderer` and `ImageCompositor` | Device-owned copy, composite, clear, fallback and display pipelines. Generate a fullscreen triangle from the vertex index when no mesh is needed. |
| `MeshGL` and `MeshDrawerGL::DrawObject` | `MeshWebGPU` and a directly used `MeshDrawerWebGPU`, with explicit pass, pipeline and per-draw parameters. |
| `CanvasGL` and `CanvasProcessorGL` | Retain core canvas processing, resizing and events. Present the selected image layer to a surface in a final render pass. |
| `debugmessages`, `OpenGLException`, `ClockGL` | Error scopes and device callbacks, exceptions with processor and shader context, command labels, CPU timing and optional timestamp queries. |

### Device ownership and failures

- `WebGPUModule` owns a `webgpu::Runtime`. Inject a shared device state into factories,
  converters, resource pools and processors. Group representations obtain it from their
  children. Avoid globals that outlive the application. Scope all handles and caches
  to a device generation.
- Register `WebGPUSettings` and `WebGPUCapabilities` through `InviwoModule`.
  [ModuleManager](../../src/core/common/modulemanager.cpp) invokes
  `retrieveStaticInfo()` and `printInfo()` after constructing the modules.
  Keep processor constructors independent of device readiness. Report pending,
  ready, unavailable or lost status through the capability object. Combine device
  readiness with the normal inport checks using `ProcessorStatus`. When a request
  completes, update readiness and invalidate resources on the front thread.
- Request an adapter and device once. Default to the native backend and record the
  chosen adapter. Request only supported features and limits the implementation uses.
  Separate adapter support from what the device actually enabled. Check texture
  sizes, buffer and binding sizes, workgroup limits, offset alignment, sampled and
  storage bindings, vertex slots, attachment count and bytes per sample. Expose a
  mode that disables optional paths for testing.
- Use one native event pump for device requests, mappings, pipeline compilation and
  completion. Keep callbacks small. Store results in independent request state and
  wake waiters. Post network changes to Inviwo's front thread with a lifetime token.
  A headless host must make progress with no GUI. Use `ProcessEvents` or the
  appropriate `WaitAny` mode for the pinned API. Timed waits require instance
  support. See [native asynchronous operations](https://webgpu-native.github.io/webgpu-headers/Asynchronous-Operations.html).
- Record labels for module, processor, pass, resource and shader variant. Capture
  validation, allocation and compilation errors and surface a processor-specific
  diagnostic. On loss, stop submissions, fail outstanding requests, disable affected
  processors and discard caches. Check generation on every handle access, including
  converter reads. A core representation can still be marked valid after device loss.
- For the first release, require reopening the affected network with a fresh runtime
  after loss. For automatic recovery later, remove stale representations on the
  owner thread where another valid copy exists, upload again and invalidate dependent
  resources. Recompute GPU-only outputs from upstream data. Report unrecoverable
  inputs. Never manufacture an empty replacement as valid data.
- Tear down widgets and observers, stop accepting work, complete or cancel requests,
  retire in-flight allocations, then release device state and instance. Test network
  deletion, module unload and repeated application creation with callbacks pending.
  Prevent unloading code while its callbacks or representations are live.

### One evaluation step

The [network evaluator](../../src/core/network/processornetworkevaluator.cpp) calls
`initializeResources()` on `InvalidResources` before changed inport callbacks. It then
calls `process()` and marks a still-ready processor valid. This order matters for
pipelines that depend on the input format. See [invalidation and evaluation](InvalidationAndEvaluation.md).

1. In `initializeResources()` prepare WGSL dependencies, fixed layouts and known
   variants. Mark source edits and structural property changes `InvalidResources`.
   Use `InvalidOutput` for parameter changes such as camera motion or a threshold.
2. In `process()` inspect current inputs, derive the output configuration and check
   the final pipeline key. A change of input format, mesh layout, attachment set
   or optional port can require a different pipeline even on an ordinary input change.
   Validate the plan before taking an editable output.
3. Acquire inputs and an independent output. Pack uniforms, encode all passes of
   this processor into one command buffer and submit before publishing its output.
   A subsequent consumer on that queue can use the result immediately in its own
   commands. This keeps the current evaluation contract without a GPU wait per node.
4. Serialize queue writes and submissions. Keep uniform slices distinct until their
   last use, including multiple draws in a single submission. Retain staging buffers,
   replaced resources and pooled outputs until their submission completes and no
   external user still owns them. Bound pools and outstanding transfers. Revisit
   batching across processors only if measured submission overhead justifies it.
5. For a required CPU result such as a computed data range, finish the relevant
   readback before publishing the metadata, or explicitly defer publication using
   `PoolProcessor` and `newResults()`. Discard obsolete completions by request
   generation. A callback calling `setData()` alone cannot reliably wake consumers.

## Data and transfers

### Two different extension mechanisms

[Core representation registration](../../src/core/datastructures/representationutil.cpp)
installs factories with RAM defaults and converters from disk. Extend those factories.
The [Data implementation](../../include/inviwo/core/datastructures/data.h) and
[DataGroup implementation](../../include/inviwo/core/datastructures/datagroup.h)
require different registration and ownership strategies.

| Core owner | GL reference | Proposed representation and contract |
|---|---|---|
| `BufferBase` | [BufferGL](../../modules/opengl/src/buffer/buffergl.cpp) | `BufferWebGPU : BufferRepresentation`. Preserve format, element count, usage and data/index target. Keep padded allocation size separate from logical size. Implement resizing, deep clone, type index and resource metadata. |
| `Layer` | [LayerGL](../../modules/opengl/src/image/layergl.cpp) | `LayerWebGPU : LayerRepresentation`. Preserve layer type, dimensions, format, swizzle, interpolation and 2D wrapping. Implement `copyRepresentationsTo` including resizing. |
| `Volume` | [VolumeGL](../../modules/opengl/include/modules/opengl/volume/volumegl.h) | `VolumeWebGPU : VolumeRepresentation`. Same sampling contract in 3D. Add `kind::WebGPU` and `representation_traits<Volume, kind::WebGPU>` for `Volume::getRep`. Keep axes, basis, offset, world transform and `DataMapper` on the owner. |
| `Image` | [ImageGL](../../modules/opengl/src/image/imagegl.cpp) | `ImageWebGPU : ImageRepresentation`. Group views of all color layers, depth and picking. Implement validity, dimensions, copy/resize, priority and synchronous `readPixel`. |
| `Mesh` | [MeshGL](../../modules/opengl/src/geometry/meshgl.cpp) | `MeshWebGPU : MeshRepresentation`. Group vertex buffers by semantic and location, retain each index buffer with its `MeshInfo` and preserve default draw information for unindexed meshes. |

**For the first three**, register three `RepresentationFactoryObjectTemplate`
specializations and six conversions, one in each direction between RAM and WebGPU
for each type. Follow the [volume converters](../../modules/opengl/src/volume/volumeglconverter.cpp).
Factories create empty GPU storage from owner metadata on first request. Implement
both `createFrom` and `update`. Reuse an allocation only when physical format,
extent, usages and generation match. Replacing it invalidates cached views and bind
groups. Clone the actual contents into independent storage. A deep clone must survive
an edit to its source.

**For Image and Mesh**, provide default constructors, `clone`, `getTypeIndex`,
`isValid` and `update(bool editable)`. `DataGroup` constructs the requested type,
sets its owner and calls `update` on every access. Reacquire child representations
with the matching const or editable accessor. Check index buffers as well as vertex
buffers. Refresh changed layer counts and dimensions. Clone a group without pointers
into the old owner, since the owner's children can still be under construction.
There are no Image or Mesh converter pairs to register.

### Validity and mixed networks

- `getRepresentation<T>()` returns a valid cached representation, creates the
  requested type directly on an empty owner when supported, or converts from
  `lastValidRepresentation_`. Even a const lookup can change the last valid
  lossless source. `hasRepresentation` only checks presence.
- `getEditableRepresentation<T>()` invalidates the other copies and promotes the
  selected one to authoritative, clearing its lossy flag. Request it before **every**
  write to recycled storage. Never write into a const input, or fetch an editable
  representation merely to bind a texture for reading. If encoding fails, discard
  the new output and keep incomplete data off the outport.
- Start with lossless authoritative copies. [GL's storage policy](../../modules/opengl/src/storageformat.cpp)
  distinguishes requested precision from storage. Keep any future compressed or
  reduced-precision sampling cache explicitly opt-in and read-only. Mark lossy
  conversions on creation and update. Prevent accidental promotion through editing
  or removal of the last exact source. A separate derived sampling cache is safer
  when this cannot be enforced.
- The [converter factory](../../include/inviwo/core/datastructures/representationconverterfactory.h)
  chooses and caches paths by converter steps. The six new edges enable
  `Disk → RAM → WebGPU` and, alongside OpenGL, `GL → RAM → WebGPU` and the reverse.
  The conversion loop can update an existing intermediate RAM copy even when it
  was valid. Trace actual transfers, especially when two consumers request different
  backends from the same source. Existing GL conversions still require a valid GL
  context on the calling thread.
- Native RAM access remains synchronous. Upload with queue writes for small data or
  staged copies for large data. For readback, submit a copy to a `COPY_DST | MAP_READ`
  buffer, await that mapping, unpack into the destination, unmap and recycle.
  Converters run under a data lock. Never wait for a task on the network thread
  or re-enter Inviwo evaluation to make mapping progress. Use the independent
  event pump and bounded failure handling. An asynchronous export or prefetch
  service can use the same primitives outside the converter contract.
- Keep GL sharing out of the default graph. Dawn's documented
  [shared texture memory](https://dawn.googlesource.com/dawn/+/refs/heads/main/docs/dawn/features/shared_texture_memory.md)
  accepts a single-sample 2D texture with one mip and one layer. This rules out
  direct import of an ordinary 3D GL volume through that API. A future IOSurface
  experiment should start with **one 2D presentation layer**, prove compatible
  allocation on both sides, explicit ownership transitions and fence handling,
  then measure end-to-end benefit. Preserve the RAM route for unsupported devices
  and resources. A direct converter would otherwise win by step count even for
  unsupported formats.

**Histogram readback.** The histogram helpers in
[Volume](../../src/core/datastructures/volume/volume.cpp) and
[Layer](../../src/core/datastructures/image/layer.cpp) acquire a shared RAM
representation while constructing their calculation callbacks. To keep the
magnitude output on the GPU, the WebGPU raycasters and Volume Slice bind their
transfer functions to the input port through
[`volumeTFData`](../../modules/webgpu/src/texturecompute.cpp). For Float32
and UInt8 WebGPU volumes a compute pass counts samples per channel. The editor
receives up to 2,048 bins plus underflow and overflow counts per channel
asynchronously. It uses the bin count percentiles for display. This path
does not compute full sample statistics. Volumes without a WebGPU representation
use the regular volume histogram.

### Format and sampling policy

Build one tested lookup keyed by `DataFormatId`, layer role, dimension, intended
usages and enabled features. Return the physical format, sample type, filtering
path, sampler kind, packing rules, conversion maps and legal copy, storage, rendering
and blending operations. Check each independently against the
[WebGPU format tables](https://www.w3.org/TR/webgpu/#texture-format-caps).
Use [GLFormats](../../modules/opengl/include/modules/opengl/glformats.h) and
[range conversion](../../modules/opengl/src/util/glformatutils.cpp) as behavioral references.

| Logical Inviwo data | First implementation | Fallback or constraint |
|---|---|---|
| UInt8 colors and scalar intensities | `rgba8unorm` and `r8unorm`, respectively | Preserve raw bytes on transfer. For exact label operations use integer loads and nearest access. Reproduce normalized sampling explicitly if backed by integers. |
| Int8, UInt16, Int16 | Integer storage with explicit conversion, or normalized formats for compatible sampling | Gate normalized 16-bit formats on `texture-formats-tier1`. Exercise signed minimum and maximum, symmetric normalization and user ranges. Implement manual linear interpolation where required. |
| Int32, UInt32 | Typed signed or unsigned integer textures, `textureLoad` | Preserve bits for labels and picking operations. An `f32` conversion can lose integer precision. |
| Float32 | `r32float`, `rg32float`, `rgba32float` | Use unfilterable-float layouts and explicit two-, four- or eight-tap interpolation as appropriate without `float32-filterable`. Test blending separately with `float32-blendable` or composite in a shader. |
| Three components | Pad texture data to four channels on upload and strip padding on download | Preserve the logical format and swizzle. Ignore padding in reductions and vector lengths. A three-component vertex buffer can still use a supported three-component vertex format. |
| Float64, Int64, UInt64 | Reject unsupported typed shader use with a useful diagnostic | Keep exact RAM data. Offer an explicit conversion processor if reduced precision is acceptable. Keep large world transforms in CPU double precision until packing. |
| Depth and picking | `depth32float` attachment and linear `rgba8unorm` picking target | Use the depth-specific transfers and byte-exact ID decoding below. Avoid blending, sRGB conversion and interpolated picking IDs. |

Use `COPY_SRC` and `COPY_DST` where transfers require them. Add `TEXTURE_BINDING`,
`STORAGE_BINDING` or `RENDER_ATTACHMENT` only for legal combinations. The default
factory has no per-pass usage parameter. Give common representations a documented
set of legal usages. A processor needing another usage should allocate a compatible
output or use temporary storage and convert on the GPU. For example, write a UInt8
mask by having each invocation pack four consecutive output bytes into one word,
pad each row and copy the buffer to an `r8unorm` volume. This avoids depending on
optional storage texture formats and avoids concurrent writes to the same word.

For each texture distinguish raw sampled values, normalized data, signed normalized
data and physical values. Mirror [sampler3d.glsl](../../modules/opengl/glsl/utils/sampler3d.glsl)
and [volume uniform traits](../../modules/opengl/include/modules/opengl/uniform/volumeuniforms.h).
Build the maps from `DataMapper` and the chosen storage. Carry dimensions, reciprocal
dimensions, transforms, units and gradient spacing. Apply swizzles explicitly and
deduplicate samplers by interpolation and wrapping. Manual interpolation must handle
texel centers, wrapping on every axis and boundary values. Reserve sRGB conversion
for an explicitly selected display transform.

### Memory and transfer budgets

For uncompressed texels an encoder buffer/texture copy uses a row pitch of
`alignUp(width × physicalBytesPerTexel, 256)` when a pitch is supplied. Set
`rowsPerImage` for multiple slices and unpack only logical texels. `writeTexture`
allows tight rows subject to the texel block constraints. Observe buffer copy,
mapping and dynamic-offset alignments separately. Split large transfers into
slabs within device limits. Staging a volume in pieces does not make an oversized
3D texture legal. Reject unsupported extents with the requested size and limit
until an explicit bricking strategy exists. See [WebGPU texture copies](https://www.w3.org/TR/webgpu/#copies).

A `512³` UInt16 volume is 256 MiB. RAM, GL and WebGPU copies can occupy 768 MiB
before staging. At that resolution a three-component Float32 field padded to RGBA
uses 2 GiB on the device, plus 512 MiB for scalar magnitude. A `1920 × 1080` RGBA8
presentation layer costs about 7.9 MiB per transfer. These estimates count only
payload bytes. Start interactive tests at `128³` or `256³` and log peak bytes,
uploads, downloads and waits. Keep only a bounded number of staging slabs and
scratch textures. Release unused caches before failing a large allocation.

Start with module counters and `updateResource(ResourceMeta)`. The
[core resource keys](../../include/inviwo/core/resourcemanager/resource.h) cover
RAM, GL and Python. Add a dedicated WebGPU key, bookkeeping and UI tests in a
separate core change once the allocation model is stable. Report the physical
storage cost separately from the logical data size.

## Shader design

### Compose functions and interfaces together

The [shader resource generator](../../cmake/compileresources.cmake) creates headers
under `glsl/` and its [template](../../cmake/templates/shader_resource_template.h)
includes the GL `ShaderManager`. Add a WGSL resource helper with the same
`IVW_CFG_EMBED_SHADERS` behavior. Use `getPath() / "wgsl"` initially, since
[ModulePath](../../src/core/common/inviwomodule.cpp) has GLSL and CL entries.
Package external files with `ivw_add_to_module_pack`. Embedded and file-backed
builds must produce identical source and keys. Move any proven common text-to-header
logic into a language-independent helper later.

1. Give each source a module-qualified key, content hash and dependency list.
   Support file, embedded and generated strings. Compose dependencies in stable
   order, detect cycles and duplicate symbols, and map emitted line spans back to
   the source file, component or property. Track reverse dependencies for reload.
2. A component declares its ports, properties, parameters, resources, required
   functions and contributions to the entry point. Assign deterministic binding
   numbers once from the complete interface. Generate the WGSL declarations and
   host layout from that same description. Reject conflicting sample types,
   access modes, stages and limits before pipeline creation.
3. Use uniforms for frequently changing values, WGSL `override` for selected
   pipeline-time constants, and source composition for interface or algorithm
   changes. For example, a threshold comparison can be a uniform enum and switch.
   A change from float sampling to integer loads changes both declarations and code.
   Reserve generated source for cases that benefit from a different program.
4. Compile ordinary WGSL functions and a small generated entry point. Surface
   compilation messages with the original location, processor, variant and generated
   text available for inspection. Replace a working pipeline only on success.
   A failed edit leaves the processor in a visible error state. Retain the last
   good preview only if its interface is still compatible.
5. The [WGSL language and layout rules](https://www.w3.org/TR/WGSL/) govern the
   interface. Use fixed-width fields, `u32` flags and explicit padding. A
   `mat3x3f` uses three columns spaced 16 bytes apart. A packed C++ `glm::mat3`
   can differ. Check offsets, size, array stride and device offset alignment.
   Test host packing by reading known parameters back through a shader.

Use up to four groups where the device permits, omitting unused entries. Group 0
holds frame, camera and output parameters. Group 1 holds processor parameters and
input resources. Group 2 holds optional features such as transfer functions, masks,
background or lighting. Group 3 holds writable compute outputs or per-draw data.
Render attachments belong to the pass. Specialize layouts to avoid consuming
bindings for every possible feature.

| Cached object | Key and invalidation |
|---|---|
| Shader module | Device generation and assembled source hash. Invalidate affected dependents on reload. |
| Layout | Group, binding, visibility, parameter size, resource kind, access, dimension, sample and sampler type. |
| Render pipeline | Shader modules, entry points, overrides and layout, vertex layout, topology and strip index format, winding/cull, targets, write masks, blend, depth/stencil and multisampling. |
| Compute pipeline | Shader module, entry point, layout and overrides including specialized workgroup size. |
| Bind group | Layout, concrete buffer ranges, samplers and view identities with allocation generations. Exclude dynamic offsets and parameter values. |

Bound the caches per device and log hits, misses, compile time and evictions. Moving a
camera or changing voxel values should not create new pipelines. A size change usually
replaces views and groups. A target format change selects a different pipeline.

### A raycaster as the design test

[ShaderComponentProcessorBase](../../modules/basegl/src/processors/shadercomponentprocessorbase.cpp)
collects ports and properties, builds priority-ordered segments and binds each
component during processing. Preserve that separation. Replace free-form edits to
the [GLSL raycaster template](../../modules/basegl/glsl/raycasting/raycaster-template.frag)
with named WGSL functions and generated calls. Define the data passed between
steps explicitly, for example `Ray`, `Sample` and `Accumulation` structures.

| Existing segment | Proposed work |
|---|---|
| Include and uniform | Collect shared math, the binding layout and typed parameter blocks. Initialize optional inputs or omit them from the variant. |
| Setup | Construct a camera ray and intersect a transformed unit box for the first analytic variant. A second implementation reads entry/exit positions, depths, picking and optional normals. Both return the same ray contract. |
| First | Compute a dimension-aware step, initialize the first half-step sample, previous scalar for iso crossings and background state. Handle no hit and camera-inside cases. |
| Loop | Transform sample position, sample, classify, compute gradients, shade, composite and track the first hit. Preserve the reference step correction and early exit. Use `textureSampleLevel` at explicit LOD or manual loads inside divergent loops. |
| Post | Composite background at the correct depth, reconstruct projected depth, select picking and emit color and `frag_depth`. Keep misses, opacity correction and clipping consistent across variants. |

Order contributions by stage and explicit dependencies with a stable tie breaker.
Require exactly one producer for each mandatory result. The
[analytic](../../modules/basegl/src/processors/raycasting/analyticvolumeraycaster.cpp)
and [standard](../../modules/basegl/src/processors/raycasting/standardvolumeraycaster.cpp)
constructors already share most components. First implement single-channel direct
volume rendering with a transfer function, then add lighting, isovalues, masks,
sample transforms and indicators. Build a test that swaps only the ray setup and
compares pixels away from the proxy silhouette. This is the point to stabilize
the component interface.

## Rendering and presentation

### Images, depth and picking

[Image](../../src/core/datastructures/image/image.cpp) normally creates Float32
depth and Vec4UInt8 picking. Preserve the first color target, optional picking and
additional color layers in a deterministic output layout. Match shader locations to
that layout. Check both `maxColorAttachments` and `maxColorAttachmentBytesPerSample`
using WebGPU's render-target costs. Split a pass or produce an auxiliary result
separately when several Float32 outputs and picking exceed the budget.

- Replace [target activation helpers](../../modules/opengl/src/texture/textureutils.cpp)
  with explicit clear, copy, load and store policies per attachment. A color-only
  image filter needs a defined policy for every other layer. Copy unaffected
  depth, picking and auxiliary colors for the ImageGLProcessor pattern. Use new
  resources or ping-pong passes for reads and writes to overlapping subresources.
- For compatible sizes and formats use a texture copy. For resampling use a
  fullscreen pass with the reference aspect policy, nearest picking and a defined
  depth rule. Use a single-sample target first. Match each processor's straight
  or premultiplied alpha convention and blend only the intended color outputs.
- Upload depth from RAM through an `r32float` input and a depth-writing pass.
  A direct buffer upload to `depth32float` is invalid. Use a legal whole-aspect
  copy for full readback, or load a pixel in a shader into a small buffer for
  queries. See [depth copy rules](https://www.w3.org/TR/webgpu/#depth-formats).
- Implement `readPixel` in core data units. [PickingController](../../src/core/interaction/pickingcontroller.cpp)
  checks alpha and passes byte-valued RGB to `PickingManager::colorToIndex`.
  Encode the existing color IDs exactly. Start with a synchronous single-pixel
  path, then cache completed depth and picking queries by frame, coordinate and
  layer. Never use a stale ID on press. Measure hover cost before considering an
  asynchronous change to the core event contract.
- [ImageCache](../../src/core/util/imagecache.cpp) clones, resizes and calls
  `Image::copyRepresentationsTo` for additional consumer sizes. The copy path
  considers shared group types in ascending numeric priority. `readPixel` favors
  valid groups, then smaller priorities. RAM uses 200 and GL 300. Start WebGPU
  at 350 to preserve existing choices for mixed images. A stale shared group can
  cause a conversion during generic copy. Use explicit WebGPU copies within
  processors and test generic resizing separately with mixed representations.
  Ensure outputs have a group representation before exposing them.

### Coordinates, drawing and the window

Keep Inviwo's data ordering. For offscreen images, row zero corresponds to the
bottom row in Inviwo. When using the existing GL-style camera matrices, transform
clip coordinates to `(x, -y, (z + w) / 2, w)` for offscreen geometry. This maps
the lower scene edge to texture row zero and the depth interval to `[0, 1]`.
Use matching inverse transforms for ray reconstruction. Fullscreen operations
address stored rows directly. Flip vertically at presentation to a top-left
surface. Keep 3D voxel order unchanged. Verify winding, mirrored models, corner
pixels, high-DPI pointer locations and the event depth conversion `2d − 1` used by
[CanvasGL](../../modules/opengl/src/canvasgl.cpp). See [WebGPU coordinates](https://www.w3.org/TR/webgpu/#coordinate-systems).

Follow [MeshRenderProcessorGL](../../modules/basegl/src/processors/meshrenderprocessorgl.cpp)
and [MeshDrawerGL](../../modules/opengl/src/rendering/meshdrawergl.cpp) directly.
The renderer chooses a pipeline using mesh requirements, pass attachments and
material state. `MeshDrawerWebGPU` takes the active render pass, binds vertex
and index buffers and emits draw, indexed and instanced commands. Support default
mesh info and several index buffers. Repack unsupported attributes, widen narrow
indices and convert fans, loops and adjacency into supported topologies. Use
instanced quads for wide points, explicit segment triangles for thick lines and
compute expansion for variable geometry. Cache derived buffers by input revision,
including edits that reuse the same allocation.

Use the [canvas and resize contract](CanvasRenderingAndResize.md).
`CanvasProcessorWebGPU` derives from `CanvasProcessor` with its own processor info.
The Qt module registers a `CanvasProcessorWidget` for that type. Keep widget metadata,
`ResizeEvent`, input groups, hidden evaluation, layer selection, saving and
`PickingController`. Implement the context-shaped methods required by
[Canvas](../../include/inviwo/core/util/canvas.h) locally. Activation and release
need no GL operations. A hidden canvas shares the device and has no surface.
Keep presentation and device creation independent.

Use a native Qt window with a platform-specific surface adapter, starting with
`CAMetalLayer` on macOS. Verify surface compatibility with the chosen adapter,
query supported formats and presentation modes, and configure at physical pixel
size. Acquire a fresh surface texture per frame, draw the selected layer, submit and
present. Skip zero-sized or hidden surfaces, retry a timeout on the next frame and
reconfigure or recreate an outdated or lost surface. Device loss follows the
runtime policy. Never publish a surface texture as an Inviwo image. See
[native surface management](https://webgpu-native.github.io/webgpu-headers/Surfaces.html).

## Processor migration

The inventory covers **91 registrations** in
[BaseGLModule](../../modules/basegl/src/baseglmodule.cpp), including the three
transform gizmo instantiations and both generations of raycasters. Rows group only
processors that share implementation work. Names identify existing C++ types.
The phase is the earliest proposed implementation, with parity checked separately.
Phases 1–2 establish the backend and data path. Phase 3 is volume compute, 4 is
offscreen rendering, 5 is mesh and presentation, 6 is wider coverage and 7 covers
specialized algorithms and programmable processors.

### Shared processor code

| Current implementation | Proposed BaseWebGPU abstraction |
|---|---|
| [LayerGLProcessor](../../modules/basegl/src/processors/layerprocessing/layerglprocessor.cpp) | `LayerWebGPUProcessor` preserves `enabled` pass-through, `outputConfig`, sampling state and ownership-aware reuse. A 2D pass writes one layer. |
| [ImageGLProcessor](../../modules/basegl/src/processors/imageprocessing/imageglprocessor.cpp) | `ImageWebGPUProcessor` keeps `inputImage` and `outputImage`, sizing policy, metadata, destination format and swizzle. Share a WGSL color function with the layer equivalent and manage all other attachments explicitly. |
| [VolumeGLProcessor](../../modules/basegl/src/processors/volumeprocessing/volumeglprocessor.cpp) | `VolumeWebGPUProcessor` derives a `VolumeConfig`, supports an optional input, reuses [VolumeReuseCache](../../modules/base/include/modules/base/datastructures/volumereusecache.h) and runs a bounded 3D compute dispatch. Replace layered geometry draws and the texture-to-FBO cache. |
| [DataMinMaxGL](../../modules/basegl/src/algorithm/dataminmaxgl.cpp), convolution, normalization and masks | Share reduction kernels, separable filtering where mathematically equivalent, ping-pong scratch storage and mapping helpers. Read back only final range values when required on the CPU. |
| [MeshShaderCache](../../modules/basegl/src/datastructures/meshshadercache.cpp) | Match mandatory and optional attributes against each `MeshInfo`. Use the resulting layout and feature set to select the pipeline. Retain per-mesh transforms, texturing, brushing and picking. |
| [VolumeRaycasterBase](../../modules/basegl/src/processors/raycasting/volumeraycasterbase.cpp) and shader components | A WebGPU component processor owns network wiring and WGSL composition. Separate algorithm selection from per-frame bindings. Support existing property groups and optional inputs. |

[VolumeReuseCache::get](../../modules/base/src/datastructures/volumereusecache.cpp)
checks dimensions, format and shared ownership. Reuse resets metadata and histograms.
Reapply the intended metadata on every evaluation. Hold a reference to each
in-flight result until queue completion, so the existing ownership check also
prevents premature reuse. Limit the number of such retained results.

### Volume processing

| BaseGL registration | Phase | WebGPU implementation and parity check |
|---|---|---|
| `VectorMagnitudeProcessor` | 3 | First compute processor. Load the logical channels, write `r32float` and reduce the range. Test the scalar passthrough case and padding of three-channel fields. |
| `VolumeDiff` | 3 | Sample both volumes in normalized space and reproduce `(v1 - v2 + 1) / 2` including output conversion. |
| `VolumeBinary` | 3 | Map threshold from data, value or normalized space, support all six comparisons and produce the UInt8 mask. Test stored bytes at equality and with a non-default data range. |
| `VolumeGradientProcessor`, `VolumeGradientMagnitude` | 6 | Central differences with the reference spacing and channel selection. Preserve value-space vs sampled gradients, optional fourth data channel, units and scale. Fuse magnitude where possible. |
| `VolumeLowPass`, `VolumeRegionShrink` | 6 | Neighborhood kernels with defined edges. Alternate independent volumes per shrink iteration. Preserve label types, fill values and zero-iteration passthrough. |
| `VolumeMapping`, `Volume2DMapping` | 6 | Map a channel to Float32 opacity or two channels through a lookup layer. Inherit lookup format, swizzle, ranges and axis in the latter case. |
| `VolumeMerger` | 6 | Pack the red channel from each connected volume in port order. Test gaps in optional ports and three-component output. |
| `VolumeMask`, `VolumeMasker` | 6 | Generate a validity mask for missing, zero and special values. Separately implement multiplication by a mask volume with optional world transformation and out-of-bounds rules. |
| `VolumeNormalizationProcessor` | 6 | Use selected channels and the configured range. Exercise constant fields, excluded channels and output metadata. |
| `VolumeCombiner` | 7 | Retain equation parsing and variables. Add a typed WGSL emitter to the expression path, validate binding limits and preserve scaling, border value, normalization and coordinate modes. |
| `VolumeShader` | 7 | Provide a WGSL compute template and explicit input/output schema. Diagnose invalid user source with property-level locations. |

**First compute interface.** For a Float32 vector field, bind an unfilterable
`texture_3d<f32>` and a 16-byte block with three unsigned extents and a channel
count. Use integer texel coordinates and `textureLoad`. Bind a distinct
`texture_storage_3d<r32float, write>` as the destination. Follow the dispatch
with a parallel reduction of the output, then map only the final range pair.
Skip reduction when the processor's range calculation is disabled.

**First compute acceptance case.** Use a `17 × 9 × 5` Vec3Float32 field containing
`(3, 4, 0)` and zero vectors, plus a non-axis-aligned basis and non-default value
range. Use a workgroup size of `4 × 4 × 4`, dispatch `5 × 3 × 2` groups and
guard out-of-range invocations. Verify magnitudes 5 and 0, the
default `[0, 5]` range, spatial metadata and one upload. A second evaluation after
an input edit must update a reused allocation and invalidate a previous RAM result.
Respect the existing volume base's rejection of dimensions below two for parity,
or document a deliberate extension for singleton axes.

The [reference magnitude shader](../../modules/basegl/glsl/vectormagnitudeprocessor.frag)
uses raw texture samples. Its scalar branch returns `x`, even when negative.
The [processor](../../modules/basegl/src/processors/volumeprocessing/vectormagnitudeprocessor.cpp)
enables range calculation by default and sets the lower bound to zero. Test the
shader and metadata separately. Match actual behavior before proposing semantic
fixes. For special values, WGSL permits a
[finite math assumption](https://www.w3.org/TR/WGSL/#floating-point-evaluation).
Where exact NaN or infinity classification is required, use a raw integer bit path
before floating arithmetic, or a documented RAM fallback. Include non-finite,
all-missing and constant inputs in reduction tests.

### Layers, images and layout

| BaseGL registration | Phase | WebGPU implementation and parity check |
|---|---|---|
| `RedGreenProcessor`, `FirstIvwProcessor` | 4 | Exercise two independent cleared outputs, then a colored quad and triangle with distinct vertex layouts, topology and uniforms. |
| `LayerInvert`, `ImageInvert` | 4 | Share a fullscreen RGB inversion function. Keep alpha, verify layer bypass and check depth, picking and extra color passthrough on images. |
| `Background` | 4 | Render background modes and composite an optional source. Test transparent and opaque inputs, alpha convention, depth and picking. |
| `LayerGrayscale`, `ImageGrayscale`, `ImageGamma` | 6 | Reuse channel transforms and luminance modes. Verify alpha and expected output format. |
| `LayerBinary`, `ImageBinary`, `LayerColorMapping`, `ImageColorMapping` | 6 | Reuse comparison and transfer-function lookup functions. Preserve channels, ranges and output swizzle. |
| `ImageChannelSelect`, `ImageChannelCombine` | 6 | Extract one component or combine compatible sources. Preserve output precision, optional alpha input and constant alpha fallback. |
| `LayerGradient`, `ImageGradient`, `Jacobian2D` | 6 | Use neighbor loads and the correct metric, channel selection, renormalization and component ordering. Check two-component Float32 gradients on an oblique layer. |
| `FindEdges`, `ImageHighPass`, `ImageLowPass` | 6 | Port the reference stencils and convolution modes. Compare impulse and boundary behavior and the low-pass color-layer output. |
| `LayerNormalization`, `ImageNormalizationProcessor` | 6 | Reuse GPU extrema reductions. Respect manual ranges, ignored special values, alpha and constant channels. |
| `ImageLayer`, `ImageCompositeProcessorGL`, `ImageMixer` | 6 | Display a selected layer as color, implement depth-based compositing, then mode-specific two-input mixing. Check the winning depth and picking ID independently. |
| `ImageResample`, `ImageScaling`, `ImageSubsetGL` | 6 | Implement bilinear/bicubic resampling, upstream size negotiation and interactive cropping separately. Test pass-through, first-color policy, drag bounds and coordinate mapping. |
| `ImageOverlayGL`, `SplitImage`, `ImageLayoutGL` | 6 | Use scissored draws, overlays and splitter geometry. Reuse CPU viewport/event mapping after isolating it from GL. Forward resize and pointer events to the right source. |
| `ColumnLayout`, `RowLayout`, `GridLayout` | 6 | Share layout, sorting, sequence/multi-input handling and splitter interaction. Add labels after the font atlas exists. |
| `ImageLayout3D` | 7 | Render transformed panels and foreground with correct depth. Preserve dynamic ports and transform interaction positions back to each view. |
| `LayerShader` | 7 | Provide a WGSL layer template, generated bindings and live diagnostics. Keep the existing GLSL processor available. |

### Meshes, glyphs and interaction

| BaseGL registration | Phase | WebGPU implementation and parity check |
|---|---|---|
| `Mesh2DRenderProcessorGL`, `MeshRenderProcessorGL` | 5 | Begin with orthographic, unlit triangles. Add indexed multi-mesh draws, normal matrices, materials, texturing, culling, lighting, depth and background. Test optional picking buffers. |
| `MeshPicking` | 5 | Write the existing pick color and support drag-to-move. Check occlusion, coordinate transforms and press/release behavior. |
| `LayerRenderer`, `HeightFieldProcessor` | 6 | Render layers on world-space quads or displace mesh vertices from a height layer. Check normals, optional color layers, transforms and sampling from the vertex stage. |
| `DrawPoints`, `DrawLines` | 6 | Keep event-driven point collection. Stream vertices and expand pixel-sized points or strokes over an optional image. |
| `PointRenderer`, `SphereRenderer`, `CubeRenderer` | 6 | Replace geometry shaders with instanced camera-facing quads or a unit cube. Compute sphere depth and normals per fragment. Check clipping, periodicity, selection, picking and optional labels. |
| `LineRendererProcessor`, `RibbonRenderer`, `TubeRendering` | 6–7 | Build segment and adjacency data, then expand to triangles using instancing or compute. Match line caps, joins, stippling, ribbon normals and tube depth. Start with lines for the volume bounding box. |
| `GizmoRenderer`, `PlaneGizmo`, `TransformGizmoLayer`, `TransformGizmoMesh`, `TransformGizmoVolume` | 7 | Separate [gizmo state and rendering](../../modules/basegl/include/modules/basegl/interaction/gizmo.h). Share manipulation, plane outputs and transform processors where possible. Render handles with WebGPU and verify linked interactions in world and model space. |
| `InstanceRenderer` | 7 | Bind per-instance attributes or storage and explicit dynamic inputs. Replace [transform feedback for bounds](../../modules/basegl/src/processors/instancerenderer.cpp) with a compute transform and reduction. Expose a separately versioned WGSL customization interface. |

### Slices, entry/exit and raycasting

| BaseGL registration | Phase | WebGPU implementation and parity check |
|---|---|---|
| `VolumeSliceGL` | 4 | Start with orthogonal slicing to validate 3D sampling. Add arbitrary planes, axis flips, rotation, crosshairs, resizing and interaction. Query a voxel for cursor feedback without downloading an entire GPU-only volume. |
| `AnalyticVolumeRaycaster` | 4 | First raycaster. Start with a transformed box, then sphere and clipping variants. Test an inside camera, misses, step size, transparency and first-hit depth. |
| `AxisAlignedCutPlane`, `EmbeddedVolumeSlice` | 5 | Draw positioned planes in the 3D scene using the same volume sampling functions. Check transforms, background occlusion and slice interaction. |
| `EntryExitPoints`, `GeometryEntryExitPoints` | 5 | Render front and back faces with complementary culling and depth tests. Include mirrored transforms, camera-inside near-plane caps, optional normals and geometry-to-volume coordinates. |
| `StandardVolumeRaycaster` | 5 | Replace analytic setup with the two entry/exit images and linked camera. Compare both paths under identical sampling, transfer function and lighting. |
| `VolumeRaycaster`, `ISORaycaster` | 6 | Adapt the original port and property contracts to shared ray functions. Test background depth, precomputed normals, iso crossings and surface color. Replace worker GL upload and `glFinish` with tracked transfer completion. |
| `MultiChannelVolumeRaycaster`, `MultichannelRaycaster` | 6 | Share per-channel classification and compositing. Preserve the two property layouts. Use a transfer-function array or atlas if binding counts require it. |
| `SphericalVolumeRaycaster`, `AtlasVolumeRaycaster` | 6 | Add spherical sample transforms and seam tests. For segmented data, sample integer labels, upload a color/selection table and incorporate brushing and filtering. |
| `TexturedVolumeRaycaster`, `TexturedIsosurfaceRenderer` | 6 | Sample a second volume for dependent color lookup, respectively during integration or at a refined iso hit. Test distinct transforms and channel selections. |
| `TemporalVolumeRaycaster` | 6 | Reuse [TemporalVolume](TemporalVolume.md) interpolation and prefetch. Bind the bracketing frames and blend factor. Bound prefetched GPU storage, reuse a shared frame and discard stale requests on a seek. |
| `AcceleratedVolumeRaycaster` | 7 | Compute the coarse opacity volume and invalidate it on transfer-function or input changes. Preserve the acceleration outport and second color layer. Compare skipping against the unaccelerated image. |
| `LightVolumeGL`, `LightScatteringVolumeGL` | 7 | Replace ordered slice propagation and GL barriers with sequential dispatches using separate previous/next slice storage. Save each slice and merge directional volumes. Verify shadow direction, borders and scattering. |
| `LightVolumeRaycaster`, `LightingRaycaster` | 7 | Share light-volume sampling with the raycasting components. Retain the respective lighting and background controls. Test against the same precomputed light field first. |

The [entry/exit processor](../../modules/basegl/src/processors/entryexitpointsprocessor.cpp)
uses Vec4UInt16 positions and can add a Vec4Int8 normal layer. Preserve the public
formats. Use normalized targets where supported. Otherwise quantize into integer
targets with matching shader outputs and decode at sample time, or render to a
floating intermediate and pack in a separate pass. Verify precision against the
[existing capping algorithm](../../modules/basegl/src/algorithm/entryexitpoints.cpp).
This is a reason to validate the analytic path first.

### Processor identity and workspace migration

- Register independent class IDs such as `org.inviwo.webgpu.ImageInvert` with a
  WebGPU display suffix and `Tag{"WebGPU"}`. Keep code names in a distinct namespace
  or use a consistent suffix. [ProcessorFactory](../../src/core/processors/processorfactory.cpp)
  rejects duplicate IDs. If platform grouping is desired, add WebGPU to
  [getPlatformTags](../../src/core/processors/processortags.cpp) and test the editor's
  filter and icon handling.
- Match input, output and property identifiers, option IDs, groups, defaults, event
  routing and serialization wherever semantics match. Record exceptions per processor.
  A C++ class name is insufficient for migration. For example, `MeshRenderProcessorGL`
  is serialized as `org.inviwo.GeometryRenderGL`. Keep new module versions and
  converters independent of BaseGL's version history.
- Keep existing GL workspaces intact. Later offer an opt-in conversion on a **copy**
  with a tested old-ID-to-new-ID table. Preserve processor instance IDs, layout,
  property links, camera links and port connections. Report unsupported nodes and
  the resulting transfer boundaries. Never reinterpret serialized GLSL as WGSL.
- Recreate the six BaseGL visualizers for image, image with background, layer,
  mesh, volume slice and volume raycast as their dependencies become available.
  Label backend choices explicitly and register only complete networks with a
  usable canvas. The [volume visualizer](../../modules/basegl/src/datavisualizer/volumeraycastvisualizer.cpp)
  is the integration test for `CubeProxyGeometry`, entry/exit, standard raycasting,
  a linked bounding box and line renderer, background and canvas. Keep the simpler
  analytic path available for minimal networks.

## Delivery and validation

### Phase 1 results

The `web` preset built a shared WebGPU module and its headless test using
Dawn `20260911.162847#1` with Metal on `arm64-osx-dynamic`. Automatic selection
chose the **Apple M1**. The device used the default limits and no optional
features. These values describe that device request and may differ on other
devices or with different required limits.

| Reported capability | Observed value |
|---|---|
| Maximum buffer size | 256 MiB |
| Maximum storage buffer binding | 128 MiB |
| Maximum 2D and 3D texture dimensions | 8192 and 2048 |
| Maximum compute invocations per workgroup | 256 |
| Float32 filtering | Supported by the adapter, disabled on the device |

The [runtime](../../modules/webgpu/src/webgpuruntime.cpp) serializes native
calls per device. It requests timed `WaitAny` support, keeps callback results
alive through cancellation and drives `ProcessEvents` for device notifications.
Each wait is bounded to 30 seconds. Validation failures are scoped to one
dispatch. Loss, timeouts and uncaptured device errors stop further submissions.
This keeps the first headless path independent of GUI and network scheduling.
It recompiles the pipeline and transfers the full buffer on every dispatch.
The eventual processor path needs reusable GPU resources and asynchronous work.

The four [tests](../../modules/webgpu/tests/unittests/webgpuruntime-test.cpp)
passed with `IVW_WEBGPU_REQUIRE_ADAPTER=1`. Two successive Inviwo applications
each applied `x → 3x + 1` twice to 17 unsigned integers in three groups of eight
invocations. The other tests exercised an unavailable backend, invalid sizes
and dispatch counts, recovery from shader and binding errors, and isolation
between callers sharing the device. A separate configuration kept the default
`python;qt` features and generated the GL targets with Dawn discovery disabled.
Actual device loss, other native platforms and deployment on a clean machine
remain untested.

### Phase 2 results

The [converters](../../modules/webgpu/src/converters.cpp) register three
factories and six RAM conversions. A representation holds its creating device
alive. Cloning and same-format copies use GPU commands. The
[transfer implementation](../../modules/webgpu/src/allocation.cpp) stages
whole slices or row strips up to 8 MiB at a time. A depth-writing pass uploads
depth and a second pass converts depth back to Float32 for bounded readback.
Layer resizing currently uses nearest sampling for all formats.

On Metal, the [representation tests](../../modules/webgpu/tests/unittests/representations-test.cpp)
round-tripped 28 supported texture formats, rejected 64-bit texture data and
verified padded RGB, edits, resizing, deep copies, depth and picking. The
[mixed test](../../modules/webgpu/tests/integrationtests/mixed-test.cpp)
sent five UInt32 values from GL through RAM to WebGPU and back. The two
WebGPU conversions accounted for one 20-byte upload and one 20-byte download.
The test runs separately to keep the headless target independent of GLFW.

### Phase 3 results

The [compute interface](../../modules/webgpu/src/texturecompute.cpp) generates
texture declarations, swizzled loads, bounds checks and output writes. It uses
a per-device pipeline cache keyed by the complete assembled source. A shader
edit produces a new key. Compilation failures include the WGSL file label and
leave earlier entries intact. The file-backed and embedded configurations both
run the same [processor tests](../../modules/basewebgpu/tests/unittests/volumeprocessors-test.cpp).

On the M1, the 17 × 9 × 5 magnitude-to-mask network recorded one input upload,
three compute passes, one eight-byte range readback and zero full-volume
downloads before requesting RAM for verification. A repeated evaluation reused
the compiled pipelines and refreshed a recycled output. Tests cover six threshold
operators in three spaces, non-finite range inputs, constant fields, scalar
passthrough, metadata and resampling. A [separate comparison](../../modules/basewebgpu/tests/integrationtests/basegl-test.cpp)
checked the outputs of the three processors against BaseGL.

Initial shader inputs are Float32 and UInt8, with one to four logical channels.
Both backends compare raw texture samples with the mapped threshold. This
matters for floating-point data outside [0, 1]. Packed byte output currently
requires the entire padded scratch buffer to fit one storage binding. Larger
outputs and other integer sampling paths need additional variants.

### Phase 4 results

The [image representation](../../modules/webgpu/src/imagewebgpu.cpp) refreshes
child layers through the core group interface. Copies, resizes and filter
passthrough of extra color layers, depth and picking stay on the GPU. Preserving
the layer role in `LayerConfig` is necessary to distinguish a depth attachment
from an ordinary Float32 color layer. Reading one pixel uses a small staging
buffer. For depth, a one-invocation compute pass reads the selected texel.

The [render pass](../../modules/webgpu/src/renderpass.cpp) handles clears,
fullscreen triangles and vertex buffers. Cached pipelines include the WGSL,
fragment entry point, attachment types, vertex layout, topology and indexing
mode. The shader reload test invokes the file observer callback with a
temporary file. It checks a failed edit, a corrected shader and reuse of
the original pipeline. OS-level
file notifications still depend on the host.

The [headless network test](../../modules/basewebgpu/tests/unittests/imageprocessors-test.cpp)
generates a 64³ Float32 vector field, takes its magnitude and renders a
384 × 384 image using the analytic raycaster and background. It checks depth,
picking, transfer function edits, camera motion and PNG export when PNG is enabled.
One M1 run measured 727 ms for the first evaluation including compilation and
2.58 ms median / 5.81 ms p95 over 20 camera updates. A later run after shader
compilation measured 15.4 ms first, 2.86 ms median and 5.29 ms p95.
The wall clock includes a
blocking pixel read after each frame. These numbers include driver caching effects
and do not measure GPU execution in isolation. Peak tracked representation storage
was 10,567,680 bytes, excluding driver memory, pipelines and staging.

Camera updates caused zero uploads, downloads or pipeline compilations. The
range query returned eight bytes. The PNG writer downloaded 589,824 bytes once.
The first slice implementation supports axis-aligned grayscale views. The
raycaster supports one channel, nearest or trilinear volume sampling, a 1,024-entry
transfer function and front-to-back compositing with first-hit depth. Lighting
and arbitrary clip planes remain future work. [Phase 6](#linked-volume-slices)
adds interactive slice controls.

### Phase 5a results

[`CanvasProcessorWebGPU`](../../modules/webgpu/include/inviwo/webgpu/canvasprocessorwebgpu.h)
inherits the core image port, layer selection and save logic. Its
[Qt widget](../../modules/webgpuqt/src/webgpuqtmodule.cpp) hosts a Metal
`QWindow`. The native bridge finds the Metal layer inside Qt's container,
preserving Qt's view hierarchy. The [surface](../../modules/webgpu/src/surface.cpp)
queries capabilities, configures at physical pixel size, acquires a texture,
renders a vertically flipped fullscreen triangle and presents it. Shared
pipelines are keyed by display format and WGSL. Display uses nearest sampling.
The hidden canvas shares the runtime without allocating a surface.

`InteractionEventMapperQt` now lives in QtWidgets. Its OpenGLQt header forwards
to the shared header for source compatibility. Rebuild consumers of the old
library symbol with this change. The new canvas uses core picking and passes
logical positions to the mapper. It unprojects depth with `2d − 1`.

The [integration test](../../modules/webgpuqt/tests/integrationtests/canvas-test.cpp)
ran at device pixel ratios 1 and 2. Each run presented color, depth and picking,
resized from 240 × 160 to 384 × 256 physical pixels and changed no pipelines on
resize. One simulated pointer move into the upper left of a 37 × 23 image
returned the registered ID and depth −0.5 using two pixel reads. Steady-state
presentation caused no full-image downloads. An OpenGL canvas displaying the
same image needed one color download. A connected network resized to 256 × 192,
exported one layer and verified the saved PNG by reading it back. The tests
observe presentation calls and source pixels. They do not capture the display.

### Phase 5b results

[`MeshWebGPU`](../../modules/webgpu/src/meshwebgpu.cpp) tracks vertex and index
buffers and checks both sets against their current owners and descriptors.
[`MeshDrawerWebGPU`](../../modules/webgpu/src/meshdrawerwebgpu.cpp) is called
directly. The core mesh drawer is unchanged. The processor maps semantics to
WGSL locations. It builds variants for optional color and picking attributes.
Draws use the default mesh topology or each index buffer's own topology.
The first implementation submits one pass per index buffer.

The [mesh tests](../../modules/basewebgpu/tests/unittests/meshprocessors-test.cpp)
verified two indexed triangles, editing one index buffer and cloning, an unindexed
perspective mesh over an existing target, depth occlusion and mirrored winding.
Picking ID `0xabcdef` matched the core encoding exactly. A second test used the
ID read from the image to dispatch hover and drag events to a picking action.
The three tests performed no full image downloads.

**Entry and exit points** draw the proxy twice, keeping the nearest front
face and farthest back face. A negative model determinant reverses culling.
Positions come from the proxy mesh and texture coordinates from its color
attribute, following Base's cube proxy convention. The two outputs use RGBA
Float32. A fullscreen pass can cap the near plane by unprojecting pixels
with a back face and no front face. This assumes a closed proxy with data
coordinates matching volume texture coordinates at the cut.

Both raycasters compose a ray source with the same
[integrator](../../modules/basewebgpu/wgsl/raycasting.wgsl). The comparison
test covers 4,096 pixels per view, both handednesses and two near planes.
Maximum allowed color error is one UInt8 step per channel. Depth differences
on the M1 stayed below 1e-5 with no clipping. At cut edges the rasterized
proxy and analytic intersection differed by up to 2.70e-5, so the clipped
case uses a 3e-5 tolerance. This limit needs checking on additional adapters.
The first pair of networks built five graphics pipelines. Mirroring required
two more for the swapped culling modes. Changing only the near plane reused
all pipelines. These checks cover unlit single-channel rendering.

### Phase 6 common workflows

The [tornado example](../../modules/basewebgpu/data/workspaces/webgpu-tornado.inv)
links Base's procedural vector field, magnitude, analytic raycaster, background
and WebGPU canvas. It uses no external data. The Qt test loads the file, checks
the 96³ vector input, verifies the canvas, exports a frame, saves a copy and
reopens the copy with the workspace manager. It checks foreground color and
first-hit depth at the center. All 512 × 512 RGBA pixels in the decoded PNG
matched both the original and the re-evaluated saved workspace byte for
byte at each display scale on the M1.

[`ImageFilter` and `LayerFilter`](../../modules/basewebgpu/src/colorprocessors.cpp)
share a color transform. Channel masks, comparisons, luminance weights and gamma
are uniforms. A transfer function edit invalidates its cached lookup. The filter
shader uses a second sampled texture for that lookup. Other operations reuse
the input at that binding to keep the layout stable. The shader handles UInt8
and Float32. Image and layer binary output types follow their respective GL
implementations. Channel combination preserves the first input's auxiliary
layers, a deliberate difference from BaseGL's cleared output.

The [two-input shader](../../modules/basewebgpu/wgsl/mix.wgsl) writes color,
depth and picking together. Image Mixer selects one of twelve modes by uniform,
uses the nearer depth and prefers the first valid picking ID. Image Composite
chooses the nearer color, with the second input winning ties. Its ID comes from
the front layer if present. With no front ID, a front alpha below 0.95 lets the
back ID through. Image Layer displays a selected color, depth or picking layer
and retains the original depth and picking attachments.

The [BaseGL comparison](../../modules/basewebgpu/tests/integrationtests/basegl-test.cpp)
runs invert, grayscale, gamma, binary, gradient, Jacobian, edge detection,
high pass, low pass and normalization on the same 17 × 9 RGBA input with varying alpha.
The mask must match exactly. The other operations allow one UInt8 step or
1e-5 for floating point components. The
[filter tests](../../modules/basewebgpu/tests/unittests/colorprocessors-test.cpp)
also exercise floating point inputs, layer bypass, channel ordering and the
depth and picking rules. On the M1, the [Qt test](../../modules/webgpuqt/tests/integrationtests/canvas-test.cpp)
presented both copies of the workspace at normal and double display scale.
There was one full image readback for export of the original and one for
the explicit pixel comparison after reopening. Presentation used neither.

The [neighborhood filters](../../modules/basewebgpu/src/stencilprocessors.cpp)
share [one WGSL source](../../modules/basewebgpu/wgsl/stencil.wgsl). Explicit
addressing handles clamp, repeat and mirror for both UInt8 and Float32.
Image and layer gradients take central differences of normalized samples,
then multiply by the inverse metric tensor. Jacobian2D preserves BaseGL's
column order and per-component scaling on rectangular images. Find Edges
uses the original asymmetric diagonal terms. High Pass samples texel corners
as in the GL shader. A one-pixel kernel returns the input color to avoid an
empty average. Low Pass runs two one-dimensional passes and returns one color
layer with cleared depth and picking. Both passes honor the original wrapping.
Gaussian sigma is bounded to 100 and a zero-width footprint is an identity.
The [numerical tests](../../modules/basewebgpu/tests/unittests/stencilprocessors-test.cpp)
include an oblique grid, a known Jacobian, impulse responses, kernels larger
than the image and a check for full image downloads.

[Normalization](../../modules/basewebgpu/src/normalization.cpp) uses the same
[range reduction](../../modules/webgpu/src/texturecompute.cpp) as volume
compute, with one pair per logical channel and an 8 × 8 workgroup. The
[reduction test](../../modules/webgpu/tests/unittests/representations-test.cpp)
checks 24 bytes of readback for padded RGB Float32 and 16 bytes for RG UInt8.
Empty channels, padding and non-finite values cannot bias the bounds.
Property edits reuse the previous extrema while the input stays valid. A
manual range skips the query. The shader clamps samples to the interval and
writes zero for non-finite values or a zero-width interval.

Image Normalization excludes alpha from the global bounds and copies it
unchanged. Layer Normalization treats every stored channel as data. Both
produce signed Float32 values directly when sign normalization is enabled.
These choices differ from BaseGL's image shader for some alpha and signed
ranges. The direct GL comparison covers the default mode on a full-range
UInt8 image. Separate numerical tests cover the other modes.

#### Resampling, scaling and cropping

The [image geometry processors](../../modules/basewebgpu/src/imagegeometry.cpp)
share a [sampling shader](../../modules/basewebgpu/wgsl/resample.wgsl).
The source rectangle and destination viewport are separate uniforms. Reading
the original image directly avoids an extra resize through the image port
cache if another consumer requests a larger size. Color uses explicit texel
loads for UInt8 and Float32, including clamp, repeat and mirror. This works
without a device feature for linear filtering of Float32 textures. Depth and
picking always come from the same nearest texel. At a tie, integer arithmetic
selects the higher texel index. This avoids blending picking IDs and keeps
depth associated with the selected object.

- **Image Resample** uses the first color layer's format, metadata, basis and
  swizzle. The output follows the input, downstream resize events or a custom
  resolution. The bicubic filter reproduces BaseGL's output-space B-spline
  with four bilinear samples. WebGPU also writes depth and picking.
- **Image Scaling** divides the requested size by the selected factor, rounds
  down and clamps each axis to at least one pixel. Absolute mode requests a
  specific size. Changing the factor or disabling scaling sends a new request
  immediately. Disabled, 100% and matching dimensions pass through the original
  image. Both sizing processors preserve normalized positions and report the
  actual input dimensions to upstream pointer handlers.
- **Image Subset** and its GL counterpart share
  [range normalization and panning](../../modules/base/src/processors/imagesubsetbase.cpp).
  The rectangle uses half-open pixel bounds. Dragging clamps the translation
  so the selected region keeps its size. A full selection passes every layer
  through. A crop keeps the first color layer, depth and picking. WebGPU
  translates the color layer's offset by the crop origin in its original basis
  and scales the two basis columns by the selected fractions of the image.

#### Tiled views and interaction

The [layout processor base](../../modules/base/src/processors/imagelayoutbase.cpp)
in Base owns all eight layouts, active connections, splitter properties and
per-view resize requests. [ViewManager](../../modules/base/src/viewmanager.cpp)
translates mouse, wheel, gesture, touch and picking events. A one-pixel axis
maps to zero. A drag stays with the pressed view through release. A canceled
gesture releases its view. Touch contacts are routed individually so a
finger over an inset can move independently of one on the main image.
The [routing tests](../../modules/base/tests/unittests/viewmanager-test.cpp)
include the last pixel of a view and two simultaneous touches. BaseGL
continues to expose its existing class identifiers and a forwarding header for
`ViewManager`. Rebuild dependent modules when updating the shared libraries.

WebGPU renders the first color layer of each visible input into an RGBA
UInt8 image with depth and picking. Each pane uses a bounded viewport and
scissor. Only the first draw clears the attachments. Moving the divider changes
dynamic state and uniforms, keeping the pipeline cache valid. A missing input
gets deterministic grayscale noise with depth one and picking ID zero.

The [two-view workspace](../../modules/basewebgpu/data/workspaces/webgpu-tornado-views.inv)
shares a single magnitude volume between the analytic raycaster and a
96 × 96 axial slice. The right branch interpolates intensity before applying
the color map. A vertical wheel moves along the selected slice axis. Fractional
steps accumulate and the slice index survives a new field of the same size.

The [geometry tests](../../modules/basewebgpu/tests/unittests/imagegeometry-test.cpp)
exercise all layout modes, interaction, interpolation, invalid viewports and
an oblique crop. The BaseGL comparison includes bilinear and bicubic scaling
from 17 × 9 to 35 × 33 and a 200% Image Scaling pass with a tolerance of one
UInt8 step. For the 11 × 5 crop and 34 × 9 split it requires identical color
and picking bytes and a depth error at most 1e-6.

At 1× and 2×, the Qt test compares every pixel of the 768 × 384 export
before and after reopening. It resizes the canvas to 642 × 320 and checks
both 321-pixel panes. Moving the divider gives widths of 240 and 402.
Switching to 200% scaling requests a 201 × 160 slice. At 4×, Qt can only
represent multiples of four physical pixels. The test uses 640 × 320,
then checks widths of 240 and 400 and a 200 × 160 slice. It sends Qt
mouse events to opposite sides of the boundary, checks source coordinates
and scrolls from plane 48 to 49 without rerendering the left view. These
edits require no new render pipelines or full image downloads.

#### Split comparison and overlays

**Split Image** requests the full canvas size from both inputs. Clipping the
two draws at the divider keeps corresponding pixels aligned. A vertical split
reveals the first input from the left. A horizontal split reveals it from
the top. An empty input uses the same noise pass as Image Layout.

Base owns the [splitter property](../../modules/base/include/modules/base/properties/splitterproperty.h)
and [interaction](../../modules/base/src/interaction/splitterinteraction.cpp).
The property retains its original class identifier. BaseGL keeps forwarding
headers. A single WebGPU [fragment shader](../../modules/basewebgpu/wgsl/splitter.wgsl)
computes the antialiased line, round-ended handle, hover arrows and picking
area in pixels. An invisible handle still receives picks. Disabling the
widget removes the picking area. Mouse and touch both use normalized drag
positions. The GL comparison checks the exposed image pixels in both
orientations with the handle disabled. The WebGPU tests check the handle
styles, ID and dragging separately. The editor comparison below includes
two visible handles.

**Image Overlay** shares the [viewport and routing code](../../modules/base/src/processors/imageoverlaybase.cpp)
with BaseGL. The processor has one main image and one optional overlay.
Position and size can each be relative or absolute. The anchor uses
coordinates from −1 to 1. The property converts the top-left position into
an image rectangle with a bottom-left origin. Source sampling uses this
original rectangle even when the viewport clips it. Moving the overlay
without changing its extent reuses the upstream image. When an upstream
connection changes, the canvas repeats its size request. Forward the inset
size even if it is unchanged so newly connected processors receive it.
Skipping this step left the entry and exit images at 1 × 1 in the lower
inset of `imageoverlaymulti`.

Replace writes overlay color, depth and picking even for a transparent
pixel. Blend discards a fully transparent overlay pixel. Otherwise it uses
BaseGL's source alpha factor on all four color components and replaces depth
and picking. Borders have depth one and picking ID zero. The [render pass](../../modules/webgpu/include/inviwo/webgpu/rendering/renderpass.h)
uses explicit depth and blend modes in the pipeline key. Picking IDs bypass
color blending. WebGPU consumers of the experimental `Draw` API should use
`DepthMode` and `BlendMode` in place of its previous boolean flags.

The [comparison workspace](../../modules/basewebgpu/data/workspaces/webgpu-tornado-compare.inv)
branches a single raycast into color and grayscale. It overlays a separate
slice in the lower right. At both Qt scales, native mouse events move the
divider from 50% to 25% of the image width. The picking ID follows the
handle. Scrolling the inset changes plane 48 to 47 while retaining the
raycast image. Neither edit needs a full image download or a new pipeline.

#### Row, column and grid layouts

[Row Layout](../../modules/basewebgpu/tests/regression/rowlayout/rowlayout.inv)
places images left to right. [Column Layout](../../modules/basewebgpu/tests/regression/columnlayout/columnlayout.inv)
stacks them top to bottom. [Grid Layout](../../modules/basewebgpu/tests/regression/gridlayout/gridlayout.inv)
fills one column at a time in the smallest square that holds all inputs.
Unused cells retain transparent black, depth one and picking ID zero.

[ColumnRowLayoutBase](../../modules/base/src/processors/columnrowlayoutbase.cpp)
in Base owns the input mode, ordering, splitter positions, size requests
and event routing for both renderers. In multi-input mode, changes to
connections, names and editor positions update the selected ordering.
Each visible input receives its cell size. Collapsed cells become inactive
and request 1 × 1. In sequence mode, one port supplies all frames and
receives the largest requested width and height. Events from every cell
route through that port. Loading a workspace preserves its saved dividers.

The renderers use different rounding rules at half-pixel boundaries. BaseGL
rounds each extent independently to preserve existing label placement.
WebGPU rounds shared edges and subtracts adjacent coordinates to keep every
scissor inside the target. For a 35-pixel row split in half, GL requests
18 and 18 pixels. WebGPU requests 18 and 17. The
[BaseGL comparison](../../modules/basewebgpu/tests/integrationtests/basegl-test.cpp)
checks both requests. For evenly divisible layouts it requires identical
color and picking bytes and a depth error of at most 1e-6.

The [WebGPU renderer](../../modules/basewebgpu/src/imagegeometry.cpp)
fits fixed images and sequence frames into each cell without intermediate
resizing. It reuses the Split Image shader, with a separate picking ID for
each divider and a scissor around the handle. The
[interaction tests](../../modules/basewebgpu/tests/unittests/imagegeometry-test.cpp)
cover sorting, reconnections, grid growth and shrinkage, dragging both axes
and routing events through the second frame of a sequence. Text labels
remain in BaseGL pending shared font rasterization and a WebGPU font atlas.

#### Linked volume slices

The [linked workspace](../../modules/basewebgpu/data/workspaces/webgpu-tornado-slices.inv)
shares the GPU magnitude field between a raycast and three orthogonal slices.
Each slice retains its own orientation. Bidirectional property links synchronize
the one-based X, Y and Z volume positions. A left click or drag updates the two
in-plane indices under a network lock. Scrolling changes the third. The volume
and raycast stay valid when the selection changes.

[Volume Slice](../../modules/basewebgpu/src/imageprocessors.cpp) keeps the
original WebGPU axis order of YZ, ZX and XY for slices along X, Y and Z.
The rotation property selects counterclockwise quarter turns. Horizontal and
vertical flips apply in screen space after rotation. All three properties
use the corresponding BaseGL identifiers in `trafoGroup`. The output fills
the requested dimensions, including when a layout cell changes shape.

The CPU chooses the volume axis and direction for each screen axis once per
view. Both the [fragment shader](../../modules/basewebgpu/wgsl/slice.wgsl)
and mouse handler use this mapping. For pixel index `p` on an axis of length
`n`, the zero-based voxel is `floor((2p + 1) * voxelCount / (2n))`.
Reverse the pixel order before this calculation for a flipped axis. Integer
arithmetic makes the tie at a voxel boundary deterministic. The shader draws
a hollow square and four arms at the selected voxel center in the same pass.
Depth and picking stay clear. The marker uses the two in-plane indices.
Moving it reuses the pipeline and, with sampling disabled, reads no voxels.

The [device tests](../../modules/basewebgpu/tests/unittests/imageprocessors-test.cpp)
check all 48 axis, rotation and flip combinations on a 5 × 3 × 2 field of
numbered voxels. They also drag across the boundary of a resized row.
The [BaseGL comparison](../../modules/basewebgpu/tests/integrationtests/basegl-test.cpp)
uses a 17 × 9 × 5 volume, a unit basis, nearest sampling and a square target.
BaseGL starts from ZY, XZ and mirrored XY. After aligning those axes, the
12 orientation cases agree within one 8-bit step per RGBA channel.

The [Qt test](../../modules/webgpuqt/tests/integrationtests/canvas-test.cpp)
exports the 576 × 576 grid and compares every pixel after saving and reopening
the workspace. It resizes the window to 768 × 576, then selects voxels in XY,
XZ and YZ. All three processors finish at (72, 41, 51). These edits preserve
the raycast image without building pipelines or downloading entire images.

#### Single-voxel queries

Volume Slice offers **Sampling Query** as an opt-in control because a
readback waits for the GPU. With picking enabled it follows the linked
selection, including when the marker is hidden. Otherwise it follows the
mouse using the same pixel centers, rotation and flips as the shader.
Only the XY view in the linked example samples the selection, so one
click in any plane needs just one read.

The read-only outputs give the one-based voxel position, raw channels and
type-normalized channels. A position of (0, 0, 0) means no sample. These
outputs are transient. Hovering updates them without invalidating the
rendered image. The processor caches the last voxel and discards the
cache when the input changes, even if the next time step reuses the same
dimensions and selection.

[`VolumeWebGPU::readVoxel`](../../modules/webgpu/src/representations.cpp)
takes zero-based XYZ coordinates. It uses the same conversions as
`VolumeRAM` before swizzling, channel selection or display mapping.
Integers normalize by storage type. Float32 values pass through unchanged.
The [shared texture readback](../../modules/webgpu/src/allocation.cpp)
checks bounds before submitting a 1 × 1 × 1 copy and maps a four-byte
aligned range of the device's staging buffer. It drops the padding channel
of RGB textures. The `voxelReadbacks` and `voxelBytes` counters record
queries and logical payload separately from image pixels and full downloads.

The [representation tests](../../modules/webgpu/tests/unittests/representations-test.cpp)
compare 28 texture formats with a separate RAM reference and reject
out-of-bounds indices along all three axes. Two mouse moves within one
RGB UInt8 voxel in the [slice tests](../../modules/basewebgpu/tests/unittests/imageprocessors-test.cpp)
require one mapping, three logical bytes and no render pass. The three
linked clicks in the Qt test read 12 bytes of Float32 speed. Advancing
the time step refreshes the same position once. A subsequent hover
leaves the selected indices and canvas image unchanged. The test compares
each value with the length of the original tornado vector without creating
a RAM representation of the speed volume.

#### Slice transfer functions

Volume Slice keeps grayscale output by default. The optional
`tfGroup` exposes the [BaseGL](../../modules/basegl/src/processors/volumeslicegl.cpp)
`transferFunction` and `alphaOffset` properties. The existing top-level
`channel` property serves both modes and keeps its path for saved links.
Both modes apply the input swizzle and normalize the chosen channel by the
volume data range. Mapping adds the offset to alpha and clamps it to [0, 1].
The indicator draws over the result. The sampling query always reports
the original voxel.

The [slice shader](../../modules/basewebgpu/wgsl/slice.wgsl) has two fragment
entry points. Both use the same coordinate mapping and marker calculation.
Only `mapped` binds a lookup texture. Selecting the entry point in
[`Draw`](../../modules/webgpu/include/inviwo/webgpu/rendering/renderpass.h)
allows each pipeline to infer the bindings it needs. Grayscale requires
no table upload. The mapped path loads two neighbors and interpolates at
the same texel centers as BaseGL's linear sampler. This works with Float32
filtering disabled. Editing the offset updates only the uniforms.

Slice mapping, the raycasters and the image and layer color filters use
[`TransferFunctionProperty::getRepresentation<LayerWebGPU>()`](../../include/inviwo/core/properties/transferfunctionproperty.h).
The property owns the [lookup table](../../src/core/datastructures/tflookuptable.cpp)
and invalidates it on edits. The default table has 1,024 RGBA Float32
samples. Volume Slice and the raycasters use the input volume's data range
for the editor histogram. Opening the editor leaves GPU volumes resident.

The [device test](../../modules/basewebgpu/tests/unittests/imageprocessors-test.cpp)
switches modes on a GPU-only two-channel field with a custom data range.
It checks opacity saturation, the indicator, unchanged raw samples and
reuse of both pipelines and the lookup texture. The BaseGL comparison
covers 12 orientations each for grayscale and a three-point color ramp
with a 0.2 alpha offset. Each RGBA channel agrees within one 8-bit step.
The [Qt test](../../modules/webgpuqt/tests/integrationtests/canvas-test.cpp)
recolors the hovered pane in the linked grid. It checks the displayed
pixel and counts one table upload. The raycast and voxel sample stay
valid. Switching from the previous WebGPU table generator to the core
table changed one pixel by one 8-bit step in each of the four tornado
examples on the M1.

#### Processor regressions

The [BaseWebGPU workspaces](../../modules/basewebgpu/tests/regression) and
[WebGPU canvas workspace](../../modules/webgpu/tests/regression/canvas/canvas.inv)
use procedural inputs and fixed output dimensions. Red Green, Entry Exit
Points and Mesh Picking each have two reference images.
[Volume Slice](../../modules/basewebgpu/tests/regression/volumeslice/volumeslice.inv)
has three. It retains the axial ripple and a rotated, flipped 40 × 32 × 24
vector field with an off-center crosshair. The
[third view](../../modules/basewebgpu/tests/regression/volumeslice/Mapped.png)
maps the second component of that field to color and opacity.
The M1 editor rendered all 45 workspaces. All 50 PNGs matched their
references with zero differing pixels.

The [headless test](../../modules/basewebgpu/tests/unittests/regression-test.cpp)
enumerates the registered processors in both modules. It loads a workspace
for each identifier, checks that the processor contributes to a canvas,
and verifies the output size and reference file. With PNG enabled it compares
normalized channels before export, allowing one 8-bit step for rounding
across adapters. The editor runner performs a separate comparison after
export. See the [commands and file naming convention](../../modules/basewebgpu/readme.md#regression-tests).

#### Editor comparisons on macOS

The editor rendered three [BaseGL regression workspaces](../../modules/basegl/tests/regression)
and temporary copies with the corresponding WebGPU layout processors and
canvas. The copies retained the upstream processors, including the GL
raycasters for the overlay example. The comparison used decoded 8-bit RGBA
values. The last two columns give the largest absolute difference in any channel.

| Workspace | Dimensions | Local GL vs. WebGPU | Saved reference vs. local GL |
|---|---|---:|---:|
| [multilayout](../../modules/basegl/tests/regression/multilayout/multilayout.inv) | 286 × 280 | 0 | 0 |
| [splitimage](../../modules/basegl/tests/regression/splitimage/splitimage.inv) | 256 × 256 | 1 | 1 |
| [imageoverlaymulti](../../modules/basegl/tests/regression/imageoverlaymulti/imageoverlaymulti.inv) | 512 × 512 | 0 | 3 |

Two older GL workspaces also exercised the shared layout code. On this Mac,
[point generation](../../modules/basegl/tests/regression/point_generation)
and [labeling](../../modules/plottinggl/tests/regression/labeling) each
rendered identically with the original BaseGL implementation at `cef280bffa`
and the shared implementation. Both builds differed from the saved reference
images by 56,621 and 21 pixels respectively. The GL references are unchanged.

The [desktop test selection](#build-and-distribution) passed ten CTest
targets on the M1, covering 900 GoogleTest cases including Core, Base and
OpenGL, plus the editor startup test. Running the editor directly with
`--workspace`, `--snapshot` and `--quit` reproduced the Qt tests' tornado
PNGs byte for byte without plugin path overrides. The file-backed BaseWebGPU
suite ran 44 tests, including the processor regressions. The Qt test passed
at device pixel ratios of 1×, 2× and 4×. The earlier embedded shader run
predated the row, column and grid layouts.

Further work includes additional slice controls, illumination, raycasting
components and specialized geometry. The examples use explicit WebGPU
identifiers. Existing GL workspaces keep their original processors.

### Suggested merge order

Each phase should produce a runnable test or workspace. The numbers express
dependencies and priority. Phase 5 has two independent
parts so the surface experiment can start as soon as offscreen images work.

| Phase | Deliverable | Decision or exit criterion |
|---|---|---|
| 1. Native foundation | Optional vcpkg feature, `WebGPU` module, settings, adapter selection, event pump, diagnostics and one headless buffer dispatch | Read known values back on Metal, handle an unavailable device cleanly, run twice in one process. A build with WebGPU off retains the existing dependency set. |
| 2. Data path | Buffer, layer and volume factories/converters, format table, transfer service, staging limits and counters | Exact round trips for supported storage, including odd widths, depth, padding, reallocation, edits and clones. Demonstrate a mixed GL/RAM/WebGPU chain and quantify transfers. |
| 3. Compute | `BaseWebGPU`, WGSL packaging and diagnostics, volume base, magnitude, min/max, threshold and difference | Compare with independent CPU results and BaseGL. Two connected compute stages perform no full-volume readback. Separate range readbacks in the trace. |
| 4. Offscreen images | Image representation and copy, color filters, volume slice, analytic raycaster and background | Run the proposed first network to an image writer. Verify color, depth, picking, hot reload and pipeline reuse. Record baseline latency and peak bytes. |
| 5a. Presentation | WebGPU Qt widget, native surface, selection, resize, picking and saving | Present GPU-resident images with no steady-state image downloads. Exercise two different canvas sizes, high DPI and mixed GL/WebGPU canvases. |
| 5b. Geometry and second raycaster | Mesh representation and direct drawer, mesh and picking processors, entry/exit, standard raycaster | Compare analytic and proxy networks, validate clipping and winding and measure shader variant growth. Decide whether to expand the port. |
| 6. Common workflows | Remaining filters, layouts, geometry, slice tools, ray components and visualizers in workflow order | Convert representative workspaces on copies. Verify property links, output agreement, interaction, supported optional features and native platform packaging. |
| 7. Specialized workflows | Expansion-heavy geometry, programmable shaders, light propagation and accelerated rays | Require a reference case and measured benefit or user need per family. Keep unported features available through GL. |
| Separate experiments | Platform sharing and a small browser host | Proceed independently when a measured transfer bottleneck or a web delivery requirement justifies the work. Neither is required for the native backend. |

### Test plan

- **Hardware-independent tests.** Cover format selection with and without optional
  features, signed ranges, row/slice packing, channel padding, bind group schemas,
  WGSL composition order, cache keys, source mapping and failed reload. Use
  [core data tests](../../src/core/tests/unittests/data-test.cpp) and
  [GL format tests](../../modules/opengl/tests/unittests/formatrangeconversion-test.cpp)
  as precedents. Exercise both embedded and external shader resources.
- **Headless device tests.** Test write, map, read, clone, invalidation, mixed
  conversions, simultaneous consumers, removal of an output during readback,
  resource exhaustion, invalid WGSL, device loss and clean shutdown. Use a
  dedicated WebGPU executable without a GL supplier. Keep mixed tests in a
  separate fixture with a valid GL context. A missing adapter should produce
  a clear skip locally and fail a required GPU test lane.
- **Numerical tests.** Include ramps, impulses, checkerboards, labels, signed
  extrema, constant fields, nonuniform spacing, padded RGB, non-default ranges
  and odd dimensions. Require exact integer transfers and picking IDs. Begin
  with `abs(error) ≤ 1e-5 + 1e-5 × abs(reference)` for simple Float32 kernels.
  For filtered images and ray integration, determine separate tolerances from
  cross-device comparisons. Compare depth numerically and count ID mismatches
  separately from color error.
- **Visual and interaction regressions.** Create paired workspaces from
  [BaseGL regression cases](../../modules/basegl/tests/regression), using identical
  camera, TF, inputs, dimensions and sampling. Keep the GL baselines intact.

| Test area | Reference directories | Additional assertions |
|---|---|---|
| Filters and layout | `layer_operations`, `imageoperations`, `depthpassthrough`, `multilayers_rendering`, `imagescaling`, `multicanvas` | Compare all layers, dimensions, event routing and cache invalidation after edits. |
| Compute and slices | `volumeoperations`, `volumebinary`, `volumemask`, `slicergl`, `axisalignedcutplanes` | Compare voxel values, axes, units, data/value ranges and model/world matrices. |
| Rays | `entryexit`, `entryexitgeometry`, `capnearclipping`, `anisotropic-dvr`, `raycaster_with_geometry`, `multichannelraycaster` | Compare entry, exit, background occlusion, first hit and linked camera behavior. |
| Mesh and interaction | `geometryshading`, `textured_mesh`, `sphereglyphs`, `ribbonrenderer`, `transformgizmo`, `splitimage` | Test indexed and unindexed draws, mirrored transforms, picking, dragging and resize propagation. |

### Performance and scope decisions

Run a fixed camera path with identical input, viewport and sample rate on the same
machine. Measure first frame separately from warmed median and 95th percentile frame
times. Report CPU preparation, GPU time when timestamp queries are available, waits,
transfer bytes and peak allocation by role. Compare BaseGL, a fully WebGPU network,
WebGPU with a GL canvas and a network alternating GL and WebGPU volume processing.
Include a camera-only change, a transfer-function edit and a changed volume.

**Expansion criteria.** A stable resident network should have zero full-volume
downloads between GPU stages, zero full-frame downloads for native presentation and
zero pipeline compilations during camera-only motion after warm-up. Log histogram
requests, range queries, picking and exports separately. A slow mixed network calls
for moving adjacent processors together first. Investigate sharing only if the
remaining boundary dominates. Review quality, frame time, memory and deployment
cost before committing to broad parity.

The [webminimum application](../../apps/inviwo_webminimum/README.md) uses
[Emdawnwebgpu](https://dawn.googlesource.com/dawn/+/refs/heads/main/src/emdawnwebgpu/pkg/README.md)
and embedded WGSL. Its animation callback advances adapter and device requests
and drains the application queue. The tornado workspace uses a fixed magnitude
range so the volume can stay on the GPU through raycasting and presentation.
Picking, automatic range queries and export still need asynchronous readback.
The optional `webqt` preset embeds the QtWidgets sampling rate control,
transfer-function preview and editor alongside the canvas. The histogram
shows the distribution of the raycaster's input values. Changes to color,
opacity and sampling rate invalidate the running raycaster. The `webeditor`
preset adds QtEditor's network scene, processor list, help browser, network
search and processor properties. Drag processors onto connections or use
**Add** to edit the running network. Undo and redo keep up to 64 states in
memory. The browser can download the edited workspace and open a local
`.inv` file. Import related files together or select a folder to preserve
relative paths. The browser uses Fetch for readers that call
`net::downloadAndCacheIfUrl`. The Files panel can assign a local path or
an HTTP(S) URL to a source processor. See the
[dataset guide](../../apps/inviwo_webminimum/README.md#use-local-datasets).
All three presets
require cross-origin isolation and run Inviwo pool jobs on Emscripten pthreads.
QtWidgets and WebGPU stay on the main thread.
The [sine workspace](../../apps/inviwo_webminimum/sine.inv)
exercises a background volume calculation.

**Next implementation step.** Support world-space selection links on Volume
Slice using the [BaseGL World Position property](../../modules/basegl/src/processors/volumeslicegl.cpp)
as a reference. Transform voxel centers through the volume's coordinate
transformer. Test transformed volumes with different resolutions and
verify that linked changes settle without repeated updates or extra queries.
