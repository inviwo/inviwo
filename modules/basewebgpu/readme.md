# BaseWebGPU

Compute and rendering processors using the native WebGPU module and standard Inviwo data ports.
Enable WebGPU and BaseWebGPU together with the optional `webgpu` vcpkg feature.

Open [Tornado speed](data/workspaces/webgpu-tornado.inv) in the editor with
[WebGPUQt](../webgpuqt/readme.md) enabled on macOS. The example creates the
vector field procedurally. Rotate the camera on the canvas, change the
transfer function on **Analytic raycaster** or edit **Index** on **Tornado field**
to change the flow. Use the canvas save property to export a frame.

[Tornado speed and axial slice](data/workspaces/webgpu-tornado-views.inv)
displays the same field in two views. Drag on the left to orbit the camera.
Scroll over the right pane to move through the volume. The slice starts at
plane 48 of 96. Edit **Vertical Split** on **Volume and slice** to change the
width of each pane. **Voxel resolution** requests a 96 × 96 slice, then
scales it to the pane before the transfer function colors it.

Open [Tornado comparison](data/workspaces/webgpu-tornado-compare.inv)
to compare color and grayscale at the same camera position. Drag the central
handle across the volume. Scroll inside the lower-right inset to change its
slice without moving the camera.

Open [Tornado and linked slices](data/workspaces/webgpu-tornado-slices.inv)
to explore one voxel in three planes. The upper left shows the raycast.
The upper right shows XY, the lower left YZ and the lower right XZ. Click
or drag in a slice to move all three crosshairs. Scroll in a pane to move
perpendicular to that plane. Drag a divider to give a pane more room.
Open **Sampling Query** on **X-Y plane** to see the selected voxel and its
speed. To inspect the XY view with the mouse while keeping the linked
indices fixed, turn off **Position Selection → Enable Picking** on that plane.

## Local build

```sh
cmake --preset web -DVCPKG_MANIFEST_FEATURES='python;qt;webgpu' \
    -DIVW_MODULE_WEBGPU=ON -DIVW_MODULE_BASEWEBGPU=ON
cmake --build ../builds/web --parallel 3 --target \
    inviwo-unittests-webgpu inviwo-unittests-basewebgpu \
    inviwo-integrationtests-webgpu inviwo-integrationtests-basewebgpu
IVW_WEBGPU_REQUIRE_ADAPTER=1 ctest --test-dir ../builds/web -R 'webgpu$' --output-on-failure
```

For the example workspaces on macOS, also set `-DIVW_MODULE_WEBGPUQT=ON`
and build the `inviwo` target. Keep the module overrides on subsequent
configurations. The integration tests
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
a single axis-aligned slice. It accepts vertical wheel steps and accumulates
fractional steps from a trackpad. Disable **Handle Interaction Events** to
pass those events upstream. These processors accept UInt8 or Float32 data.

In [Volume Slice](tests/regression/volumeslice/volumeslice.inv), use
**Transformations** to rotate counterclockwise in 90° steps, then flip
horizontally or vertically. The slice fills the requested output size.
Under **Position Selection**, turn on **Enable Picking** to select a voxel
with the left mouse button. The indicator marks the voxel center. Its size
sets the distance in pixels from the center to the edge of the square.
You can hide it and keep picking enabled.

To synchronize slices of the same volume, link **X Volume Position**,
**Y Volume Position** and **Z Volume Position** between the processors in
both directions. The three indices start at one. Selecting a voxel updates
the two in-plane indices. Scrolling changes only the perpendicular index.

For a color slice, enable **Transfer Function Properties**. **Channel**
chooses the component in both grayscale and color modes. The volume data
range maps that component to the transfer function. **Alpha Offset** adds
opacity up to 1 without changing RGB. See the [Mapped canvas](tests/regression/volumeslice/Mapped.png)
on **ColorSlice** in the [Volume Slice workspace](tests/regression/volumeslice/volumeslice.inv).
It maps the second component of the tornado field with a blue-to-orange
transfer function and an alpha offset of 0.18.

**Sampling Query** is off by default. With picking enabled it follows the
selected indices, even if another slice changes them or the indicator is
hidden. With picking disabled, move the mouse over the slice to sample it.
**Voxel Position** shows one-based indices. Three zeros mean no sample.
**Sample Output** shows the stored channels before display mapping.
**Normalized Output** uses the data type's range for integers and leaves
floating-point values unchanged. Unused components are zero. Each new
voxel requires one synchronous GPU read. Moving within the same voxel
reuses the value until the input changes.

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

## Color filters

The grayscale, binary and color mapping processors accept either a layer or
an image through separate processor types. Layer filters include an **Enabled**
bypass. Image filters pass through depth, picking and additional color layers.
Choose between perceived, relative, average or single-channel luminance.
**Image Gamma** raises each RGB component to the selected power and keeps alpha.

Binary filters compare the selected channel to the threshold in texture units.
**Image Binary** writes a UInt8 mask. **Layer Binary** retains the input component
precision. Mapping normalizes by the layer data range before applying the
transfer function. **Image Channel Select** produces a scalar layer with
luminance swizzle. **Image Channel Combine** requires matching image dimensions,
promotes mixed input precision to Float32 and accepts an optional alpha image.
It preserves the first input's depth, picking and additional color layers.

**Image Layer** displays a color, depth or picking layer. **Image Composite**
uses depth to select the front layer and composites it over the back layer.
**Image Mixer** offers twelve modes including weighted mixing, overlay,
difference and hard light. Both inputs must have equal dimensions. The mixer
keeps the first nonempty picking ID, while the compositor resolves picking by
depth and opacity.

**Image Normalization** stretches the stored RGB channels while keeping alpha.
**Layer Normalization** includes all stored channels. Choose a shared range,
separate channel ranges or a manual interval. The automatic modes read back
eight bytes per channel when the input changes. **Sign Normalized** uses a
symmetric interval around zero. Float32 retains signed values directly and
UInt8 stores them with a value range of −1 to 1. Samples outside the selected
interval are clipped. Non-finite samples and zero-width intervals return zero.

## Neighborhood filters

**Image Gradient** and **Layer Gradient** compute a two-component Float32
gradient of a selected channel using the layer's physical basis. **Jacobian2D**
stores derivatives along X in RG and derivatives along Y in BA. Disable
**Renormalization** for derivatives per pixel.

**Image Find Edges** mixes edge strength with the source color. **Image High
Pass** can sharpen the image. **Image Low Pass** applies a Gaussian (sigma
0–100) or box filter to the first color layer. It returns one color layer with
fresh depth and picking. A one-pixel kernel leaves the color unchanged.

## Image sizes and layout

| Processor | Behavior |
|---|---|
| **Image Resample** | Use the input size, follow downstream resize events or enter a custom resolution. Choose bilinear or bicubic filtering. |
| **Image Scaling** | Request a smaller or larger image upstream, then scale it to the output size. At 200% a 640 × 320 view requests 320 × 160. **Absolute** fixes the upstream resolution. Disabled and 100% modes pass the input through. |
| **Image Subset** | Select X and Y pixel ranges. The end of each range is exclusive. Drag with the left mouse button, one finger on a touch screen or two on a trackpad to pan within the source. |
| **Image Layout** | Connect images in pane order. Use a single view, horizontal or vertical splits, a four-way split, either three-plus-one arrangement or equal rows or columns. Empty panes show grayscale noise. |
| [**Row Layout**](tests/regression/rowlayout/rowlayout.inv) | Place images from left to right. The example sorts by processor identifier. |
| [**Column Layout**](tests/regression/columnlayout/columnlayout.inv) | Stack images from top to bottom. Drag a horizontal divider to change the requested heights. |
| [**Grid Layout**](tests/regression/gridlayout/gridlayout.inv) | Fill a square grid from top to bottom, then move to the next column. Unused cells stay transparent. |
| **Split Image** | Compare aligned images at full size. The first input is on the left or top. Select a handle, divider, line or invisible drag area. Disable **Handle Bar** to remove the pickable divider. |
| **Image Overlay** | Add one inset with an optional border. Set size and position independently in pixels or relative to the main image. **Overlay Interaction** routes pointer events inside the inset to its input. Enable **Pass Events on to Main View** to forward unhandled events. |

These processors sample the first color layer of a UInt8 or Float32 image.
They copy depth and picking from the same nearest source pixel. Resampling,
scaling and cropping preserve the source color format. Layout, split and
overlay rendering produce RGBA UInt8. A full-size crop passes the original
image through with all its layers.

For Row, Column and Grid Layout, choose **Input Mode** before connecting
images. **Multi** accepts several image connections. Sort by connection order,
processor identifier, display name or X position in the network editor.
**Sequence** places each frame in its own cell in sequence order.
Fixed-size images fit inside their cells with their aspect ratio intact.
Use **Split Evenly** to reset the dividers. Text labels are currently
available in BaseGL.

## Mesh rendering

**Mesh 2D Renderer (WebGPU)** uses an orthographic frustum. **Mesh Renderer
(WebGPU)** uses a camera, depth test and face culling. Both render unlit meshes
with optional vertex colors, UInt32 picking IDs and a background image. **Mesh
Picking (WebGPU)** registers a picking action for one mesh, highlights it on
hover and moves it on drag. The renderer currently supports RGBA UInt8 and
Float32 backgrounds, with alpha blending for 2D UInt8 targets.

## Regression tests

Every registered processor has a self-contained [regression workspace](tests/regression)
with one reference PNG per canvas. The [WebGPU Canvas case](../webgpu/tests/regression/canvas/canvas.inv)
uses a procedural layer from Base. To exercise all cases without opening the editor,
run this command from the worktree root.

```sh
IVW_WEBGPU_REQUIRE_ADAPTER=1 ../builds/web/bin/inviwo-unittests-basewebgpu \
    --gtest_filter='WebGPURegression.*'
```

The test checks that each processor contributes to a fixed-size canvas.
With the PNG module enabled it also compares each channel to the reference
with a tolerance of one 8-bit step. For the editor's exact image comparisons
on macOS, build `inviwo` with WebGPUQt and PNG and use a Python environment
with the [regression runner](../../tools/regression.py) dependencies installed.

```sh
mkdir -p ../builds/web/webgpu-regression
python3 tools/regression.py -i ../builds/web/bin/inviwo.app/Contents/MacOS/inviwo \
    -m modules --include 'webgpu/' -o ../builds/web/webgpu-regression --summary
```

Open `../builds/web/webgpu-regression/report.html` to inspect the results.
For a new processor, use the last component of its class identifier in
lowercase for both the directory and the workspace name. For example,
`org.inviwo.webgpu.GridLayout` maps to `tests/regression/gridlayout/gridlayout.inv`.
Save each reference beside the workspace as `<canvas identifier>.png`.

See the [design and test results](../../docs/markdown/WebGPUBackend.md#phase-6-common-workflows).
