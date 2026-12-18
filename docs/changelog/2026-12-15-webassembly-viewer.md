# WebAssembly viewer for WebGPU workspaces

The experimental `webminimum` preset builds `inviwo_webminimum` with Core, Base,
WebGPU and BaseWebGPU. It runs one workspace on an HTML canvas.
Open a local workspace by dropping its file onto the page or pressing Ctrl+O
or Cmd+O.

Import files together or select a folder to keep paths between a workspace,
a volume header and its raw data. The editor's **Files** panel assigns
imported files and URLs to source properties. The browser fetches remote
datasets asynchronously and caches them for the current tab.

The optional `webqt` preset adds QtWidgets and exposes the raycaster's
sampling rate and transfer-function editor on the same page. The editor
shows a histogram of the input volume behind the curve. For GPU volumes,
WebGPU returns the bin counts asynchronously. Right-click the graph or preview
to edit points, apply presets and import or export a transfer function.
Configure the property paths with `IVW_WEB_PROPERTY` and `IVW_WEB_TF_PROPERTY`.

The `webeditor` preset adds the Qt network scene, processor list, help
browser, network search and property list. Preview a processor's documentation
and drag it onto a connection. Edit properties, undo and redo changes while
the WebGPU canvas updates. Save a workspace as a local `.inv` file and reopen
it in the browser.

All presets require Emscripten pthreads and a cross-origin isolated page.
The Qt builds also require Qt compiled with threads and Wasm exceptions.
See the [viewer guide](../../apps/inviwo_webminimum/README.md) for
the Qt for WebAssembly build settings and browser tests.

In the browser, `webgpu::Runtime::info()` advances pending requests. Wait for
`webgpu::Status::Initializing` to change to `Ready` before evaluating the
network. Synchronous GPU readback is unavailable. Desktop initialization
remains synchronous.
