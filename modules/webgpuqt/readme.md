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
open the [tornado workspace](../basewebgpu/data/workspaces/webgpu-tornado.inv)
and compare every pixel of its PNG export with the rendered original and
reopened copy. Set `IVW_WEBGPU_TORNADO_PNG` to an output file path
to retain the rendered example.

The window presents a selected color, depth or picking layer. Mouse events use
Inviwo's bottom-left image coordinates. Interaction reads one depth and one
picking pixel on demand. Saving an image requests its selected layer in RAM.
Display currently uses nearest sampling. The context menu supports the standard
image actions. Additional processor-specific menu actions, platform adapters
outside macOS and GPU device recovery are still pending.
