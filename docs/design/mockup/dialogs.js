'use strict';
/* Floating windows: preferences, automark, tag editor, player, spectrogram, sonogram, confirmations. */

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
  w.addEventListener('click', e => { if (e.target.closest('[data-close]')) w.remove(); });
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
const closeWindow = id => document.getElementById('win-' + id)?.remove();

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

/* Two-way binding of [data-set] controls to a plain object. */
function bindSettings(w, store, onChange = () => {}) {
  const sync = () => {
    w.querySelectorAll('[data-set]').forEach(el => el.type === 'checkbox' ? el.checked = store[el.dataset.set] : el.value = store[el.dataset.set]);
    w.querySelectorAll('[data-out]').forEach(o => o.textContent = store[o.dataset.out] + '%');
  };
  w.addEventListener('input', e => {
    const key = e.target.dataset.set;
    if (!key) return;
    store[key] = e.target.type === 'checkbox' ? e.target.checked : e.target.value;
    sync();
    onChange(key);
  });
  sync();
  return sync;
}

/* List with Up / Down buttons, used for priorities and decoders. */
function orderList(host, items, render) {
  let current = 0;
  const draw = () => {
    host.innerHTML = `<div class="list">${items.map((it, i) => `<div data-i="${i}" class="${i === current ? 'selected' : ''}">${render(it, i)}</div>`).join('')}</div>
      <div class="row"><button data-move="-1">↑ Up</button><button data-move="1">↓ Down</button></div>`;
  };
  host.onclick = e => {
    const row = e.target.closest('[data-i]'), move = e.target.dataset.move;
    if (row) { current = +row.dataset.i; if (e.target.tagName !== 'INPUT') draw(); }
    if (move) {
      const to = current + +move;
      if (to >= 0 && to < items.length) { [items[current], items[to]] = [items[to], items[current]]; current = to; draw(); }
    }
  };
  draw();
  return draw;
}

const DEFAULTS = {
  tagsOn: true, tags: 75, contentOn: true, content: 75, depth: 'advanced', durationOn: true, duration: 70,
  exhaustive: false,
  moveOn: false, moveFolder: '/Music/Duplicates', confirmDelete: true, threadsOn: false, threads: 4, flat: false, internalPlayer: true, preselect: true,
  gpuOn: true, gpuDevice: 'Apple M4 Pro (Metal)',
};
const settings = { ...DEFAULTS };
const DECODER_DEFAULTS = [['FLAC', 'fla flac'], ['Ogg Vorbis', 'ogg oga'], ['Monkey’s Audio', 'ape'], ['WavPack', 'wv wvc'],
  ['Musepack', 'mpc mpp mp+'], ['Opus', 'opus'], ['TTA', 'tta'], ['All other formats', '*']];
let decoders = DECODER_DEFAULTS.map(([name, ext]) => ({ name, ext, on: true }));
let ignored = 0, cacheMB = 29.3;
const DEFAULT_CACHE_DIR = '~/Library/Application Support/Duplicity/Cache';
let cacheDir = DEFAULT_CACHE_DIR;

/* REQ-AUD-010: changing the location moves the existing cache. */
function moveCache(target, done) {
  if (scan) return toast('Stop the scan before moving the cache');
  const w = openWindow('cachemove', 'Cache location', 520, `
    <p>${cacheMB ? `The existing cache (${cacheMB} MB) will be moved.` : 'The cache is empty.'}</p>
    <div class="row"><label class="wide">From</label><span>${esc(cacheDir)}</span></div>
    <div class="row"><label class="wide" for="newDir">To</label><input type="text" id="newDir" value="${esc(target)}"></div>
    <progress id="moving" max="100" value="0" style="width:100%" hidden></progress>`,
  '<button data-close>Cancel</button><button class="primary" id="confirmMove">Move cache</button>');
  w.querySelector('#confirmMove').onclick = e => {
    const to = w.querySelector('#newDir').value.trim();
    if (!to || to === cacheDir) return toast('Choose a different folder');
    e.target.disabled = true;
    const bar = w.querySelector('#moving');
    bar.hidden = false;
    const timer = setInterval(() => {
      if (!w.isConnected) return clearInterval(timer); // cancelled: old cache stays in use
      bar.value += 10;
      if (bar.value < 100) return;
      clearInterval(timer);
      cacheDir = to;
      w.remove();
      done();
      toast('Cache moved');
    }, 80);
  };
}

function openPreferences() {
  const w = openWindow('prefs', 'Preferences', 560, `${tabBar(['General', 'Miscellaneous', 'GPU', 'Decoders'])}
    <div data-pane="General">
      <fieldset><legend>Audio comparison methods</legend>${method('tagsOn', 'tags', 'Tags')}${method('contentOn', 'content', 'Content')}
        <div class="row"><label class="wide" for="depth">Comparison</label><select id="depth" data-set="depth"><option value="basic">Basic (faster)</option><option value="advanced">Advanced (more accurate, slower)</option></select></div></fieldset>
      <fieldset><legend>Duration check</legend>${method('durationOn', 'duration', 'Enable')}</fieldset>
      <fieldset><legend>Caches</legend>
        <div class="row"><label class="wide" for="cacheDir">Cache location</label><input type="text" id="cacheDir" readonly></div>
        <div class="row"><button id="changeCache">Change…</button><button id="defaultCache">Use default location</button></div>
        <div class="row"><button id="clearCache">Clear the internal cache</button><span id="cacheInfo"></span></div>
        <div class="row"><button id="clearIgnores">Clear ignores list</button><span id="ignoreInfo"></span></div>
        <div class="row">${check('exhaustive', 'Exhaustive comparison (slower)')}</div></fieldset>
    </div>
    <div data-pane="Miscellaneous">
      <fieldset><legend>Move</legend>${check('moveOn', 'Always use selected folder to move')}<div class="row"><input type="text" data-set="moveFolder" aria-label="Move folder"><button id="chooseMove">Choose…</button></div></fieldset>
      <fieldset><legend>Confirmations</legend>${check('confirmDelete', 'Ask for deletion confirmation')}</fieldset>
      <fieldset><legend>Performance</legend><div class="row">${check('threadsOn', 'Limit work threads')}<input type="number" min="1" data-set="threads" aria-label="Threads" style="width:80px"></div></fieldset>
      <fieldset><legend>Selection</legend>${check('preselect', 'Pre-select lower-quality copies for deletion')}</fieldset>
      <fieldset><legend>Visualization</legend>${check('flat', 'Flat grouping mode')}</fieldset>
      <fieldset><legend>Player</legend>${check('internalPlayer', 'Use internal player for audio files')}</fieldset>
    </div>
    <div data-pane="GPU">
      <div class="row">${check('gpuOn', 'Enable GPU acceleration of the advanced comparison')}</div>
      <div class="row"><label class="wide">Device</label><select data-set="gpuDevice"><option>Apple M4 Pro (Metal)</option></select></div>
      <div class="row"><button id="bench">Benchmark</button><span id="benchResult">Lower is better</span></div>
    </div>
    <div data-pane="Decoders"><div id="decoderList"></div></div>`,
  '<button class="left" id="restore">Restore defaults</button><button data-help="preferences">Help</button><button class="primary" data-close>Done</button>');
  tabs(w);
  const sync = bindSettings(w, settings, key => {
    if (key === 'preselect') applyPreselection();
    if (key === 'flat' || key === 'preselect') render();
  });
  const info = () => { w.querySelector('#cacheDir').value = cacheDir; w.querySelector('#defaultCache').disabled = cacheDir === DEFAULT_CACHE_DIR; w.querySelector('#cacheInfo').textContent = `${cacheMB} MB`; w.querySelector('#ignoreInfo').textContent = `${ignored} entries`; };
  info();
  const drawDecoders = () => orderList(w.querySelector('#decoderList'), decoders, (d, i) =>
    `<input type="checkbox" data-dec="${i}" ${d.on ? 'checked' : ''} aria-label="${d.name}"><span style="flex:1">${d.name}</span><input type="text" data-ext="${i}" value="${d.ext}" style="width:130px;flex:none" aria-label="Extensions">`);
  drawDecoders();
  w.addEventListener('change', e => {
    if (e.target.dataset.dec) decoders[e.target.dataset.dec].on = e.target.checked;
    if (e.target.dataset.ext) decoders[e.target.dataset.ext].ext = e.target.value;
  });
  w.querySelector('#changeCache').onclick = () => moveCache('/Volumes/USB/DuplicityCache', info);
  w.querySelector('#defaultCache').onclick = () => moveCache(DEFAULT_CACHE_DIR, info);
  w.querySelector('#clearCache').onclick = () => { cacheMB = 0; info(); };
  w.querySelector('#clearIgnores').onclick = () => { ignored = 0; info(); };
  w.querySelector('#chooseMove').onclick = () => toast('The system folder picker opens here');
  w.querySelector('#bench').onclick = () => w.querySelector('#benchResult').textContent = 'CPU (1 core): 412 ms · GPU: 38 ms';
  w.querySelector('#restore').onclick = () => { Object.assign(settings, DEFAULTS); decoders = DECODER_DEFAULTS.map(([name, ext]) => ({ name, ext, on: true })); drawDecoders(); sync(); applyPreselection(); render(); };
}

function openAutomark(table) {
  const methods = [['tags', 'Tags'], ['content', 'Content']];
  const defaultPriorities = ['Bitrate', 'Size', 'Date', 'Tags', 'File format', 'Group', 'Folder', 'Duration'];
  const store = Object.fromEntries(methods.flatMap(([k]) => [[k + 'On', true], [k, 90]]));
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
  const sync = bindSettings(w, store);
  const draw = () => {
    orderList(w.querySelector('#prio'), priorities, p => p);
    orderList(w.querySelector('#folderOrder'), folders, p => esc(p));
    orderList(w.querySelector('#formatOrder'), formats, p => p);
  };
  draw();
  w.querySelector('#defaults').onclick = () => { priorities = [...defaultPriorities]; methods.forEach(([k]) => { store[k] = 90; store[k + 'On'] = true; }); sync(); draw(); };
  w.querySelector('#mark').onclick = () => {
    const score = (f, p) => ({
      Bitrate: f.bitrate, Size: f.size, Date: f.date, Tags: [f.artist, f.album, f.title].filter(Boolean).length,
      'File format': -formats.indexOf(f.format),
      Group: -(+String(f.group).slice(1) || 0), Folder: -folders.indexOf(f.folder), Duration: f.duration,
    })[p];
    let count = 0;
    for (const g of table.source) for (const d of g.dups) {
      if (!methods.every(([k]) => !store[k + 'On'] || d[k] >= store[k])) continue;
      for (const p of priorities) {
        const a = score(g.base, p), b = score(d, p);
        if (a === b) continue;
        const worse = a > b ? d : g.base;
        if (!table.marked.has(worse.id)) { table.marked.add(worse.id); count++; }
        break;
      }
    }
    w.remove();
    render();
    toast(`${count} file(s) marked. Nothing was moved or deleted.`);
  };
}

function openTagEditor(table, file) {
  const group = table.groupOf(file);
  const list = group ? [group.base, ...group.dups] : [file];
  const fields = [['filename', 'Filename'], ['title', 'Title'], ['artist', 'Artist'], ['album', 'Album'], ['year', 'Year'], ['track', 'Track'], ['genre', 'Genre'], ['comment', 'Comment']];
  let source = list.find(f => f !== file) ?? file;
  const w = openWindow('tags', 'Edit: ' + file.filename, 780, `
    <table class="grid" style="margin-bottom:12px"><thead><tr><th>Filename</th><th>Duration</th><th>Bitrate</th><th>Size</th><th>Folder</th></tr></thead><tbody id="dupList"></tbody></table>
    <div class="row"><b style="width:80px"></b><b style="flex:1">Edited file</b><b style="flex:1">Selected duplicate (click a value to copy)</b></div>
    ${fields.map(([k, l]) => `<div class="row"><label style="width:80px" for="tag-${k}">${l}:</label><input type="text" id="tag-${k}" value="${esc(file[k] ?? '')}"><span class="copyable" data-copy="${k}" style="flex:1"></span></div>`).join('')}`,
  '<button id="copyTags">Copy Tags</button><button class="left" id="copyAll">Copy All</button><button data-help="tag-editor">Help</button><button data-close>Cancel</button><button class="primary" id="apply">Apply</button>');
  const draw = () => {
    w.querySelector('#dupList').innerHTML = list.map((f, i) => `<tr data-i="${i}" class="${f === file ? 'base' : ''} ${f === source ? 'selected' : ''}">
      <td>${esc(f.filename)}</td><td>${fmtDuration(f.duration)}</td><td>${f.bitrate}k</td><td>${f.size} MB</td><td>${esc(f.folder)}</td></tr>`).join('');
    w.querySelectorAll('[data-copy]').forEach(s => s.textContent = source[s.dataset.copy] || '—');
  };
  draw();
  const copy = k => w.querySelector('#tag-' + k).value = source[k] ?? '';
  const body = w.querySelector('#dupList');
  body.onclick = e => { const tr = e.target.closest('tr'); if (tr) { source = list[tr.dataset.i]; draw(); } };
  body.oncontextmenu = e => {
    e.preventDefault();
    const tr = e.target.closest('tr');
    if (!tr) return;
    const target = list[tr.dataset.i];
    const drop = () => { list.splice(list.indexOf(target), 1); source = list.find(f => f !== file) ?? file; draw(); if (target === file) w.remove(); };
    showMenu(e.clientX, e.clientY, [
      { label: 'Show in Finder', key: 'B', run: () => toast(`Finder shows ${target.filename}`) },
      { label: 'Ignore', key: 'I', run: () => { ignored++; table.remove([target]); drop(); render(); } },
      { label: 'Delete', key: '⌫', run: () => confirmDelete(table, [target], drop) },
    ]);
  };
  w.querySelectorAll('[data-copy]').forEach(s => s.onclick = () => copy(s.dataset.copy));
  w.querySelector('#copyTags').onclick = () => fields.slice(1).forEach(([k]) => copy(k));
  w.querySelector('#copyAll').onclick = () => fields.forEach(([k]) => copy(k));
  w.querySelector('#apply').onclick = () => { fields.forEach(([k]) => file[k] = w.querySelector('#tag-' + k).value); w.remove(); render(); toast('Tags saved'); };
}

function confirmDelete(table, files, after = () => {}) {
  if (!files.length) return;
  const run = () => { table.remove(files); render(); after(); toast(`${files.length} file(s) moved to the Trash`); };
  if (!settings.confirmDelete) return run();
  const w = openWindow('confirm', 'Delete', 380, `<p>Move to trash ${files.length} file(s)?</p>`, '<button data-close>Cancel</button><button class="primary" id="yes">Move to Trash</button>');
  w.querySelector('#yes').onclick = () => { w.remove(); run(); };
}

function moveFiles(table, files) {
  if (!files.length) return;
  const run = dest => { table.remove(files); render(); toast(`${files.length} file(s) moved to ${dest}`); };
  if (settings.moveOn) return run(settings.moveFolder);
  const w = openWindow('move', 'Move', 440, `<p>Move ${files.length} file(s) to:</p><div class="row"><input type="text" id="dest" value="${esc(settings.moveFolder)}" aria-label="Destination"></div>`,
    '<button data-close>Cancel</button><button class="primary" id="go">Move</button>');
  w.querySelector('#go').onclick = () => { const dest = w.querySelector('#dest').value; w.remove(); run(dest); };
}

function openPlayer(file) {
  if (!settings.internalPlayer) return toast(`The default application opens ${file.filename}`);
  const total = file.duration;
  let at = 0, playing = true;
  const w = openWindow('player', file.filename, 460, `<div class="row"><button id="pp">❚❚</button><input type="range" id="seek" min="0" max="${total}" value="0" aria-label="Position"><span id="time" style="width:90px;text-align:right"></span></div>
    <div class="row"><label class="wide">Volume</label><input type="range" min="0" max="100" value="80" aria-label="Volume"></div>
    <div>${file.format} · ${file.bitrate} kbit/s · ${file.samplerate} Hz · ${file.channels}</div>`);
  const draw = () => { w.querySelector('#seek').value = at; w.querySelector('#time').textContent = `${fmtDuration(at)} / ${fmtDuration(total)}`; };
  w.querySelector('#pp').onclick = e => { playing = !playing; e.target.textContent = playing ? '❚❚' : '▶'; };
  w.querySelector('#seek').oninput = e => { at = +e.target.value; draw(); };
  const timer = setInterval(() => { if (!w.isConnected) return clearInterval(timer); if (playing && at < total) { at++; draw(); } }, 1000);
  draw();
}

const heat = v => `hsl(${260 - v * 220} 85% ${Math.max(4, v * 62)}%)`;

function openPlot(file, kind) {
  const sono = kind === 'sonogram';
  const w = openWindow(kind, `${sono ? 'Sonogram' : 'Spectrogram'} analysis: ${file.filename}`, 820, `
    <div class="row"><label>FFT size: <select id="fft"><option>1024</option><option>2048</option><option selected>4096</option><option>8192</option></select></label>
    <label>FFT overlap: <select id="overlap"><option>0%</option><option selected>50%</option><option>75%</option></select></label>
    <label>Axis: <select id="scale"><option>Linear scale</option><option>Logarithmic scale</option></select></label><button id="rebuild">Rebuild</button></div>
    ${['Left channel', 'Right channel'].map(c => `<div>${c}</div><div style="overflow-x:auto"><canvas width="${sono ? 1500 : 770}" height="170" style="display:block;background:#07080b"></canvas></div>`).join('')}
    ${sono ? '' : '<div style="color:var(--muted)">Solid: Maximum · Faint: Average · 0 dB to −150 dB</div>'}`);
  const draw = () => {
    const log = w.querySelector('#scale').value.startsWith('Log');
    const cut = file.maxfreq / 22050;
    w.querySelectorAll('canvas').forEach((cv, channel) => {
      const g = cv.getContext('2d'), W = cv.width, H = cv.height;
      g.clearRect(0, 0, W, H);
      const freq = t => log ? Math.pow(10, 3 * (t - 1)) : t;
      if (sono) {
        for (let x = 0; x < W; x += 3) for (let y = 0; y < H; y += 2) {
          const f = freq(1 - y / H);
          const beat = .5 + .5 * Math.sin(x / (19 + channel)) * Math.sin(x / 71);
          g.fillStyle = heat(f > cut ? .02 : Math.max(0, (1 - f * .8) * (.55 + .45 * beat) - ((x * 7 + y * 13) % 11) / 60));
          g.fillRect(x, y, 3, 2);
        }
      } else {
        for (const [offset, alpha] of [[0, 1], [38, .4]]) {
          g.beginPath();
          for (let x = 0; x < W; x++) {
            const f = freq(x / W);
            const db = f > cut ? -135 : -8 - f * 55 - offset - 9 * Math.abs(Math.sin(x * (.13 + channel * .02)) * Math.sin(x * .031));
            g.lineTo(x, -db / 150 * H);
          }
          g.strokeStyle = `rgba(76,194,168,${alpha})`;
          g.stroke();
        }
      }
    });
  };
  w.querySelector('#rebuild').onclick = draw;
  w.querySelector('#scale').onchange = draw;
  draw();
}
