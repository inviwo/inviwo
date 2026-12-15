# WebGPUQt

WebGPUQt registers a native Qt widget for **Canvas (WebGPU)** on macOS.
It depends on QtWidgets and WebGPU. The desktop editor can run WebGPU and
OpenGL canvases side by side. WebGPUQt does not provide an OpenGL context.

Configure the Inviwo worktree with the `web` preset and its optional Dawn feature.

```sh
cmake --preset web -DVCPKG_MANIFEST_FEATURES='python;qt;webgpu' \
    -DIVW_MODULE_WEBGPU=ON -DIVW_MODULE_BASEWEBGPU=ON -DIVW_MODULE_WEBGPUQT=ON
cmake --build ../builds/web --parallel 3 --target inviwo inviwo-integrationtests-webgpuqt
IVW_WEBGPU_REQUIRE_ADAPTER=1 ctest --test-dir ../builds/web -R 'webgpuqt$' --output-on-failure
```

The two tests briefly open windows on the logged-in desktop. The second runs
with `QT_SCALE_FACTOR=2`. When OpenGLQt is available, the same source image also
goes to an OpenGL canvas. When BaseWebGPU and PNG are available, the tests
drive a processor network, resize it and export its visible layer. They also
open the [tornado workspace](../basewebgpu/data/workspaces/webgpu-tornado.inv),
the [two-view example](../basewebgpu/data/workspaces/webgpu-tornado-views.inv),
the [comparison example](../basewebgpu/data/workspaces/webgpu-tornado-compare.inv)
and the [linked slices](../basewebgpu/data/workspaces/webgpu-tornado-slices.inv).
For each workspace they compare every pixel of its PNG export with the rendered
original and reopened copy. The second example checks both sides of the divider,
resizing, per-view mouse positions and wheel control of the slice. The third
drags the divider through the Qt window and scrolls the inset. The fourth
resizes the grid and checks that clicks in all three slice views select the
same voxel across the linked processors. It compares the selected and
hovered speeds with the length of the original tornado vectors, including
after a time step. Changing the XY transfer function recolors the displayed
pixel while preserving the sample and raycast. The derived speed volume
stays on the GPU.

Set `IVW_WEBGPU_TORNADO_PNG`,
`IVW_WEBGPU_VIEWS_PNG`, `IVW_WEBGPU_COMPARE_PNG` and `IVW_WEBGPU_SLICES_PNG`
to separate output file paths to retain the rendered examples.

The window presents a selected color, depth or picking layer. Mouse events use
Inviwo's bottom-left image coordinates. Interaction reads one depth and one
picking pixel on demand. Saving an image requests its selected layer in RAM.
Display currently uses nearest sampling. The context menu supports the standard
image actions. Additional processor-specific menu actions, platform adapters
outside macOS and GPU device recovery are still pending.
