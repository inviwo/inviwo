// Optional browser integration test. Serve the corresponding web build first.
const assert = require('node:assert/strict');
const fs = require('node:fs/promises');
const path = require('node:path');
const { chromium } = require('playwright');

const root = path.resolve(__dirname, '../../..');
const qt = process.argv.includes('--qt');
const network = process.argv.includes('--editor');
const port = network ? 8768 : qt ? 8767 : 8765;
const url = process.argv.slice(2).find(arg => !arg.startsWith('--')) ||
    `http://127.0.0.1:${port}/`;

async function afterPaint(page) {
    await page.evaluate(() => new Promise(resolve =>
        requestAnimationFrame(() => requestAnimationFrame(() => resolve()))));
}

// Qt dispatches the event, Inviwo evaluates, then the browser composites the
// WebGPU image. Under load these steps can take several animation frames.
async function waitForRender(page, canvas, expected, message) {
    const deadline = Date.now() + 5000;
    do {
        await afterPaint(page);
        const image = await canvas.screenshot();
        if (expected(image)) return image;
    } while (Date.now() < deadline);
    assert.fail(message);
}

async function editSamplingRate(page, controls, canvas) {
    // The Inviwo NumberWidget is drawn by Qt. Exercise it with real mouse
    // and keyboard events and check the separate WebGPU canvas each time.
    const box = await controls.boundingBox();
    const x = box.x + 0.7 * box.width;
    const y = box.y + 26;
    // The label's popup must return to the browser event loop.
    await page.mouse.click(box.x + 40, y, { button: 'right' });
    await afterPaint(page);
    await page.keyboard.press('Escape');
    await afterPaint(page);
    assert(await controls.isVisible());
    const before = await canvas.screenshot();
    await page.mouse.move(x, y);
    await page.mouse.down();
    await page.mouse.move(x - 50, y, { steps: 5 });
    await page.mouse.up();
    const dragged = await waitForRender(page, canvas, image => !before.equals(image),
        'Dragging the Qt field should change the raycast');

    await page.mouse.click(x, y);
    await page.keyboard.press('Home');
    await page.keyboard.press('Shift+End');
    await page.keyboard.type('2.5');
    await page.keyboard.press('Enter');
    await waitForRender(page, canvas, image => !dragged.equals(image),
        'Keyboard editing should change the raycast');
}

async function checkHistogram(page, box) {
    // Sample the graph above the control points and below the labels. The
    // translucent blue fill is the only colored area here on the tornado.
    const clip = { x: Math.round(box.x) + 48, y: box.y + 155, width: 205, height: 300 };
    const expectFill = async visible => {
        const deadline = Date.now() + 5000;
        do {
            await afterPaint(page);
            const { cool } = await imageColors(page, await page.screenshot({ clip }), 20);
            if (visible ? cool > 300 : cool === 0) return;
        } while (Date.now() < deadline);
        assert.fail(visible ? 'Expected the tornado histogram' : 'Expected a clear graph');
    };
    await page.mouse.click(box.x + 155, box.y + 220);
    await page.mouse.move(box.x - 20, box.y + 220);
    await expectFill(true);
    // From 100% cycle through 99%, 95%, 90% and log to off, then back to 100%.
    for (let i = 0; i < 5; ++i) await page.keyboard.press('h');
    await expectFill(false);
    await page.keyboard.press('h');
    await expectFill(true);
}

async function checkTransferFunctionMenus(page, box, canvas, before) {
    // Qt paints the menus itself. Navigate from the ends to avoid depending
    // on where a submenu fits within the panel.
    const choose = async (x, y, ...keys) => {
        await page.mouse.click(box.x + x, box.y + y, { button: 'right' });
        await afterPaint(page);
        for (const key of keys) {
            await page.keyboard.press(key);
            if (key === 'ArrowRight') await afterPaint(page);
        }
        await afterPaint(page);
    };

    // Exercise Qt's file input/download fallback so Playwright can operate
    // the picker without opening a native system dialog.
    await page.evaluate(() => {
        delete window.showOpenFilePicker;
        delete window.showSaveFilePicker;
    });
    const [download] = await Promise.all([
        page.waitForEvent('download', { timeout: 5000 }),
        choose(205, 56, 'End', 'Enter') // Preview > Export TF
    ]);
    const file = await fs.readFile(await download.path());
    assert.match(file.toString(), /<InviwoTransferFunction/);

    // Use different click locations so Qt treats each as a separate menu request.
    await choose(155, 220, 'Home', 'Enter'); // Add TF Point
    const added = await waitForRender(page, canvas, image => !image.equals(before),
        'The graph menu should add a point');
    await page.mouse.click(box.x + box.width - 98, box.y + 56);
    await waitForRender(page, canvas, image => image.equals(before), 'Reset should remove the point');

    await choose(110, 220, 'End', 'ArrowUp', 'ArrowUp', 'ArrowUp', 'ArrowUp', 'ArrowRight', 'Enter');
    await waitForRender(page, canvas, image => !image.equals(before) && !image.equals(added),
        'The first bundled TF preset should change the raycast');
    const [picker] = await Promise.all([
        page.waitForEvent('filechooser', { timeout: 5000 }),
        choose(200, 220, 'End', 'ArrowUp', 'Enter') // Import TF
    ]);
    await picker.setFiles({
        name: download.suggestedFilename(), mimeType: 'application/xml', buffer: file
    });
    await waitForRender(page, canvas, image => image.equals(before),
        'Importing the exported TF should restore the original raycast');
}

async function editTransferFunction(page, controls, canvas) {
    // At 800px the panel starts collapsed. Click the preview, then make room
    // for the editor next to the canvas. Compare only equal-sized renders.
    const collapsed = await controls.boundingBox();
    const editor = page.locator('body.editor-open');
    await page.mouse.click(collapsed.x + collapsed.width / 2, collapsed.y + 66);
    await editor.waitFor();
    await page.setViewportSize({ width: 1280, height: 800 });
    await afterPaint(page);
    const box = await controls.boundingBox();
    const right = box.x + box.width;
    const before = await canvas.screenshot();
    await checkHistogram(page, box);
    assert(before.equals(await canvas.screenshot()), 'Histogram scaling should preserve the raycast');
    await checkTransferFunctionMenus(page, box, canvas, before);
    const changed = (previous, message) => waitForRender(page, canvas,
        image => !previous.equals(image), message);
    const restored = message => waitForRender(page, canvas, image => before.equals(image), message);
    const x = box.x + 155, y = box.y + 355;
    // Qt requires distinct press timestamps. Chromium can dispatch both
    // synthetic clicks in the same millisecond without a small delay.
    const doubleClick = (px, py) => page.mouse.dblclick(px, py, { delay: 40 });
    await doubleClick(x, y);
    const added = await changed(before, 'Adding a transfer-function point should change opacity');
    await page.mouse.move(x, y);
    await page.mouse.down();
    await page.mouse.move(x + 24, y - 80, { steps: 4 });
    await page.mouse.up();
    const moved = await changed(added, 'Dragging a point should change the raycast');

    // Select a hue, then double-click the point to type an exact color.
    await page.mouse.click(right - 102, box.y + 182);
    const recolored = await changed(moved, 'The color wheel should update the selected point');
    await doubleClick(x + 24, y - 80);
    // Let Qt move keyboard focus from the graph to the color field.
    await afterPaint(page);
    await page.keyboard.type('#ff00ff');
    await page.keyboard.press('Enter');
    await changed(recolored, 'The hex field should update the selected point');
    await page.mouse.click(x + 24, y - 80);
    await page.keyboard.press('Delete');
    await restored('Deleting the new point should restore the image');

    await doubleClick(x, y);
    await changed(before, 'Adding another point should change the raycast');
    await page.mouse.click(right - 98, box.y + 56);
    await restored('Reset should restore the loaded transfer function');
    await page.mouse.click(right - 40, box.y + 56);
    await editor.waitFor({ state: 'detached' });
    await afterPaint(page);
    const closed = await controls.boundingBox();
    await page.mouse.click(closed.x + closed.width - 40, closed.y + 66);
    await editor.waitFor();
    await restored('Reopening should preserve the transfer function');

    // Leave the popup open when the next workspace replaces the editor.
    await page.mouse.click(x, y, { button: 'right' });
    await afterPaint(page);
}

async function imageColors(page, screenshot, threshold = 80) {
    // Sample the composited screenshot. The browser may already have discarded
    // the WebGPU canvas texture by the time the test can inspect it.
    return page.evaluate(async ([png, threshold]) => {
        const image = new Image();
        image.src = png;
        await image.decode();
        const context = new OffscreenCanvas(64, 64).getContext('2d');
        context.drawImage(image, 0, 0, 64, 64);
        const { data } = context.getImageData(0, 0, 64, 64);
        let warm = 0, cool = 0;
        for (let i = 0; i < data.length; i += 4) {
            if (data[i] - data[i + 2] > threshold) ++warm;
            if (data[i + 2] - data[i] > threshold) ++cool;
        }
        return { warm, cool };
    }, ['data:image/png;base64,' + screenshot.toString('base64'), threshold]);
}

async function editNetwork(page, canvas, original) {
    // At 1440 x 900 Qt draws the five example processors in one vertical column.
    // Verify edits from the downloaded network and the independent WebGPU image.
    const save = async () => {
        const [download] = await Promise.all([
            page.waitForEvent('download', { timeout: 5000 }),
            page.click('#save')
        ]);
        return fs.readFile(await download.path(), 'utf8');
    };
    const drag = async (x, y, toX, toY) => {
        await page.mouse.move(x, y);
        await page.mouse.down();
        await page.mouse.move(toX, toY, { steps: 10 });
        await page.mouse.up();
        await afterPaint(page);
    };
    const restore = async (xml, name) => {
        const picker = page.waitForEvent('filechooser');
        await page.click('#open');
        await (await picker).setFiles({
            name, mimeType: 'application/xml', buffer: Buffer.from(xml)
        });
        await page.locator('#filename').filter({ hasText: name }).waitFor();
        await canvas.waitFor();
        await afterPaint(page);
    };
    const initial = await save();
    assert.match(initial, /<Connection src="Background.outport" dst="Canvas.inport"/);
    // Duplicate the raycaster. Drag between the side ports, then connect
    // Sampling Rate in the two property trees and delete that link again.
    await page.mouse.click(780, 495, { button: 'right' });
    await afterPaint(page);
    await page.keyboard.press('Home');
    await page.keyboard.press('Enter');
    await afterPaint(page);
    await drag(747, 467, 775, 493);
    await drag(841, 337, 1120, 337);
    assert.match(await save(), /src="Raycaster.samplingRate" dst="Raycaster2.samplingRate"/);
    await page.mouse.click(987, 337, { button: 'right' });
    await afterPaint(page);
    await page.keyboard.press('Home');
    await page.keyboard.press('Enter');
    await afterPaint(page);
    assert.doesNotMatch(await save(), /<PropertyLink [^>]+\.samplingRate"/);
    await restore(initial, 'ports.inv');

    await page.mouse.click(712, 655);
    await page.keyboard.press('Delete');
    await page.getByText(/Connect a ready image/).waitFor();
    assert.doesNotMatch(await save(), /dst="Canvas.inport"/);
    await drag(712, 626, 712, 689);
    await waitForRender(page, canvas, image => original.equals(image),
        'Reconnecting the background should restore the tornado');

    await drag(780, 275, 875, 241);
    assert.match(await save(), /identifier="Tornado".*?<position x="75" y="-225"/s);

    // Find selects matching nodes. Help follows the selection even when the
    // processor list is closed. Qt paints the document into the same canvas.
    await page.mouse.click(638, 77);
    await page.keyboard.type('Raycaster');
    await page.keyboard.press('Enter');
    await afterPaint(page);
    const raycaster = (await save()).match(/<Processor [^>]+identifier="Raycaster".*?<\/Processor>/s);
    assert.match(raycaster?.[0] ?? '', /<selection content="1"/);
    await page.mouse.click(1404, 77);
    const helpTitle = async y => {
        await afterPaint(page);
        return page.screenshot({ clip: { x: 1050, y, width: 360, height: 24 } });
    };
    const raycasterHelp = await helpTitle(137);
    await page.mouse.click(780, 385);
    assert(!raycasterHelp.equals(await helpTitle(137)), 'Help should follow the selected node');
    await page.mouse.click(780, 494);

    // D filters for compatible successors. The list preview should change
    // from the raycaster to Image Invert before the network is edited.
    await page.keyboard.press('d');
    await page.keyboard.type('invert');
    const results = async () => {
        await afterPaint(page);
        return page.screenshot({ clip: { x: 1050, y: 198, width: 360, height: 36 } });
    };
    const withWebGPU = await results();
    await page.mouse.click(1123, 177); // Click the middle of the WebGPU tag
    assert(!withWebGPU.equals(await results()), 'Disabling WebGPU should hide Image Invert');
    // Two clicks inside Qt's double-click interval count as one activation.
    await page.waitForTimeout(550);
    await page.mouse.click(1123, 177);
    assert(withWebGPU.equals(await results()), 'Re-enabling WebGPU should restore Image Invert');
    const preview = await helpTitle(585);
    await page.mouse.click(1190, 221);
    assert(!preview.equals(await helpTitle(585)), 'Selecting a result should show its help');
    assert.doesNotMatch(await save(), /identifier="ImageInvertWebGPU"/);
    await drag(1190, 221, 712, 548);
    const dropped = await waitForRender(page, canvas, image => !original.equals(image),
        'Dropping a processor on a wire should change the live preview');
    assert.match(await save(), /src="Raycaster.outport" dst="ImageInvertWebGPU.inputImage"/);
    // UndoManager coalesces input for 100 ms before committing a state.
    await page.waitForTimeout(150);
    await page.mouse.click(557, 77);
    await waitForRender(page, canvas, image => original.equals(image), 'Undo should restore the image');
    assert.doesNotMatch(await save(), /identifier="ImageInvertWebGPU"/);
    await page.mouse.click(590, 77);
    await waitForRender(page, canvas, image => dropped.equals(image), 'Redo should restore the filter');
    assert.match(await save(), /src="ImageInvertWebGPU.outputImage" dst="Background.inport"/);
    await page.mouse.click(557, 77);
    await waitForRender(page, canvas, image => original.equals(image), 'Undo should remove the filter');

    await page.mouse.click(780, 494);
    await page.mouse.dblclick(1190, 221, { delay: 40 });
    await afterPaint(page);
    await page.mouse.click(1327, 77); // Return to Properties
    const inverted = await waitForRender(page, canvas, image => !original.equals(image),
        'Inserting a processor should change the live preview');
    const colors = await imageColors(page, inverted);
    assert(colors.warm > 10 && colors.cool > 10, 'The inverted image should still contain the volume');
    const edited = await save();
    assert.match(edited, /src="Raycaster.outport" dst="ImageInvertWebGPU.inputImage"/);
    assert.match(edited, /src="ImageInvertWebGPU.outputImage" dst="Background.inport"/);
    await restore(edited, 'inverted.inv');
    assert(inverted.equals(await canvas.screenshot()), 'The saved filter should survive reload');

    // Delete and Keep Connections is the second processor context menu action.
    await page.mouse.click(780, 548, { button: 'right' });
    await afterPaint(page);
    for (const key of ['Home', 'ArrowDown', 'Enter']) await page.keyboard.press(key);
    await waitForRender(page, canvas, image => original.equals(image),
        'Removing the filter should restore the original connections');
    assert.match(await save(), /src="Raycaster.outport" dst="Background.inport"/);
    await restore(initial, 'original.inv');
    await page.mouse.click(780, 713);
    await page.keyboard.press('Backspace');
    await page.getByText(/Add a WebGPU canvas/).waitFor();
    assert.doesNotMatch(await save(), /type="org.inviwo.webgpu.Canvas"/);

    await restore(initial, 'properties.inv');
    await page.mouse.click(1230, 216); // Transfer function in the processor property list
    await afterPaint(page);
    await page.mouse.dblclick(850, 495, { delay: 40 });
    await waitForRender(page, canvas, image => !original.equals(image),
        'The floating transfer-function editor should update the preview');
    await restore(initial, 'tornado.inv');
    assert(original.equals(await canvas.screenshot()));

    // On a narrow screen the panel buttons move to a second row and only
    // one pane fits. Add from the filter without dragging onto a hidden scene.
    const desktop = page.viewportSize();
    await page.setViewportSize({ width: 390, height: 900 });
    await afterPaint(page);
    const { y } = await page.locator('#properties').boundingBox();
    await page.mouse.click(65, y + 57);
    await afterPaint(page);
    await page.keyboard.type('invert');
    await page.keyboard.press('Enter');
    await afterPaint(page);
    assert.match(await save(), /src="Raycaster.outport" dst="ImageInvertWebGPU.inputImage"/);
    await page.setViewportSize(desktop);
    await restore(initial, 'desktop.inv');
    assert(original.equals(await canvas.screenshot()));
}

async function check(browser) {
    const viewport = network ? { width: 1440, height: 900 } : { width: 800, height: 600 };
    const page = await browser.newPage({ viewport });
    const errors = [];
    page.on('pageerror', error => errors.push(error.message));
    const versions = new Map();
    page.on('request', request => {
        const { pathname, searchParams } = new URL(request.url());
        const asset = pathname.match(/\/inviwo_webminimum\.(js|wasm)$/);
        if (asset) versions.set(asset[1], searchParams.get('v'));
    });
    const canvas = page.locator('#canvas');
    const controls = page.locator('#properties');
    const status = page.locator('#status');
    const waitForCanvas = async (width, height) => {
        await page.waitForFunction(([w, h]) => {
            const c = document.querySelector('#canvas');
            return !c.hidden && c.width === w && c.height === h;
        }, [width, height]);
    };

    await page.goto(url);
    await waitForCanvas(512, 512);
    assert.match(versions.get('js') ?? '', /^[a-f0-9]{16}$/, 'Expected a versioned viewer');
    assert.equal(versions.get('wasm'), versions.get('js'), 'JS and Wasm must share a cache key');
    assert(await page.evaluate(() => crossOriginIsolated && typeof SharedArrayBuffer === 'function'));
    assert(page.workers().length > 0, 'Emscripten should have started the worker pool');
    for (const worker of page.workers()) {
        assert.equal(new URL(worker.url()).searchParams.get('v'), versions.get('js'));
    }
    assert.equal(await controls.isVisible(), qt || network);
    const first = await canvas.screenshot();
    const colors = await imageColors(page, first);
    assert(colors.warm > 10 && colors.cool > 10, 'Expected the orange and blue tornado');
    if (network) await editNetwork(page, canvas, first);

    await page.mouse.move(350, 260);
    await page.mouse.down();
    await page.mouse.move(445, 330, { steps: 4 });
    await page.mouse.up();
    const rotated = await canvas.screenshot();
    assert(!first.equals(rotated), 'Dragging should rotate the tornado');
    await page.mouse.wheel(0, -100);
    await afterPaint(page);
    assert(!rotated.equals(await canvas.screenshot()), 'Scrolling should zoom');
    if (qt) {
        await editSamplingRate(page, controls, canvas);
        await editTransferFunction(page, controls, canvas);
    }

    const picker = page.locator('#workspace');
    const ripple = await fs.readFile(path.join(root, 'modules/webgpu/tests/regression/canvas/canvas.inv'), 'utf8');
    // TestVolumeCreator uses PoolProcessor to calculate a 128³ scalar field
    // and its gradient. Count browser frames while awaiting the first image.
    await page.evaluate(() => {
        const canvas = document.querySelector('#canvas');
        window.pendingFrames = 0;
        function countFrames() {
            if (!canvas.hidden && canvas.width === 480) return;
            if (canvas.hidden) ++window.pendingFrames;
            requestAnimationFrame(countFrames);
        }
        requestAnimationFrame(countFrames);
    });
    await picker.setInputFiles(path.join(__dirname, '../sine.inv'));
    await waitForCanvas(480, 480);
    const frames = await page.evaluate(() => window.pendingFrames);
    assert(frames > 0, 'The browser should keep drawing frames while the volume is computed');
    const sineColors = await imageColors(page, await canvas.screenshot());
    assert(sineColors.warm > 10 && sineColors.cool > 10,
        'The first image should show the pink and cyan sine field');
    console.log(`Observed ${page.workers().length} workers and ${frames} frames during loading`);
    if (qt) await editSamplingRate(page, controls, canvas);

    // Interrupt a job with a disconnected canvas. A leaked background job
    // would leave the viewer waiting forever for an image here.
    await picker.setInputFiles(path.join(__dirname, '../sine.inv'));
    await status.filter({ hasText: /Loading sine\.inv/ }).waitFor();
    await afterPaint(page);
    const disconnected = ripple.replace('<Connection src="LayerToImage.outport" dst="Result.inport" />', '');
    await picker.setInputFiles({
        name: 'disconnected.inv', mimeType: 'application/xml', buffer: Buffer.from(disconnected)
    });
    await status.filter({ hasText: network ? /Connect a ready image/ : /network produced no image/i }).waitFor();

    // Drop a different, non-square network, without a WebGPU compute processor.
    await page.evaluate(xml => {
        const dataTransfer = new DataTransfer();
        dataTransfer.items.add(new File([xml], 'ripple.inv'));
        window.dispatchEvent(new DragEvent('drop', { dataTransfer }));
    }, ripple);
    await waitForCanvas(256, 192);
    assert.equal(await controls.isVisible(), network, 'The ripple has neither raycaster property');
    assert.equal(await page.locator('body.editor-open').count(), 0);
    const box = await canvas.boundingBox();
    assert(Math.abs(box.width / box.height - 4 / 3) < 0.01);

    // The desktop example asks for a synchronous GPU range readback. A failed
    // evaluation must leave the viewer able to open the next workspace.
    // The full scene reports evaluation errors on the processor itself.
    const failure = network
        ? page.waitForEvent('console', msg => /readback/i.test(msg.text()))
        : status.filter({ hasText: /readback/i }).waitFor();
    await picker.setInputFiles(path.join(root, 'modules/basewebgpu/data/workspaces/webgpu-tornado.inv'));
    await failure;
    // Arm Playwright's file chooser interception while Qt finishes the network
    // update. An immediate shortcut can race the browser enabling interception.
    const fileChooser = page.waitForEvent('filechooser');
    await afterPaint(page);
    await page.keyboard.press('Control+o');
    await (await fileChooser).setFiles(path.join(__dirname, '../tornado.inv'));
    // Both workspaces have a 512 x 512 canvas. Wait for the new file to load.
    await page.waitForFunction(() => document.querySelector('#filename').textContent === 'tornado.inv');
    await waitForCanvas(512, 512);
    assert.equal(await controls.isVisible(), qt || network);
    if (qt) {
        await page.locator('body.editor-open').waitFor();
        await editSamplingRate(page, controls, canvas);
    }
    assert.deepEqual(errors, []);

    // Exercise the feature check without depending on a second physical adapter.
    await page.addInitScript(() => Object.defineProperty(navigator, 'gpu', { value: undefined }));
    await page.reload();
    await page.getByText(/does not provide WebGPU/).waitFor();
    assert(await canvas.isHidden());
    await page.addInitScript(() => Object.defineProperty(window, 'crossOriginIsolated', { value: false }));
    await page.reload();
    await page.getByText(/needs cross-origin isolation/).waitFor();
    assert(await canvas.isHidden());
    assert.deepEqual(errors, []);
}

(async () => {
    const args = process.platform === 'darwin' ? ['--use-angle=metal'] : [];
    const browser = await chromium.launch({ args });
    try {
        await check(browser);
        console.log('WebGPU viewer smoke test passed');
    } finally {
        await browser.close();
    }
})().catch(error => {
    console.error(error);
    process.exitCode = 1;
});
