// Embedded in index.html by generate-page.cmake. File data stays in MEMFS.
// A network property holds its original URL, never the temporary cache filename.
function setupFiles(app, picker) {
  const byId = id => document.getElementById(id);
  const dialog = byId('files');
  const target = byId('file-target');
  const list = byId('file-list');
  const use = byId('use-files');
  const activity = byId('activity');
  const error = byId('file-error');
  const library = new Map();
  const requests = new Map();
  let selected = new Set();
  let importing = false;
  let nextId = 0;
  const pending = new Set();

  const workspace = name => /\.inv$/i.test(name);
  const size = n => n >= 1048576 ? (n / 1048576).toFixed(1) + ' MiB'
    : n >= 1024 ? (n / 1024).toFixed(1) + ' KiB' : n + ' B';

  function message(text = '', failed = false) {
    activity.hidden = !text || dialog.open;
    activity.classList.toggle('error', failed);
    activity.querySelector('span').textContent = text;
    error.hidden = !failed;
    error.textContent = failed ? text : '';
  }
  app.fileTargets = [];
  app.fileError = text => message(text, true);

  function openWorkspace(path) {
    dialog.close();
    // Keep completed downloads across workspaces. An outstanding request from
    // the previous network must not delay the new one or publish a stale error.
    for (const [key, request] of requests) {
      if (request.pending) request.cancel();
      if (request.error || request.pending) requests.delete(key);
    }
    pending.clear();
    app._downloadsChanged(0, false);
    message();
    const name = path.split('/').pop();
    byId('filename').textContent = name;
    showStatus('Loading ' + name + '…');
    app.fileArguments = [path];
    app._reloadWorkspace();
  }

  function currentTarget() {
    return app.fileTargets.find(item => item.path === target.value);
  }

  function updateSelection() {
    const input = currentTarget();
    use.disabled = importing || !selected.size || !input;
    const hint = byId('file-hint');
    if (importing) hint.textContent = 'Reading files…';
    else if (pending.size) hint.textContent = 'Downloading…';
    else if (!input) hint.textContent = app._saveWorkspace
      ? 'Add a source processor to use a data file.' : 'Open a workspace to use these files.';
    else if (selected.size) hint.textContent = selected.size + ' selected';
    else hint.textContent = input.directory ? 'Choose a folder.' : input.many
      ? 'Choose one or more files.' : 'Choose a file.';
  }

  function render() {
    if (!dialog.open) return;
    const input = currentTarget();
    const items = new Map();
    let bytes = 0;
    for (const [path, item] of library) {
      bytes += item.size;
      if (input?.directory) {
        if (!path.startsWith('/files/')) continue;
        for (let folder = path.slice(0, path.lastIndexOf('/')); folder;
             folder = folder.slice(0, folder.lastIndexOf('/'))) {
          items.set(folder, {label: folder + '/'});
        }
      } else {
        items.set(path, item);
      }
    }
    byId('file-summary').textContent = library.size + (library.size === 1 ? ' file · ' : ' files · ') + size(bytes);
    const rows = document.createDocumentFragment();
    if (!items.size) {
      const empty = document.createElement('p');
      empty.textContent = 'Add local files, a folder or a dataset URL to get started.';
      rows.append(empty);
    }
    for (const [path, item] of items) {
      const row = document.createElement(item.workspace ? 'div' : 'label');
      row.className = 'row';
      const name = document.createElement('span');
      name.textContent = item.label;
      if (item.workspace) {
        const open = document.createElement('button');
        open.textContent = 'Open';
        open.disabled = importing;
        open.onclick = () => openWorkspace(path);
        row.append(name, open);
      } else {
        const choice = document.createElement('input');
        choice.type = input?.many ? 'checkbox' : 'radio';
        choice.name = 'dataset';
        choice.value = path;
        choice.disabled = !input;
        choice.checked = selected.has(path);
        choice.onchange = () => {
          if (!input.many) selected.clear();
          if (choice.checked) selected.add(path);
          else selected.delete(path);
          updateSelection();
        };
        row.append(choice, name);
      }
      if (item.size !== undefined) {
        const bytes = document.createElement('small');
        bytes.textContent = size(item.size);
        row.append(bytes);
      }
      rows.append(row);
    }
    list.replaceChildren(rows);
    updateSelection();
  }

  app.showFiles = property => {
    app.fileTargets = [];
    app._listFileTargets();
    target.replaceChildren(new Option('Browse files', ''),
      ...app.fileTargets.map(item => new Option(item.name, item.path)));
    const sources = app.fileTargets.filter(item => !item.directory);
    if (property) target.value = property;
    else if (sources.length === 1) target.value = sources[0].path;
    byId('target-row').hidden = !app.fileTargets.length;
    selected.clear();
    dialog.showModal();
    message();
    render();
  };
  target.onchange = () => {
    selected.clear();
    render();
  };
  use.onclick = () => {
    app.fileArguments = [target.value, ...selected];
    if (app._assignFiles(selected.size)) dialog.close();
  };
  byId('close-files').onclick = () => dialog.close();
  dialog.addEventListener('keydown', e => e.stopPropagation());

  // Validate the entire batch before writing. A folder selection includes the
  // top-level folder and the relative path of every file below it.
  function localPath(name) {
    if (name.split('/').some(part => !part || part === '.' || part === '..' || /[\\\0]/.test(part))) {
      throw new Error('Invalid import path. Choose files within a single folder.');
    }
    return '/files/' + name;
  }

  async function importFiles(files, autoOpen) {
    if (!files.length || importing) return;
    importing = true;
    message();
    try {
      const batch = new Map();
      for (const {file, name} of files) {
        const path = localPath(name);
        if (batch.has(path)) throw new Error('Duplicate file name. Use Add folder to keep paths distinct.');
        batch.set(path, file);
      }
      updateSelection();
      for (const [path, file] of batch) {
        const data = new Uint8Array(await file.arrayBuffer());
        app.FS.mkdirTree(path.slice(0, path.lastIndexOf('/')));
        app.FS.writeFile(path, data, {canOwn: true});
        library.set(path, {label: path, size: data.length, workspace: workspace(path)});
      }
      const workspaces = [...batch.keys()].filter(workspace);
      if (autoOpen && workspaces.length === 1) {
        openWorkspace(workspaces[0]);
      } else {
        if (!dialog.open) app.showFiles();
        if (!currentTarget()?.directory && batch.size === 1 && !workspaces.length) {
          selected = new Set(batch.keys());
        }
      }
    } catch (e) {
      app.fileError(e.message || 'Could not import the selected files.');
    } finally {
      importing = false;
      render();
    }
  }

  for (const input of [picker, byId('local-files'), byId('local-folder')]) {
    input.onchange = () => {
      const files = Array.from(input.files, file => ({file, name: file.webkitRelativePath || file.name}));
      input.value = '';
      importFiles(files, input === picker);
    };
  }
  byId('add-files').onclick = () => byId('local-files').click();
  byId('add-folder').onclick = () => byId('local-folder').click();

  async function readEntry(entry, files) {
    if (entry.isFile) {
      const file = await new Promise((resolve, reject) => entry.file(resolve, reject));
      files.push({file, name: entry.fullPath.slice(1)});
    } else if (entry.isDirectory) {
      const reader = entry.createReader();
      for (;;) {
        const entries = await new Promise((resolve, reject) => reader.readEntries(resolve, reject));
        if (!entries.length) break;
        for (const child of entries) await readEntry(child, files);
      }
    }
  }

  // Capture before Qt's drag handler can consume an OS file drop on the scene.
  window.addEventListener('dragover', e => {
    if (e.dataTransfer.types.includes('Files')) {
      e.preventDefault();
      e.stopPropagation();
    }
  }, true);
  window.addEventListener('drop', async e => {
    if (!e.dataTransfer.files.length) return;
    e.preventDefault();
    e.stopPropagation();
    try {
      const entries = Array.from(e.dataTransfer.items, item => item.webkitGetAsEntry?.());
      const files = [];
      if (entries.length && entries.every(Boolean) && entries.some(item => item.isDirectory)) {
        for (const entry of entries) await readEntry(entry, files);
      } else {
        for (const file of e.dataTransfer.files) files.push({file, name: file.name});
      }
      await importFiles(files, !dialog.open);
    } catch (e) {
      app.fileError(e.message);
    }
  }, true);

  // curlutils calls this synchronously. An unfinished entry makes the reader
  // yield, and completion schedules another network evaluation on the next frame.
  // Cache by the entire URL. Never merge datasets with the same basename.
  app.requestDataset = (address, probe = false) => {
    let url;
    try {
      url = new URL(address);
      if (!['http:', 'https:'].includes(url.protocol) || url.username || url.password) throw new Error();
    } catch {
      return {error: 'Enter an HTTP or HTTPS dataset URL without credentials.'};
    }
    url.hash = '';
    const key = url.href;
    const id = probe ? 'HEAD ' + key : key;
    if (requests.has(key)) return requests.get(key);
    if (requests.has(id)) return requests.get(id);

    const entry = {};
    requests.set(id, entry);
    const label = url.origin + url.pathname;
    const file = url.pathname.split('/').pop() || 'dataset';
    const controller = new AbortController();
    entry.cancel = () => controller.abort();
    pending.add(entry);
    app._downloadsChanged(pending.size, false);
    message('Downloading ' + label);
    activity.querySelector('button').textContent = 'Cancel';
    updateSelection();

    entry.pending = (async () => {
      try {
        const response = await fetch(url, {
          method: probe ? 'HEAD' : 'GET', mode: 'cors', credentials: 'omit',
          referrerPolicy: 'no-referrer', signal: controller.signal
        });
        if (!response.ok) throw new Error('HTTP ' + response.status);
        if (probe) {
          entry.path = '/';
        } else {
          const data = new Uint8Array(await response.arrayBuffer());
          const dir = '/tmp/inviwo-downloads/' + (++nextId);
          app.FS.mkdirTree(dir);
          app.FS.writeFile(dir + '/' + file, data, {canOwn: true});
          entry.path = dir + '/' + file;
          library.set(key, {label, size: data.length});
        }
      } catch (e) {
        const reason = e.name === 'AbortError' ? 'Download canceled'
          : e instanceof TypeError ? 'Check the connection and the server’s CORS settings' : e.message;
        entry.error = reason + ' — ' + label;
      } finally {
        entry.pending = null;
        if (pending.delete(entry)) {
          app._downloadsChanged(pending.size, true);
          if (entry.error) app.fileError(entry.error);
          else if (!pending.size) message();
          if (!pending.size) activity.querySelector('button').textContent = 'Dismiss';
          render();
        }
      }
    })();
    return entry;
  };

  activity.querySelector('button').onclick = () => {
    if (pending.size) {
      for (const entry of pending) entry.cancel();
    } else {
      activity.hidden = true;
    }
  };
  byId('url-form').onsubmit = async e => {
    e.preventDefault();
    const field = byId('dataset-url');
    const url = new URL(field.value);
    url.hash = '';
    if (requests.get(url.href)?.error) requests.delete(url.href);
    const entry = app.requestDataset(url.href);
    await entry.pending;
    if (!dialog.open) return;
    if (entry.error) return app.fileError(entry.error);
    field.value = '';
    selected = new Set(currentTarget()?.directory ? [] : [url.href]);
    message();
    render();
  };
}
