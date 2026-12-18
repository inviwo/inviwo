# Inviwo WebAssembly viewers and network editor

This experimental application loads an Inviwo workspace in the browser and
presents one WebGPU canvas. It uses the C++ `InviwoApplication`, workspace deserializer,
processor network and evaluator. The browser supplies the event loop, pointer
input and a WebGPU surface. All presets require Emscripten pthreads and
a cross-origin isolated page. Each produces three static files.

| Preset | Output directory | Interface |
|---|---|---|
| `webminimum` | `build/webminimum/bin` | WebGPU canvas |
| `webqt` | `build/webqt/bin` | WebGPU canvas, sampling rate and transfer-function editor |
| `webeditor` | `build/webeditor/bin` | Network editor, processor list, help, properties and WebGPU canvas |

## Try it

The [default workspace](tornado.inv) generates a 96 × 96 × 96 tornado field,
computes its vector magnitude, raycasts the volume and composites the background.
Drag to rotate and scroll to zoom. Drop a local `.inv` onto the page or press
**Ctrl+O** or **Cmd+O** to run another network. Reload the page to restore the
bundled example.

### Use local datasets

In the editor, click **Files**. In any build you can also drop files onto
the page or use **Ctrl+Shift+O** (**Cmd+Shift+O** on macOS) if the browser
forwards the shortcut.

1. Use **Add files** to import related files together. For a volume, select
   both the `.dat` header and its `.raw` data. Use **Add folder** when files
   reference subfolders. Inviwo keeps the folder name and hierarchy under
   `/files/` in the tab's [in-memory filesystem](https://emscripten.org/docs/api_reference/Filesystem-API.html#memfs).
2. If the folder includes a workspace, click **Open** by its name. Dropping
   a group with exactly one `.inv` or selecting it with **Open…** opens it
   automatically after all the files are available.
3. To use the files in an existing network, add or select a source processor.
   Click its file button under **Properties**, or select its property under
   **Load into**. Choose the `.dat` header and click **Load**. The reader
   follows the header's relative path to the `.raw` file. Properties that
   accept multiple files show checkboxes.

Local imports stay in the tab. Reloading releases them. Importing the same
path again replaces its contents. Load that file again to refresh a processor.
**Save .inv** records references only. Keep the data and the saved workspace
in the same relative layout when you move them. A folder import preserves
relative paths such as `data/torus.dat` and `data/raw/torus.raw`.

### Reference datasets on the web

Use **Files → Add URL** to download a dataset and then **Load** to assign
it to a property. You can also paste an HTTP(S) URL into a file property
or open a workspace that already references a URL. The workspace keeps
the URL, including its query string. Avoid sharing links that contain secrets.
The host can receive requests as soon as the workspace runs.

Serve data from the viewer's origin or enable
[CORS](https://developer.mozilla.org/en-US/docs/Web/HTTP/Guides/CORS)
for the viewer's origin on the dataset server. For public data the server
can send `Access-Control-Allow-Origin: *`. Use HTTPS for a hosted viewer.
Allow access to companion files too. Requests omit credentials. A direct
link to a data file is required. A login page or download portal cannot
be read as a dataset.

The browser implementation of `net::downloadAndCacheIfUrl` uses Fetch.
Readers that use this helper can resolve remote files, including relative
raw files in a DAT volume. A cache miss on the browser thread signals
`net::DownloadPending`. The evaluator leaves the processor invalid and
the viewer retries on completion. Worker threads can wait for the transfer.
`net::urlExists` uses the same mechanism for HEAD requests. Complete
downloads are reused by URL until the page reloads. Files must fit in
browser memory along with their decoded representations.

### Edit the network in `webeditor`

The [network editor](http://127.0.0.1:8768/) starts with the raycaster selected.
Click **Processors**, type `invert` and double-click **Image Invert (WebGPU)**.
It goes between the raycaster and the background. Click **Undo** to restore
the original image or **Redo** to bring the filter back.

With the network in focus, **Ctrl+Z** undoes a change, **Ctrl+Y** redoes it
and **Ctrl+Shift+F** opens **Find**. Use **Cmd** in place of **Ctrl** for
these shortcuts on macOS. The toolbar also works when the browser takes a
shortcut.

- Use **Group by** to organize the list by category, module, ports or usage.
  Toggle **CPU** and **WebGPU** to filter by platform. With the network in focus,
  select a processor and press **D** to find compatible successors.
- Click a result to see its help below the list. Drag the divider to adjust
  the preview. Click **Help** or press **F1** to give it the full sidebar.
  Selecting a network processor updates the help. **Show Help** is also
  available on the processor's context menu. The arrows navigate the help
  history.
- Drag a result to an empty spot or onto a compatible connection. You can
  also select a result and click **Add**, or press **Enter** in the filter
  to add the first match. If you have selected a connection, the processor
  must fit that connection. With a processor selected, **Add** inserts into
  a single compatible outgoing connection or starts a branch.
- Use **Find** to search the current network. Try `raycaster` or
  `tag:webgpu`. Press **Enter** to select the matches or **Escape** to cancel.
- Select a processor to edit its properties. Click the raycaster's transfer
  function gradient to open its floating editor and histogram. **Properties**
  toggles the property panel. On narrow screens tap the active panel button
  again to return to the network.
- Drag processors to rearrange them. Drag from an outport to an inport to
  connect them. Select a connection or processor and press **Delete** or
  **Backspace** to remove it. The network stays editable without an image.
- Right-click a processor and choose **Duplicate** to make a copy. Drag
  between the circular handles on the sides of two processors to open
  **Edit Property Links**. Drag between compatible properties to link them.
  Right-click a link to change direction or remove it.
- Right-click a filter and choose **Delete and Keep Connections** to remove
  it and reconnect compatible ports.
- Use **Fit** to see the network. Ctrl+drag on empty space pans the view
  and Ctrl+scroll zooms it when the browser forwards the gesture.
- **Save .inv** or **Ctrl+S** / **Cmd+S** downloads the current workspace.
  Use **Open…** to reopen it. The file records processors, positions, connections,
  links and property values. The browser keeps up to 64 undo states in memory.
  Save before opening another workspace or reloading the page.

### Edit the raycaster in `webqt`

- Drag **Sampling Rate** horizontally or click the value, type and press Enter.
  Try 0.1 and 1.5 to see how the raycaster samples the field.
- Click the **Transfer Function** gradient or **Edit** to open the editor.
  It starts open beside the canvas on wide screens.
- The blue histogram behind the curve shows the distribution of scalar values
  entering the raycaster. For the tornado, those values are wind speeds.
  Use the **Histogram** menu or press **H** with the graph focused to cycle
  through 100%, 99%, 95%, 90%, logarithmic scaling and off. Changing the
  scale leaves the rendered image unchanged.
- Double-click an empty spot in the graph to add a point. Drag a point
  horizontally to change its scalar or vertically to change its opacity.
  Select a point to edit its color with the wheel or the **Color** field.
  Press Delete with the graph focused to remove selected points.
- Right-click the graph to add points, peaks or combs at the cursor. Right-click
  a point to edit its color, duplicate it or include it in a group. **Transform**
  includes alignment, horizontal flip and resampling. **Simplify** reduces the
  number of control points.
- Right-click the gradient or its label for property actions. The preview
  expands if necessary to fit the menu. Both menus offer **TF Presets**,
  **Colorbrewer Presets** and **Scientific Colormap Presets**. In the graph,
  a preset recolors selected points. Clear the selection to replace the curve.
- **Import TF** reads a local Inviwo `.itf` or compatible color map `.xml` file.
  **Export TF** saves an `.itf` file you can open in desktop Inviwo. Presets
  saved in the browser's in-memory filesystem last until the page reloads.
- The **Reset** button restores the transfer function from the loaded workspace.
  **Close** keeps the edits and collapses the editor.

Opening another workspace discards edits and hides controls for absent properties.
Press Escape to dismiss a menu or click the canvas to close all open submenus.

To exercise the thread pool, drop the [sine workspace](sine.inv) into any
build. The Test Volume Creator processor computes a 128³ scalar
field and its gradient on a worker. The WebGPU raycaster displays the scalar
field when the result reaches the main thread. Opening a new workspace during
the calculation requests cancellation and lets the browser keep processing events.

Try the [ripple workspace](../../modules/webgpu/tests/regression/canvas/canvas.inv)
for a small CPU-generated layer displayed by WebGPU.

## Build from the repository root

Use CMake with preset version 6 support, Ninja, [Emscripten](https://emscripten.org/docs/getting_started/downloads.html)
and a bootstrapped vcpkg checkout containing the baseline in [vcpkg.json](vcpkg.json).
The tested SDK is 5.0.5. These commands assume a POSIX shell and that `EMSDK`
and `VCPKG_ROOT` point to the respective checkouts.

```sh
"$EMSDK/emsdk" install 5.0.5
"$EMSDK/emsdk" activate 5.0.5
source "$EMSDK/emsdk_env.sh"
cmake --preset webminimum
cmake --build --preset webminimum --parallel 4
python3 apps/inviwo_webminimum/serve.py build/webminimum/bin --port 8765
```

Open [the viewer](http://127.0.0.1:8765/) in a WebGPU-capable browser.
The [local server](serve.py) binds to loopback and sets the
[required response headers](#hosting).

To bundle another workspace at startup, reconfigure and rebuild.

```sh
cmake --preset webminimum -DIVW_WEB_WORKSPACE="$PWD/modules/webgpu/tests/regression/canvas/canvas.inv"
cmake --build --preset webminimum
```

Use `cmake --preset webminimum -U IVW_WEB_WORKSPACE` and rebuild to restore
the default. Keep the web build separate from native builds.

## Optional QtWidgets build

The `webqt` preset adds Inviwo's [Qt application base](../../src/qt/applicationbase)
and [QtWidgets module](../../modules/qtwidgets). Qt owns a separate HTML
container alongside the WebGPU canvas. Inviwo's property widget factory creates
the desktop controls. The viewer embeds the `TFPropertyWidgetQt` preview's
own `TFPropertyDialog` in that container. The browser runs both event loops, so
`main` returns without calling `QApplication::exec()`.

Use the same Emscripten and vcpkg environment as above. Set `QT_HOST_PATH` to
the installation prefix of Qt 6.12.1 for your development machine. Set
`QT_WASM_PATH` to a Qt 6.12.1 WebAssembly install with threads, SVG and
[Wasm exceptions enabled](https://doc.qt.io/qt-6/wasm.html#wasm-exceptions).
The standard Qt WebAssembly binaries omit Wasm exceptions.

To build that installation, unpack the
[Qt Base and Qt SVG sources](https://download.qt.io/official_releases/qt/6.12/6.12.1/submodules/)
into `build/qt` and run the following from the repository root.

```sh
export QT_WASM_PATH="$PWD/build/qt/wasm-threads"
mkdir -p build/qt/build-base-threads
(
    cd build/qt/build-base-threads &&
    ../qtbase-everywhere-src-6.12.1/configure -qt-host-path "$QT_HOST_PATH" \
        -platform wasm-emscripten -prefix "$QT_WASM_PATH" -release -optimize-size \
        -feature-thread -feature-wasm-exceptions -nomake examples -nomake tests -pch \
        -no-feature-sql -no-feature-printsupport -no-feature-testlib \
        -no-feature-network -no-feature-concurrent -no-feature-dbus
)
cmake --build build/qt/build-base-threads --parallel 4
cmake --install build/qt/build-base-threads
"$QT_WASM_PATH/bin/qt-cmake" -G Ninja -S build/qt/qtsvg-everywhere-src-6.12.1 \
    -B build/qt/build-svg-threads -DCMAKE_INSTALL_PREFIX="$QT_WASM_PATH" \
    -DCMAKE_BUILD_TYPE=Release -DQT_BUILD_EXAMPLES=OFF -DQT_BUILD_TESTS=OFF
cmake --build build/qt/build-svg-threads --parallel 4
cmake --install build/qt/build-svg-threads
```

Build and serve the Qt viewer separately. If the build directory was
configured with another Qt installation, use `cmake --fresh --preset webqt`
once to clear cached Qt paths.

```sh
cmake --preset webqt
cmake --build --preset webqt --parallel 4
python3 apps/inviwo_webminimum/serve.py build/webqt/bin
```

Open [the Qt viewer](http://127.0.0.1:8767/). To select properties from another
network, configure the paths below and rebuild. Set either path to an empty
string to omit that control.

| CMake setting | Default property path |
|---|---|
| `IVW_WEB_PROPERTY` | `Raycaster.samplingRate` |
| `IVW_WEB_TF_PROPERTY` | `Raycaster.transferFunction` |

Start with numeric properties for the first control. Widgets that open modal
dialogs need additional browser support.
Before distributing a Qt build, review the
[Qt for WebAssembly license options](https://doc.qt.io/qt-6/wasm.html#license).

## Optional Qt network editor build

Use the same Emscripten, vcpkg and threaded Qt environment as `webqt`.
The `webeditor` preset enables `IVW_WEB_NETWORK_EDITOR` and builds the
[QtEditor](../../src/qt/editor) scene, view, processor list, help browser,
network search and property-link dialog. The scene observes the same
`ProcessorNetwork` as the WebGPU preview. Opening **Processors** for the
first time builds the documentation index from the registered processors.

```sh
cmake --preset webeditor
cmake --build --preset webeditor --parallel 2
python3 apps/inviwo_webminimum/serve.py build/webeditor/bin --port 8768
```

The browser uses nonblocking context menus. Drags from the list send Qt
scene events directly to the network's regular drop handler. The desktop
main window, port inspector images, autosave files and plugin discovery
are outside this build. Some registered processors require files, modal
dialogs or GPU readbacks unavailable in the browser. The preview needs one
connected WebGPU canvas.

## Hosting

Serve `index.html`, `inviwo_webminimum.js` and `inviwo_webminimum.wasm` from
the same HTTPS directory. Use MIME type `application/wasm` for the Wasm file
and enable gzip or Brotli. All presets require these HTTP response headers
for shared WebAssembly memory.

```http
Cross-Origin-Opener-Policy: same-origin
Cross-Origin-Embedder-Policy: require-corp
```

In the browser console, `window.crossOriginIsolated` should be `true` and
`typeof SharedArrayBuffer` should return `"function"`.

Upload all three files from the same build. The generated `index.html` requests
the JavaScript and Wasm with a shared `?v=` value derived from both files.
Configure caches to revalidate `index.html` and include the query string in
asset cache keys. This keeps older JavaScript from being paired with a newer
Wasm module, which can cause an `ASM_CONSTS[code] is not a function` error.
If you see that error after upgrading, open the new page once with a fresh
query string such as `/?reload=1` to bypass a cached copy of the old HTML.

## Threading

All presets compile Inviwo and its vcpkg dependencies with `-pthread`.
Emscripten starts four workers before `main`. Inviwo dispatches pool jobs
to one or two background threads depending on hardware concurrency, leaving
capacity for timers and Qt.

QtWidgets, network evaluation and WebGPU calls stay on the browser main
thread. A processor that computes synchronously in `process()` still blocks
the UI. The default tornado source is one example. See
[Qt's multithreading notes](https://doc.qt.io/qt-6/wasm.html#multithreading)
and [Emscripten's pthreads guide](https://emscripten.org/docs/porting/pthreads.html).

## Which networks work?

- Use exactly one `org.inviwo.webgpu.Canvas` and processors
  from Core, Base, WebGPU and BaseWebGPU. The workspace controls the canvas
  resolution. CSS scales it to fit the window.
- Keep GPU outputs on the GPU. Browser device creation and validation are
  asynchronous. Synchronous GPU downloads, automatic GPU range queries, picking
  readbacks and image export are unavailable. For the default field at index 5,
  the example disables **Calculate Data Range** on Vector Magnitude and sets
  its custom range to [0, 0.31349]. Changing the field can require a new range.
- The web manifest contains ten target packages. All presets use
  [Emdawnwebgpu](https://dawn.googlesource.com/dawn/+/refs/heads/main/src/emdawnwebgpu/pkg/README.md)
  from Emscripten and embed the WGSL sources. Native Dawn, Inviwo OpenGL, GLFW,
  Python bindings, image codecs, compressed file I/O, libcurl and dynamic
  modules are excluded. The build tools still use Python. The two Qt presets
  link Qt separately, including Qt's own graphics and image support.
- The animation callback advances WebGPU requests and the front queue.
  It presents a new image only when the canvas input changes or a frame needs
  retrying.

## Browser check

Serve the desired viewer as above. The optional [smoke test](tests/smoke.cjs)
uses Playwright and Chromium only for testing. It checks for the orange and blue
tornado in the rendered image, rotation, zoom, switching to a non-square
workspace, recovery from an unsupported readback and the missing-WebGPU message.

```sh
npm install --prefix build/browser-test --no-audit --no-fund playwright
export PLAYWRIGHT_BROWSERS_PATH="$PWD/build/browser-test/browsers"
build/browser-test/node_modules/.bin/playwright install chromium --only-shell
NODE_PATH="$PWD/build/browser-test/node_modules" node apps/inviwo_webminimum/tests/smoke.cjs
NODE_PATH="$PWD/build/browser-test/node_modules" node apps/inviwo_webminimum/tests/smoke.cjs --qt
NODE_PATH="$PWD/build/browser-test/node_modules" node apps/inviwo_webminimum/tests/smoke.cjs --editor
NODE_PATH="$PWD/build/browser-test/node_modules" node apps/inviwo_webminimum/tests/files.cjs http://127.0.0.1:8768/
```

The [dataset test](tests/files.cjs) renders a torus from a local folder
and from a second HTTP origin, then compares the images. It also checks
cache reuse, missing files, CORS errors and workspace replacement. Run it
with `--example build/torus` in place of the URL to write the sample folder
without launching a browser.

The browser must have a WebGPU adapter. On macOS the test selects Metal for
headless Chromium. All runs check the workers and their versioned URLs,
count browser frames during the sine calculation and verify the rendered
colors. They also switch workspaces during a calculation and check the
missing-isolation message.

The default run uses port 8765. The `--qt` run uses port 8767 and changes the
sampling rate before and after replacing the network. It checks that cycling
the histogram changes only the graph. It uses both context menus to export the TF,
add a point, apply a preset and restore the original image by importing the file.
It also tests moving, recoloring and deleting a point, restoring the curve with
**Reset** and replacing a workspace while a menu is open.

The `--editor` run on port 8768 searches the network, checks both help views,
filters the processor list and drops a processor onto a connection. It checks
undo and redo against the live image and downloaded network. It also tests
keyboard insertion on a narrow screen, duplication, movement, property links,
connections, workspace round trips, context menus, canvas deletion and the
floating transfer-function editor.
