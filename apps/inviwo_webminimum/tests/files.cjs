// Optional Playwright check. The dataset server is on a different loopback
// origin, so this also exercises real browser CORS enforcement.
const assert = require('node:assert/strict');
const fs = require('node:fs/promises');
const http = require('node:http');
const os = require('node:os');
const path = require('node:path');
const { chromium } = require('playwright');

const viewer = process.argv[2] || 'http://127.0.0.1:8768/';

function volume() {
    const raw = Buffer.alloc(48 ** 3);
    let i = 0;
    for (let z = 0; z < 48; ++z) {
        for (let y = 0; y < 48; ++y) {
            for (let x = 0; x < 48; ++x) {
                const r = Math.hypot(Math.hypot(x - 23.5, y - 23.5) - 14, z - 23.5);
                raw[i++] = Math.max(0, 255 * (1 - r / 9));
            }
        }
    }
    return raw;
}

const header = 'ObjectFileName: raw/torus.raw\nResolution: 48 48 48\nFormat: UINT8\nDataRange: 0 255\n';
const raw = volume();

// Reuse the camera, transfer function and canvas from the embedded example.
async function workspace(absolute, relative = '') {
    const example = await fs.readFile(path.join(__dirname, '../tornado.inv'), 'utf8');
    const source = [
        '<Processor type="org.inviwo.VolumeSource" identifier="Source" displayName="Volume Source">',
        '    <PortGroups />',
        '    <Properties>',
        '        <Property type="org.inviwo.FileProperty" identifier="filename">',
        '            <absolutePath content="' + absolute + '" />',
        '            <workspaceRelativePath content="' + relative + '" />',
        '        </Property>',
        '    </Properties>',
        '    <MetaDataMap>',
        '        <MetaDataItem type="org.inviwo.ProcessorMetaData" key="org.inviwo.ProcessorMetaData">',
        '            <position x="0" y="-100" />',
        '            <visibility content="1" />',
        '            <selection content="1" />',
        '        </MetaDataItem>',
        '    </MetaDataMap>',
        '</Processor>'
    ].join('\n            ');
    return example.replace(/<Processor type="org.inviwo.VolumeCreator".*?<\/Processor>\s*<Processor type="org.inviwo.webgpu.VectorMagnitude".*?<\/Processor>/s, source)
        .replace('org.inviwo.VolumeCreator', 'org.inviwo.VolumeSource')
        .replace(/ +<Processor content="org.inviwo.webgpu.VectorMagnitude" \/>\n/, '')
        .replace(/ +<Connection src="Tornado.volume".*?\n/, '')
        .replace('Speed.outputVolume', 'Source.data')
        .replace('Tornado speed', 'Torus');
}

async function exampleFolder(root) {
    await fs.mkdir(path.join(root, 'data/raw'), { recursive: true });
    await fs.writeFile(path.join(root, 'torus.inv'), await workspace('', 'data/torus.dat'));
    await fs.writeFile(path.join(root, 'data/torus.dat'), header);
    await fs.writeFile(path.join(root, 'data/raw/torus.raw'), raw);
}

function datasetServer(requests) {
    return http.createServer((req, res) => {
        requests.push(req.url);
        if (req.url !== '/blocked.dat') res.setHeader('Access-Control-Allow-Origin', '*');
        res.setHeader('Cache-Control', 'no-store');
        const body = req.url.endsWith('/raw/torus.raw') ? raw
            : req.url.endsWith('.dat') || req.url.startsWith('/data/torus.dat?') ? header : null;
        setTimeout(() => {
            res.writeHead(body ? 200 : 404);
            res.end(body);
        }, req.url === '/slow.dat' ? 2000 : 120);
    });
}

async function test(page, folder, origin, requests) {
    const errors = [];
    page.on('pageerror', e => errors.push(e.message));
    page.setDefaultTimeout(10000);
    await page.goto(viewer);
    const canvas = page.locator('#canvas');
    const dialog = page.locator('#files');
    await canvas.waitFor();
    const editor = await page.locator('#manage').isVisible();
    const openFiles = async () => {
        if (editor) await page.click('#manage');
        else await page.keyboard.press('Control+Shift+o');
        await dialog.waitFor();
    };
    const openWorkspace = async (name, xml) => {
        await page.locator('#workspace').setInputFiles({
            name, mimeType: 'application/xml', buffer: Buffer.from(xml)
        });
        await page.waitForFunction(name => document.querySelector('#filename').textContent === name, name);
    };
    const save = async () => {
        const [download] = await Promise.all([page.waitForEvent('download'), page.click('#save')]);
        return fs.readFile(await download.path(), 'utf8');
    };
    const expectImage = async expected => {
        const deadline = Date.now() + 10000;
        await canvas.waitFor();
        do {
            const image = await canvas.screenshot();
            if (expected.equals(image)) return;
        } while (Date.now() < deadline);
        assert.fail('The rendered volume should match the local example');
    };
    const initial = await canvas.screenshot();
    await openFiles();
    await page.locator('#local-folder').setInputFiles(folder);
    const rows = page.locator('#file-list');
    await rows.getByText('/files/torus/data/raw/torus.raw', { exact: true }).waitFor();
    await rows.getByRole('button', { name: 'Open' }).click();
    await canvas.waitFor();
    const local = await canvas.screenshot();
    assert(!initial.equals(local));
    const bright = await page.evaluate(async data => {
        const img = await createImageBitmap(await (await fetch('data:image/png;base64,' + data)).blob());
        const ctx = document.createElement('canvas').getContext('2d');
        ctx.drawImage(img, 0, 0, 64, 64);
        const rgba = ctx.getImageData(0, 0, 64, 64).data;
        return rgba.filter((value, i) => i % 4 === 0 && value > 150).length;
    }, local.toString('base64'));
    assert(bright > 100, 'The local torus should be visible');
    if (editor) assert.match(await save(), /workspaceRelativePath content="data\/torus.dat"/);

    // HTTP GET for the header, then another one for its relative raw file.
    const url = origin + '/data/torus.dat?snapshot=42';
    await openWorkspace('remote.inv', await workspace(url));
    await expectImage(local);
    assert.deepEqual(requests, ['/data/torus.dat?snapshot=42', '/data/raw/torus.raw']);
    if (editor) {
        const saved = await save();
        assert(saved.includes('absolutePath content="' + url + '"'));
        await openWorkspace('saved.inv', saved);
        await expectImage(local);
        assert.equal(requests.length, 2, 'The cache should avoid repeat transfers');
    }

    if (editor) {
        await openWorkspace('source.inv', await workspace(''));
        await canvas.waitFor();
        await page.mouse.click(1408, 154); // File button of the selected Volume Source
        await dialog.waitFor();
        assert.equal(await page.locator('#file-target').inputValue(), 'Source.filename');
        const files = [
            { name: 'local.dat', buffer: Buffer.from(header.replace('raw/torus.raw', 'local.raw')) },
            { name: 'local.raw', buffer: raw }
        ].map(file => ({ ...file, mimeType: 'application/octet-stream' }));
        await page.locator('#local-files').setInputFiles(files);
        await rows.getByText('/files/local.dat', { exact: true }).click();
        await page.click('#use-files');
        await expectImage(local);
        assert.match(await save(), /absolutePath content="\/files\/local.dat"/);
    }
    await openFiles();
    const addUrl = async address => {
        await page.fill('#dataset-url', address);
        await page.click('#url-form button');
    };
    await addUrl(origin + '/missing');
    await page.locator('#file-error').filter({ hasText: 'HTTP 404' }).waitFor();
    await addUrl(origin + '/blocked.dat');
    await page.locator('#file-error').filter({ hasText: 'CORS' }).waitFor();
    await addUrl(origin + '/other/torus.dat');
    await rows.getByText(origin + '/other/torus.dat', { exact: true }).waitFor();
    assert.equal(await rows.getByText(origin + '/data/torus.dat', { exact: true }).count(), 1);
    if (editor) {
        await page.click('#use-files');
        await expectImage(local);
        assert((await save()).includes('absolutePath content="' + origin + '/other/torus.dat"'));
    } else {
        await page.click('#close-files');
    }

    // Drop a different workspace before the previous source has finished.
    const request = page.waitForRequest(origin + '/slow.dat');
    await openWorkspace('slow.inv', await workspace(origin + '/slow.dat'));
    await request;
    await openWorkspace('again.inv', await workspace(url));
    await expectImage(local);
    assert(await page.locator('#activity').isHidden());
    assert.deepEqual(errors, []);
    console.log('Folder, local volume, cross-origin volume, cache and error recovery passed');
}

async function main() {
    const temp = await fs.mkdtemp(path.join(os.tmpdir(), 'inviwo-files-'));
    const folder = path.join(temp, 'torus');
    const requests = [];
    const server = datasetServer(requests);
    let browser;
    try {
        await exampleFolder(folder);
        await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
        const args = process.platform === 'darwin' ? ['--use-angle=metal'] : [];
        browser = await chromium.launch({ args });
        const page = await browser.newPage({ viewport: { width: 1440, height: 900 } });
        await test(page, folder, 'http://127.0.0.1:' + server.address().port, requests);
    } finally {
        if (browser) await browser.close();
        server.close();
        await fs.rm(temp, { recursive: true, force: true });
    }
}

const run = process.argv[2] === '--example' ? exampleFolder(process.argv[3]) : main();
run.catch(error => {
    console.error(error);
    process.exitCode = 1;
});
