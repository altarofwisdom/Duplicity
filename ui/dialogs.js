'use strict';
/* Floating windows: preferences, automark, tag editor, player, spectrogram, sonogram, confirmations, help. */

function openWindow(id, title, width, bodyHtml, footHtml = '') {
  closeWindow(id);
  const w = document.createElement('section');
  w.className = 'win';
  w.id = 'win-' + id;
  w.setAttribute('role', 'dialog');
  w.setAttribute('aria-label', title);
  const n = document.querySelectorAll('.win').length;
  w.style.width = width + 'px';
  w.style.left = Math.max(8, (innerWidth - width) / 2 + n * 26) + 'px';
  w.style.top = 60 + n * 26 + 'px';
  w.innerHTML = `<header><span>${esc(title)}</span><button data-close aria-label="Close">✕</button></header>
    <div class="body">${bodyHtml}</div>${footHtml ? `<div class="foot">${footHtml}</div>` : ''}`;
  document.getElementById('windows').append(w);
  w.addEventListener('click', e => { if (e.target.closest('[data-close]')) removeWindow(w); });
  w.querySelector('header').addEventListener('pointerdown', e => {
    if (e.target.closest('button')) return;
    const dx = e.clientX - w.offsetLeft, dy = e.clientY - w.offsetTop;
    const move = ev => { w.style.left = ev.clientX - dx + 'px'; w.style.top = Math.max(0, ev.clientY - dy) + 'px'; };
    const up = () => { removeEventListener('pointermove', move); removeEventListener('pointerup', up); };
    addEventListener('pointermove', move);
    addEventListener('pointerup', up);
  });
  return w;
}
function removeWindow(w) { w.onclosed?.(); w.remove(); }
function closeWindow(id) { const w = document.getElementById('win-' + id); if (w) removeWindow(w); }

function tabs(w) {
  const buttons = [...w.querySelectorAll('.tabs button')];
  const show = name => {
    buttons.forEach(b => b.setAttribute('aria-selected', b.dataset.tab === name));
    w.querySelectorAll('[data-pane]').forEach(p => p.hidden = p.dataset.pane !== name);
  };
  buttons.forEach(b => b.onclick = () => show(b.dataset.tab));
  show(buttons[0].dataset.tab);
}
const tabBar = names => `<div class="tabs">${names.map(n => `<button data-tab="${n}">${n}</button>`).join('')}</div>`;

const check = (key, label) => `<label><input type="checkbox" data-set="${key}"> ${label}</label>`;
const method = (on, value, label) => `<div class="row"><label class="wide"><input type="checkbox" data-set="${on}"> ${label}</label>
  <input type="range" min="0" max="100" data-set="${value}" aria-label="${label} threshold"><output data-out="${value}"></output></div>`;

/* Two-way binding of [data-set] controls to an object; `commit` runs when a value is final. */
function bindSettings(w, store, commit = () => {}) {
  const sync = () => {
    w.querySelectorAll('[data-set]').forEach(el => el.type === 'checkbox' ? el.checked = store()[el.dataset.set] : el.value = store()[el.dataset.set]);
    w.querySelectorAll('[data-out]').forEach(o => o.textContent = store()[o.dataset.out] + '%');
  };
  const read = el => el.type === 'checkbox' ? el.checked : el.type === 'range' || el.type === 'number' ? +el.value : el.value;
  w.addEventListener('input', e => {
    const out = e.target.dataset.set && w.querySelector(`[data-out="${e.target.dataset.set}"]`);
    if (out) out.textContent = e.target.value + '%';
  });
  w.addEventListener('change', e => {
    const key = e.target.dataset.set;
    if (!key) return;
    store()[key] = read(e.target);
    commit(key, store()[key]);
    sync();
  });
  sync();
  return sync;
}

/* List with Up / Down buttons. */
function orderList(host, items, label) {
  let current = 0;
  const draw = () => {
    host.innerHTML = `<div class="list">${items.map((it, i) => `<div data-i="${i}" class="${i === current ? 'selected' : ''}">${label(it)}</div>`).join('')}</div>
      <div class="row"><button data-move="-1">↑ Up</button><button data-move="1">↓ Down</button></div>`;
  };
  host.onclick = e => {
    const row = e.target.closest('[data-i]'), move = e.target.dataset.move;
    if (row) { current = +row.dataset.i; draw(); }
    if (move) {
      const to = current + +move;
      if (to >= 0 && to < items.length) { [items[current], items[to]] = [items[to], items[current]]; current = to; draw(); }
    }
  };
  draw();
}

function ask(title, text, buttons) {
  const w = openWindow('confirm', title, 460, `<p style="white-space:pre-line">${esc(text)}</p>`,
    buttons.map((b, i) => `<button data-answer="${i}" class="${b.primary ? 'primary' : ''}">${esc(b.label)}</button>`).join(''));
  w.addEventListener('click', e => {
    const b = e.target.closest('[data-answer]');
    if (!b) return;
    w.remove();
    buttons[+b.dataset.answer].run?.();
  });
  // Enter answers with the highlighted button, Escape closes.
  w.querySelector('button.primary')?.focus();
}

/* ---- preferences ---------------------------------------------------------- */

function openPreferences() {
  const w = openWindow('prefs', 'Preferences', 580, `${tabBar(['General', 'Miscellaneous'])}
    <div data-pane="General">
      <fieldset><legend>Audio comparison methods (a duplicate must reach every checked threshold)</legend>${method('tagsOn', 'tags', 'Tags')}${method('contentOn', 'content', 'Content')}
        <div class="row"><label class="wide" for="depth">Comparison</label><select id="depth" data-set="depth"><option value="basic">Basic (faster)</option><option value="advanced">Advanced (more accurate, slower)</option></select></div></fieldset>
      <fieldset><legend>Duration check</legend>${method('durationOn', 'duration', 'Enable')}</fieldset>
      <fieldset><legend>Caches</legend>
        <div class="row"><label class="wide" for="cacheDir">Cache location</label><input type="text" id="cacheDir" readonly></div>
        <div class="row"><button id="changeCache">Change…</button><button id="defaultCache">Use default location</button></div>
        <div class="row"><button id="clearCache">Clear the internal cache</button><button id="compressCache" title="Stores the analyses made before compression existed in compressed form and gives the space back to the disk">Compress the cache</button><span id="cacheInfo"></span></div>
        <div class="row"><button id="clearIgnores">Clear ignores list</button><span id="ignoreInfo"></span></div>
        <div class="row">${check('exhaustive', 'Exhaustive comparison (slower)')}</div></fieldset>
    </div>
    <div data-pane="Miscellaneous">
      <fieldset><legend>Move</legend>${check('moveOn', 'Always use selected folder to move')}<div class="row"><input type="text" data-set="moveFolder" aria-label="Move folder"><button id="chooseMove">Choose…</button></div></fieldset>
      <fieldset><legend>Confirmations</legend>${check('confirmDelete', 'Ask for deletion confirmation')}</fieldset>
      <fieldset><legend>Performance</legend><div class="row">${check('threadsOn', 'Limit work threads')}<input type="number" min="1" data-set="threads" aria-label="Threads" style="width:80px"></div>
        <div class="row">${check('driveReadsOn', 'Limit simultaneous reads per drive')}<input type="number" min="1" data-set="driveReads" aria-label="Simultaneous reads per drive" style="width:80px"></div></fieldset>
      <fieldset><legend>Selection</legend>${check('preselect', 'Pre-select lower-quality copies for deletion')}</fieldset>
      <fieldset><legend>Visualization</legend>${check('flat', 'Flat grouping mode')}</fieldset>
      <fieldset><legend>Player</legend>${check('internalPlayer', 'Use internal player for audio files')}</fieldset>
    </div>`,
  '<button class="left" id="restore">Restore defaults</button><button data-help="preferences">Help</button><button class="primary" data-close>Done</button>');
  tabs(w);
  const sync = bindSettings(w, () => app.state.settings, (key, value) => setSetting(key, value));
  w.refresh = () => {
    const c = app.state.cache;
    w.querySelector('#cacheDir').value = c.folder + (c.available ? '' : ' (unreachable)');
    w.querySelector('#defaultCache').disabled = c.isDefault;
    w.querySelector('#cacheInfo').textContent = `${(c.size / 1e6).toFixed(1)} MB`;
    w.querySelector('#ignoreInfo').textContent = `${app.state.ignored} entries`;
  };
  w.refresh();
  w.querySelector('#changeCache').onclick = async () => {
    const folder = await backend('chooseFolder', { title: 'New cache folder' });
    if (folder) moveCache(folder);
  };
  w.querySelector('#defaultCache').onclick = () => moveCache('');
  w.querySelector('#clearCache').onclick = async () => { await backend('clearCache'); await poll(); };
  w.querySelector('#compressCache').onclick = async e => {
    const button = e.currentTarget;
    button.disabled = true;
    button.textContent = 'Compressing…';
    const { error } = await backend('compressCache');
    button.disabled = false;
    button.textContent = 'Compress the cache';
    await poll();
    if (error) ask('Duplicity', error, [{ label: 'OK', primary: true }]);
  };
  w.querySelector('#clearIgnores').onclick = async () => { await backend('clearIgnores'); await poll(); };
  w.querySelector('#chooseMove').onclick = async () => {
    const folder = await backend('chooseFolder', { title: 'Folder to move files to' });
    if (folder) { await setSetting('moveFolder', folder); sync(); }
  };
  w.querySelector('#restore').onclick = async () => {
    app.state = await backend('resetSettings');
    sync();
    render();
  };
}

/* An empty destination means the default location. */
async function moveCache(destination, existing = 'ask') {
  toast('Moving the cache…');
  const { error } = await backend('moveCache', { destination, existing });
  await poll();
  if (error === 'exists') {
    ask('Cache location', 'That folder already contains a Duplicity cache.', [
      { label: 'Cancel' },
      { label: 'Replace it', run: () => moveCache(destination, 'replace') },
      { label: 'Use it', primary: true, run: () => moveCache(destination, 'use') },
    ]);
  } else {
    toast(error || 'Cache moved');
  }
}

/* ---- automark ------------------------------------------------------------- */

function openAutomark(table) {
  const methods = [['tags', 'Tags'], ['content', 'Content']];
  const defaultPriorities = ['Bitrate', 'Size', 'Date', 'Tags', 'File format', 'Group', 'Folder', 'Duration'];
  const store = { tagsOn: false, tags: 90, contentOn: true, content: 90 };
  let priorities = [...defaultPriorities];
  const folders = [...new Set(table.files().map(f => f.folder))];
  const formats = [...new Set(table.files().map(f => f.format))];
  const w = openWindow('automark', 'Automatically mark files', 460, `${tabBar(['General', 'Folders', 'File formats'])}
    <div data-pane="General"><fieldset><legend>Thresholds (all enabled must be met)</legend>${methods.map(([k, l]) => method(k + 'On', k, l)).join('')}</fieldset>
      <fieldset><legend>Priorities (the worse file is marked)</legend><div id="prio"></div></fieldset></div>
    <div data-pane="Folders"><p>Files in folders lower in the list are marked.</p><div id="folderOrder"></div></div>
    <div data-pane="File formats"><p>Files of formats lower in the list are marked.</p><div id="formatOrder"></div></div>`,
  '<button class="left" id="defaults">Defaults</button><button data-help="automark">Help</button><button class="primary" id="mark">Mark</button>');
  tabs(w);
  const sync = bindSettings(w, () => store);
  const draw = () => {
    orderList(w.querySelector('#prio'), priorities, p => p);
    orderList(w.querySelector('#folderOrder'), folders, p => esc(p));
    orderList(w.querySelector('#formatOrder'), formats, p => esc(p));
  };
  draw();
  w.querySelector('#defaults').onclick = () => {
    priorities = [...defaultPriorities];
    Object.assign(store, { tagsOn: false, tags: 90, contentOn: true, content: 90 });
    sync();
    draw();
  };
  w.querySelector('#mark').onclick = () => {
    const score = (f, p) => ({
      Bitrate: f.bitrate, Size: f.size, Date: f.date, Tags: [f.artist, f.album, f.title].filter(Boolean).length,
      'File format': -formats.indexOf(f.format), Group: -(+String(f.group).slice(1) || 0),
      Folder: -folders.indexOf(f.folder), Duration: f.duration,
    })[p];
    const chosen = new Set();
    for (const g of table.source) for (const d of g.dups) {
      if (!methods.every(([k]) => !store[k + 'On'] || (d[k] ?? 0) >= store[k])) continue;
      for (const p of priorities) {
        const a = score(g.base, p), b = score(d, p);
        if (a === b) continue;
        chosen.add((a > b ? d : g.base).id);
        break;
      }
    }
    table.setMarked(chosen, true);
    w.remove();
    render();
    toast(`${chosen.size} file(s) marked. Nothing was moved or deleted.`);
  };
}

/* ---- tag editor ----------------------------------------------------------- */

function openTagEditor(table, file) {
  const group = table.groupOf(file);
  const list = group ? [group.base, ...group.dups] : [file];
  const fields = [['filename', 'Filename'], ['title', 'Title'], ['artist', 'Artist'], ['album', 'Album'], ['year', 'Year'], ['track', 'Track'], ['genre', 'Genre'], ['comment', 'Comment']];
  let source = list.find(f => f.id !== file.id) ?? file;
  const w = openWindow('tags', 'Edit: ' + file.filename, 780, `
    <table class="grid" style="margin-bottom:12px"><thead><tr><th>Filename</th><th>Duration</th><th>Bitrate</th><th>Size</th><th>Folder</th></tr></thead><tbody id="dupList"></tbody></table>
    <div class="row"><b style="width:80px"></b><b style="flex:1">Edited file</b><b style="flex:1">Selected duplicate (click a value to copy)</b></div>
    ${fields.map(([k, l]) => `<div class="row"><label style="width:80px" for="tag-${k}">${l}:</label><input type="text" id="tag-${k}" value="${esc(file[k] ?? '')}"><span class="copyable" data-copy="${k}" style="flex:1"></span></div>`).join('')}`,
  '<button id="copyTags">Copy Tags</button><button class="left" id="copyAll">Copy All</button><button data-help="tag-editor">Help</button><button data-close>Cancel</button><button class="primary" id="apply">Apply</button>');
  const draw = () => {
    w.querySelector('#dupList').innerHTML = list.map((f, i) => `<tr data-i="${i}" class="${f.id === file.id ? 'base' : ''} ${f.id === source.id ? 'selected' : ''}">
      <td>${esc(f.filename)}</td><td>${fmtDuration(f.duration)}</td><td>${f.bitrate}k</td><td>${f.size} MB</td><td>${esc(f.folder)}</td></tr>`).join('');
    w.querySelectorAll('[data-copy]').forEach(s => s.textContent = source[s.dataset.copy] || '—');
  };
  draw();
  const copy = k => {
    let value = source[k] ?? '';
    // Copying a file name keeps the edited file's own extension.
    if (k === 'filename') value = value.replace(/\.[^.]*$/, '') + (file.filename.match(/\.[^.]*$/)?.[0] ?? '');
    w.querySelector('#tag-' + k).value = value;
  };
  const body = w.querySelector('#dupList');
  body.onclick = e => { const tr = e.target.closest('tr'); if (tr) { source = list[tr.dataset.i]; draw(); } };
  body.oncontextmenu = e => {
    e.preventDefault();
    const tr = e.target.closest('tr');
    if (!tr) return;
    const target = list[tr.dataset.i];
    const drop = () => {
      list.splice(list.indexOf(target), 1);
      source = list.find(f => f.id !== file.id) ?? file;
      if (target.id === file.id) w.remove();
      else draw();
    };
    showMenu(e.clientX, e.clientY, [
      { label: 'Show in Finder', key: 'B', run: () => backend('reveal', { id: target.id }) },
      { label: 'Ignore', key: 'I', run: async () => { await act('ignore', { ids: [target.id] }); drop(); } },
      { label: 'Delete', key: '⌫', run: () => confirmDelete([target], drop) },
    ]);
  };
  w.querySelectorAll('[data-copy]').forEach(s => s.onclick = () => copy(s.dataset.copy));
  w.querySelector('#copyTags').onclick = () => fields.slice(1).forEach(([k]) => copy(k));
  w.querySelector('#copyAll').onclick = () => fields.forEach(([k]) => copy(k));
  w.querySelector('#apply').onclick = async () => {
    const value = k => w.querySelector('#tag-' + k).value;
    const tags = Object.fromEntries(fields.slice(1).map(([k]) => [k, value(k)]));
    const ok = await act('saveTags', { id: file.id, tags, filename: value('filename') });
    if (ok) { w.remove(); toast('Tags saved'); }
  };
}

/* ---- file actions --------------------------------------------------------- */

function confirmDelete(files, after = () => {}) {
  if (!files.length) return;
  const run = async () => {
    if (await act('trash', { ids: files.map(f => f.id) })) { toast(`${files.length} file(s) moved to the Trash`); after(); }
  };
  if (!app.state.settings.confirmDelete) return run();
  const gone = new Set(files.map(f => f.id));
  const emptied = tables.audio.source.filter(g => [g.base, ...g.dups].every(f => gone.has(f.id)));
  const list = files.slice(0, 12).map(f => '• ' + f.filename).join('\n') + (files.length > 12 ? `\n… and ${files.length - 12} more` : '');
  const warning = emptied.length ? `\n\n⚠ In ${emptied.length} group(s) every copy is marked: no copy of “${emptied[0].base.filename}” will remain.` : '';
  // When no copy would remain, the safe answer is the highlighted one.
  ask('Delete', `Move to trash ${files.length} file(s)?\n\n${list}${warning}`,
    [{ label: 'Cancel', primary: !!emptied.length }, { label: 'Move to Trash', primary: !emptied.length, run }]);
}

async function moveFiles(files) {
  if (!files.length) return;
  const s = app.state.settings;
  const destination = s.moveOn ? s.moveFolder : await backend('chooseFolder', { title: `Move ${files.length} file(s) to` });
  if (!destination) return;
  if (await act('move', { ids: files.map(f => f.id), destination })) toast(`${files.length} file(s) moved to ${destination}`);
}

/* ---- player --------------------------------------------------------------- */

async function openPlayer(file) {
  if (!app.state.settings.internalPlayer) return backend('openExternal', { id: file.id });
  const { error } = await backend('play', { id: file.id });
  if (error) return toast(error);
  const w = openWindow('player', file.filename, 460, `<div class="row"><button id="pp">❚❚</button><input type="range" id="seek" min="0" max="${file.duration}" step="0.1" value="0" aria-label="Position"><span id="time" style="width:90px;text-align:right"></span></div>
    <div class="row"><label class="wide">Volume</label><input type="range" id="volume" min="0" max="100" value="${app.state.settings.volume}" aria-label="Volume"></div>
    <div>${esc(file.format)} · ${file.bitrate} kbit/s · ${file.samplerate} Hz · ${file.channels}</div>`);
  const seek = w.querySelector('#seek');
  let dragging = false;
  seek.oninput = () => dragging = true;
  seek.onchange = async () => { await backend('playerSeek', { seconds: +seek.value }); dragging = false; };
  w.querySelector('#volume').onchange = e => setSetting('volume', +e.target.value);
  w.querySelector('#pp').onclick = () => backend('playerToggle');
  w.refresh = () => {
    const p = app.state.player;
    if (!dragging) seek.value = p.position;
    w.querySelector('#time').textContent = `${fmtDuration(p.position)} / ${fmtDuration(file.duration)}`;
    w.querySelector('#pp').textContent = p.playing ? '❚❚' : '▶';
  };
  w.onclosed = () => backend('playerStop');
}

/* ---- spectrogram and sonogram --------------------------------------------- */

const heat = v => {
  // dark blue → magenta → orange → yellow
  const stops = [[0, 7, 8, 11], [.35, 55, 20, 105], [.6, 170, 40, 100], [.8, 240, 110, 35], [1, 252, 240, 120]];
  let i = 1;
  while (i < stops.length - 1 && v > stops[i][0]) i++;
  const a = stops[i - 1], b = stops[i], t = Math.max(0, Math.min(1, (v - a[0]) / (b[0] - a[0])));
  return [1, 2, 3].map(k => Math.round(a[k] + (b[k] - a[k]) * t));
};

function openPlot(file, kind) {
  const sono = kind === 'sonogram';
  const w = openWindow(kind, `${sono ? 'Sonogram' : 'Spectrogram'} analysis: ${file.filename}`, 820, `
    <div class="row"><label>FFT size: <select id="fft"><option>1024</option><option>2048</option><option selected>4096</option><option>8192</option></select></label>
    <label>FFT overlap: <select id="overlap"><option value="0">0%</option><option value="50" selected>50%</option><option value="75">75%</option></select></label>
    <label>Axis: <select id="scale"><option value="linear">Linear scale</option><option value="log">Logarithmic scale</option></select></label><button id="rebuild">Rebuild</button></div>
    <div id="plots">Building…</div>`);
  const key = `plot.${kind}`;
  try {
    const saved = JSON.parse(localStorage.getItem(key) || '{}');
    for (const id of ['fft', 'overlap', 'scale']) if (saved[id]) w.querySelector('#' + id).value = saved[id];
  } catch { /* no stored choice */ }
  let data = null;
  const draw = () => {
    if (!data) return;
    const log = w.querySelector('#scale').value === 'log';
    const names = data.channels.length > 1 ? ['Left channel', 'Right channel'] : ['Mono'];
    const plots = w.querySelector('#plots');
    plots.innerHTML = data.channels.map((_, c) => `<div>${names[c]}</div><div style="overflow-x:auto"><canvas width="${sono ? data.columns : 770}" height="${sono ? data.rows : 170}" style="display:block;background:#07080b"></canvas></div>`).join('')
      + `<div style="color:var(--muted)">${sono ? 'Time →' : 'Solid: Maximum · Faint: Average · 0 dB to −150 dB'} · 0 to ${Math.round(data.nyquist)} Hz</div>`;
    plots.querySelectorAll('canvas').forEach((cv, c) => {
      const g = cv.getContext('2d'), W = cv.width, H = cv.height;
      const frequency = t => log ? Math.pow(10, 3 * (t - 1)) : t;   // 0..1 of the Nyquist frequency
      if (sono) {
        const bytes = atob(data.channels[c]);
        const image = g.createImageData(W, H);
        for (let y = 0; y < H; y++) {
          const row = Math.min(data.rows - 1, Math.floor(frequency(1 - (y + .5) / H) * data.rows));
          for (let x = 0; x < W; x++) {
            const [r, gr, b] = heat(bytes.charCodeAt(x * data.rows + row) / 255);
            image.data.set([r, gr, b, 255], (y * W + x) * 4);
          }
        }
        g.putImageData(image, 0, 0);
      } else {
        for (const [series, alpha] of [['max', 1], ['average', .45]]) {
          const values = data.channels[c][series];
          g.beginPath();
          for (let x = 0; x < W; x++) {
            const from = Math.floor(frequency(x / W) * values.length);
            const to = Math.max(from + 1, Math.floor(frequency((x + 1) / W) * values.length));
            let db = -150;
            for (let b = from; b < to && b < values.length; b++) db = Math.max(db, values[b]);
            g.lineTo(x, Math.max(0, -db) / 150 * H);
          }
          g.strokeStyle = `rgba(76,194,168,${alpha})`;
          g.stroke();
        }
      }
    });
  };
  const build = async () => {
    w.querySelector('#plots').textContent = 'Building…';
    const choice = { fft: w.querySelector('#fft').value, overlap: w.querySelector('#overlap').value, scale: w.querySelector('#scale').value };
    localStorage.setItem(key, JSON.stringify(choice));
    const result = await backend('plot', { id: file.id, fftSize: +choice.fft, overlap: +choice.overlap, sonogram: sono });
    if (result.error) { w.querySelector('#plots').textContent = result.error; return; }
    data = result;
    draw();
  };
  w.querySelector('#rebuild').onclick = build;
  w.querySelector('#scale').onchange = draw;
  build();
}

/* ---- help ----------------------------------------------------------------- */

const HELP = {
  folders: 'Add the folders to scan with “+ Add folder” or drag them onto the window.\n\nRight-click a folder to give it a group number: files of the same numbered group are never compared with each other.',
  audio: 'Each bold file is followed by its duplicates.\n\nLower-quality copies are already marked in red. Nothing is deleted until you press “Delete marked”, and deleted files go to the Trash.\n\nRight-click a row for every action; right-click a column header to choose columns.',
  analysis: 'Measurements of each file. Values in red are signs of poor quality: low sample rate or bitrate, mono, clipping, weak or over-compressed level, cut-off high frequencies.',
  preferences: 'Two files are duplicates when they reach every checked threshold.\n\nTags compares artist, title, album and file name.\n\nContent compares the sound itself. Advanced measures the distance between the two waveforms: 100% means strictly identical; a good MP3 or AAC copy is about 97–99%; another version of a track (added voice or ambience) falls below 90%. Basic is faster, uses the stored spectrum and never goes above 99%.\n\nDuration check skips pairs whose lengths differ too much.\n\nThe cache remembers files already analysed. Changing its location moves it.\n\nPerformance: limiting the reads per drive makes the scan read that many files at once from each drive. When a scanned folder disappears (drive ejected), the scan stops and names the folder.',
  automark: 'Marks the worse file of every pair that meets all enabled thresholds, using the priorities from top to bottom. It never deletes anything.',
  'tag-editor': 'Edit the tags of a file. Click a duplicate in the list, then click one of its values to copy it, or use Copy Tags / Copy All.',
};
const openHelp = topic => openWindow('help', 'Help', 460, `<p style="white-space:pre-line">${esc(HELP[topic] ?? HELP.audio)}</p>`);
