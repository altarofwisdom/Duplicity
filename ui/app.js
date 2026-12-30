'use strict';
/* Views, toolbar, menus, polling of the engine, keyboard shortcuts. */

const AUDIO_COLS = 'file pairs folder filename content tags duration size date bitrate artist title album genre bpm key energy rating format group samplerate channels clipping absmean absmax minstep maxfreq silence clicks spectrogram waveform';
const ANALYSIS_COLS = 'file folder filename artist title album genre bpm key energy rating format samplerate size date bitrate channels duration clipping silence absmean minstep absmax maxfreq clicks spectrogram waveform';

const tables = {
  audio: new Table('audio', AUDIO_COLS, 'file pairs folder content tags duration size bitrate format genre bpm rating spectrogram waveform', true),
  analysis: new Table('analysis', ANALYSIS_COLS, 'file folder format genre bpm rating samplerate bitrate channels duration clipping absmean minstep absmax maxfreq spectrogram waveform', false),
};
const VIEWS = [['folders', 'Folders'], ['audio', 'Duplicates'], ['analysis', 'Audio Analysis']];
const app = { state: null, view: 'folders', folder: null, files: [], revision: -1, resultsRevision: -1, folderKey: '' };

const $ = id => document.getElementById(id);

const RAYS = Array.from({ length: 8 }, (_, i) => {
  const a = i * Math.PI / 4, p = r => `${(Math.cos(a) * r).toFixed(2)} ${(Math.sin(a) * r).toFixed(2)}`;
  return `M${p(6)}L${p(8.6)}`;
}).join('');
const SUN = `<svg viewBox="-10 -10 20 20" data-icon="sun"><circle r="3.65" fill="none" stroke="currentColor" stroke-width="1.5"/><path d="${RAYS}" stroke="currentColor" stroke-width="1.5" fill="none"/></svg>`;
const MOON = `<svg viewBox="-10 -10 20 20" data-icon="moon"><mask id="bite"><rect x="-10" y="-10" width="20" height="20" fill="white"/><circle cx="3.6" cy="-2.6" r="5.8" fill="black"/></mask><circle r="7" fill="currentColor" mask="url(#bite)"/></svg>`;

function applyTheme() {
  const light = app.state.settings.theme === 'light';
  document.documentElement.dataset.theme = light ? 'light' : 'dark';
  $('btnTheme').innerHTML = light ? MOON : SUN;
}

function toast(text) {
  const t = $('toast');
  t.textContent = text;
  t.hidden = false;
  clearTimeout(toast.timer);
  toast.timer = setTimeout(() => t.hidden = true, 3500);
}

/* items: {label, key, run, disabled} or '-' */
function showMenu(x, y, items) {
  const m = $('menu');
  m.innerHTML = items.map((it, i) => it === '-' ? '<hr>' : `<button data-i="${i}" ${it.disabled ? 'disabled' : ''}><span>${esc(it.label)}</span><kbd>${it.key ?? ''}</kbd></button>`).join('');
  m.hidden = false;
  m.style.left = Math.min(x, innerWidth - m.offsetWidth - 6) + 'px';
  m.style.top = Math.max(4, Math.min(y, innerHeight - m.offsetHeight - 6)) + 'px';
  m.onclick = e => {
    const b = e.target.closest('button');
    if (!b) return;
    e.stopPropagation();
    m.hidden = true;
    items[b.dataset.i].run();
  };
}
addEventListener('pointerdown', e => { if (!e.target.closest('#menu')) $('menu').hidden = true; });
addEventListener('dragover', e => e.preventDefault());
addEventListener('drop', e => e.preventDefault());

/* ---- engine ---------------------------------------------------------------- */

async function loadResults() {
  await backend('results');
  const r = await (await fetch(`results.json?${Date.now()}`)).json();
  app.resultsRevision = r.revision;
  const open = new Map(tables.audio.source.map(g => [g.base.id, g.open]));
  const groups = r.groups.map(g => ({ ...g, open: open.get(g.base.id) ?? true }));
  tables.audio.lowerQuality = new Set(r.lowerQuality);
  tables.audio.update(groups, app.state.settings.preselect ? r.preselected : [], r.flat?.map(g => ({ ...g, open: true })));
  tables.analysis.update(r.analysis, []);
}

let polling = null;
function poll() {
  // One poll at a time; callers waiting for fresh data share it, then check again.
  if (polling) return polling.then(poll);
  polling = (async () => {
    const before = app.state;
    app.state = await backend('state');
    let redraw = !before || JSON.stringify(before.folders) !== JSON.stringify(app.state.folders)
      || before.scan.state !== app.state.scan.state;
    if (app.state.revision !== app.resultsRevision) {
      await loadResults();
      redraw = true;
    } else if (app.state.scan.analysed > tables.analysis.source.length) {
      // New analysed files only: fetch those, not the whole list again.
      const tail = await backend('analysisTail', { from: tables.analysis.source.length });
      if (tail.revision === app.resultsRevision) {
        tables.analysis.append(tail.rows);
        redraw = true;
      }
    }
    if (redraw) render();
    drawStatus();
    reportEnd();
    document.querySelectorAll('.win').forEach(w => w.refresh?.());
  })().finally(() => polling = null);
  return polling;
}

/* Runs an action that changes results; shows its error. Returns true on success. */
async function act(method, params) {
  const { error } = await backend(method, params);
  await poll();
  if (error) ask('Duplicity', error, [{ label: 'OK', primary: true }]);
  return !error;
}

async function setSetting(key, value) {
  app.state = await backend('setSetting', { key, value });
  if (key === 'preselect' || key === 'flat') await loadResults();
  if (key === 'preselect' || key === 'flat' || key === 'theme') render();
}

function saveLayout() {
  setSetting('layout', JSON.stringify({ audio: tables.audio.layout(), analysis: tables.analysis.layout() }));
  render();
}

/* ---- actions ---------------------------------------------------------------- */

function actions(table) {
  const sel = table.selection(), marked = table.markedFiles(), one = sel[0];
  const count = table.source.length;
  const ignore = files => files.length && act('ignore', { ids: files.map(f => f.id) });
  const analyse = async files => {
    if (!files.length) return;
    if (await act('startScan', { analysis: true, ids: files.map(f => f.id) })) { app.view = 'analysis'; render(); }
  };
  const a = (label, run, key, needs = one, short) => ({ label, run, key, short, disabled: !needs });
  return {
    play: a('Play', () => openPlayer(one), '↩'),
    edit: a('Edit', () => openTagEditor(table, one), 'E'),
    finder: a('Show in Finder', () => backend('reveal', { id: one.id }), 'B'),
    spectrogram: a('Spectrogram analysis', () => openPlot(one, 'spectrogram'), 'S', one, 'Spectrogram'),
    sonogram: a('Sonogram analysis', () => openPlot(one, 'sonogram'), 'D', one, 'Sonogram'),
    automark: a('Automark files', () => openAutomark(table), 'A', count, 'Automark'),
    clear: a('Clear', () => act('clearResults', { analysis: table.name === 'analysis' }), '', count),
    mark: a('Mark/Unmark', () => { const on = !sel.every(f => table.marked.has(f.id)); table.setMarked(sel.map(f => f.id), on); render(); }, 'Space', one, 'Mark'),
    markLower: a('Mark all lower quality', () => {
      table.setMarked(table.files().filter(f => table.lowerQuality?.has(f.id)).map(f => f.id), true);
      render();
    }, '', table.grouped && table.lowerQuality?.size, 'Mark lower quality'),
    markNewer: a('Mark all newer files', () => {
      const newer = [];
      for (const g of table.source) {
        const files = [g.base, ...g.dups], oldest = Math.min(...files.map(f => f.mtime));
        for (const f of files) if (f.mtime > oldest) newer.push(f.id);
      }
      table.setMarked(newer, true);
      render();
    }, '', table.grouped && count, 'Mark newer'),
    unmarkAll: a('Unmark all', () => { table.setMarked(table.files().map(f => f.id), false); render(); }, '', marked.length),
    invert: a('Invert Marked Selection', () => { table.files().forEach(f => table.choice.set(f.id, !table.marked.has(f.id))); table.applyMarks(); render(); }, '', count),
    ignore: a('Ignore', () => ignore(sel), 'I'),
    ignoreMarked: a('Ignore marked', () => ignore(marked), '', marked.length),
    move: a('Move', () => moveFiles(sel), 'M'),
    moveMarked: a('Move marked', () => moveFiles(marked), '', marked.length),
    del: a('Delete', () => confirmDelete(sel), '⌫'),
    delMarked: a('Delete marked', () => confirmDelete(marked), '', marked.length),
    analyse: a('Analyse', () => analyse(sel), 'Z'),
    analyseMarked: a('Analyse marked', () => analyse(marked), '', marked.length),
    analyseAll: a('Analyse all', () => analyse(table.files()), '', count),
    keep: a('Keep only this one', () => {
      const others = table.groupOf(one);
      table.setMarked([others.base, ...others.dups].map(f => f.id).filter(id => id !== one.id), true);
      table.setMarked([one.id], false);
      render();
    }, 'K', one && table.grouped, 'Keep only this'),
    swap: a('Swap files', () => {
      const g = table.groupOf(one);
      const other = one.id === g.base.id ? g.dups[0] : g.base;
      act('swap', { a: one.id, b: other.id });
    }, '', one && table.grouped),
  };
}
const COMMON_MARK = ['mark', 'unmarkAll', 'invert', '-', 'ignore', 'ignoreMarked', '-', 'move', 'moveMarked', '-', 'del', 'delMarked'];
const MENUS = {
  audio: ['play', 'edit', 'finder', 'spectrogram', 'sonogram', '-', 'keep', 'automark', 'markLower', 'markNewer', 'clear', '-', ...COMMON_MARK, '-', 'analyse', 'analyseMarked', 'analyseAll', '-', 'swap'],
  analysis: ['play', 'finder', 'spectrogram', 'sonogram', '-', 'clear', '-', ...COMMON_MARK],
};
const menuItems = () => { const all = actions(tables[app.view]); return MENUS[app.view].map(id => id === '-' ? '-' : all[id]); };

/* ---- views ------------------------------------------------------------------ */

function renderSubbar() {
  // Built aside, then swapped in only if it differs: replacing a button under the
  // pointer between press and release loses the click.
  const bar = document.createElement('div');
  const button = (label, run, disabled, style = '') => {
    const b = document.createElement('button');
    b.textContent = label;
    b.className = style;
    b.disabled = !!disabled;
    b.onclick = e => run(e);
    bar.append(b);
  };
  const folders = app.state.folders;
  if (app.view === 'folders') {
    button('+ Add folder', addFolders);
    button('− Remove', () => changeFolders('removeFolder', { path: app.folder }), !app.folder);
    button('Clear', () => changeFolders('clearFolders'), !folders.length);
    showBar(bar);
    return;
  }
  const t = tables[app.view], all = actions(t);
  const marked = t.markedFiles();
  const size = marked.reduce((sum, f) => sum + f.size, 0).toFixed(1);
  button(marked.length ? `🗑 Delete marked: ${marked.length} file(s), ${size} MB` : '🗑 Nothing marked', all.delMarked.run, !marked.length, 'danger');
  const quick = { audio: ['play', 'edit', 'keep', 'mark', 'automark', 'markLower', 'markNewer', 'unmarkAll', 'move', 'del'],
                  analysis: ['play', 'spectrogram', 'sonogram', 'mark', 'unmarkAll', 'move', 'del'] };
  quick[app.view].forEach(id => button(all[id].short ?? all[id].label, all[id].run, all[id].disabled));
  button('Actions ▾', e => { const r = e.target.getBoundingClientRect(); showMenu(r.left, r.bottom + 4, menuItems()); });
  const space = document.createElement('div');
  space.className = 'spacer';
  bar.append(space);
  const right = document.createElement('div');   // wraps as one piece
  right.className = 'right';
  bar.append(right);
  if (t.grouped) {
    const l = document.createElement('label');
    l.innerHTML = `<input type="checkbox" ${app.state.settings.flat ? 'checked' : ''}> Flat grouping`;
    l.firstChild.onchange = e => setSetting('flat', e.target.checked);
    right.append(l);
  }
  const columns = document.createElement('button');
  columns.textContent = 'Columns ▾';
  columns.onclick = e => { const r = e.target.getBoundingClientRect(); t.columnMenu(r.left, r.bottom + 4); };
  right.append(columns);
  showBar(bar);
}

function showBar(bar) {
  const live = $('subbar');
  const signature = el => el.innerHTML + [...el.querySelectorAll('input')].map(i => i.checked).join();
  if (live.view === app.view && signature(live) === signature(bar)) {
    // Same look: keep the buttons, update what they do (the selection may have changed).
    const targets = live.querySelectorAll('button, input'), sources = bar.querySelectorAll('button, input');
    targets.forEach((el, i) => { el.onclick = sources[i].onclick; el.onchange = sources[i].onchange; });
    return;
  }
  live.view = app.view;
  live.replaceChildren(...bar.childNodes);
}

async function changeFolders(method, params) {
  app.state = await backend(method, params);
  render();
}
const addFolders = () => changeFolders('addFolders');
const analyseFolder = async paths => {
  if (await act('startScan', { analysis: true, paths })) { app.view = 'analysis'; render(); }
};

async function renderFolders(main) {
  const folders = app.state.folders;
  if (!folders.some(f => f.path === app.folder)) app.folder = folders[0]?.path ?? null;
  main.innerHTML = `<div class="split"><div class="tree">
    ${folders.map((f, i) => `<div class="folder ${f.path === app.folder ? 'selected' : ''}" data-i="${i}" title="${esc(f.path)}"><span>📁</span><span class="name">${esc(f.path)}</span><span class="badge">${f.reachable ? `Group: ${f.group ? '#' + f.group : 'None'}` : 'Unreachable'}</span></div>`).join('')}
    <div class="drop">${folders.length ? 'Drag folders here' : 'Empty folders list, add music folders with the button above or drag them here'}</div></div>
    <div class="column"></div></div>`;
  const tree = main.querySelector('.tree'), column = main.querySelector('.column');
  tree.onclick = e => { const f = e.target.closest('.folder'); if (f) { app.folder = folders[+f.dataset.i].path; render(); } };
  tree.oncontextmenu = e => {
    e.preventDefault();
    const row = e.target.closest('.folder');
    const target = row ? folders[+row.dataset.i] : null;
    const highest = Math.max(4, ...folders.map(f => f.group + 1));
    const groups = Array.from({ length: highest + 1 }, (_, g) => ({
      label: `${target?.group === g ? '✓' : '　'} Group ${g ? '#' + g : 'None'}`, disabled: !target,
      run: () => changeFolders('setFolderGroup', { path: target.path, group: g }),
    }));
    showMenu(e.clientX, e.clientY, [...groups, '-',
      { label: 'Add', run: addFolders },
      { label: 'Remove', disabled: !target, run: () => changeFolders('removeFolder', { path: target.path }) },
      { label: 'Analyse', disabled: !target, run: () => analyseFolder([target.path]) },
      { label: 'Clear', disabled: !folders.length, run: () => changeFolders('clearFolders') }]);
  };
  const wanted = app.folder;
  const files = wanted ? await backend('listFolder', { path: wanted }) : [];
  if (app.view !== 'folders' || app.folder !== wanted || !column.isConnected) return;
  column.innerHTML = files.length
    ? `<div class="tablewrap"><table class="grid" style="width:100%"><thead><tr><th>Name</th><th style="width:130px">Modified</th><th style="width:100px">Size</th></tr></thead><tbody>${files.map((f, i) => `<tr data-i="${i}"><td>${esc(f.name)}</td><td>${f.modified}</td><td class="num">${f.size} MB</td></tr>`).join('')}</tbody></table></div>`
    : `<p class="empty">${wanted ? 'No audio file directly in this folder.' : 'No folder selected.'}</p>`;
  column.oncontextmenu = e => {
    e.preventDefault();
    const tr = e.target.closest('tbody tr');
    if (tr) showMenu(e.clientX, e.clientY, [{ label: 'Analyse', run: () => analyseFolder([files[tr.dataset.i].path]) }]);
  };
  column.ondblclick = e => { const tr = e.target.closest('tbody tr'); if (tr) backend('openExternal', { path: files[tr.dataset.i].path }); };
}

function counters() {
  if (app.view === 'folders') return `${app.state.folders.length} folder(s)`;
  const t = tables[app.view], files = t.files(), mb = list => list.reduce((s, f) => s + f.size, 0).toFixed(1);
  const pairs = t.grouped ? `${t.source.reduce((s, g) => s + g.dups.length, 0)} pair(s) · ` : '';
  const marked = t.markedFiles();
  return `${pairs}${files.length} item(s) (${mb(files)} MB) · ${marked.length} marked (${mb(marked)} MB)`;
}

function render() {
  if (!app.state) return;
  applyTheme();
  $('views').innerHTML = VIEWS.map(([id, label]) => `<button data-view="${id}" aria-current="${id === app.view}">${label}</button>`).join('');
  tables.audio.flat = app.state.settings.flat;
  renderSubbar();
  const main = $('main');
  if (app.view === 'folders') {
    renderFolders(main);
  } else {
    tables[app.view].render(main, {
      changed: render,
      layoutChanged: saveLayout,
      menu: (x, y) => showMenu(x, y, menuItems()),
      open: openPlayer,
    });
    drawEmpty();
  }
  $('counters').textContent = counters();
  $('keys').hidden = app.view === 'folders';
  drawStartTitle();
}

function emptyMessage() {
  const s = app.state.scan, folders = app.state.folders.length;
  if (s.state !== 'idle') {
    const count = s.total ? `${s.done} / ${s.total} files` : 'Listing files…';
    const what = app.view === 'analysis' ? 'Files appear here as they are analysed.' : 'Duplicates appear here as they are found.';
    return `${s.state === 'paused' ? 'Paused' : 'Scanning'} — ${count}\n${what}`;
  }
  if (!folders) return 'Add folders, then press Start.';
  if (!s.total) return `Press Start to search your ${folders} folder(s).`;
  return app.view === 'analysis' ? 'No analysed file. Press Start on this tab to analyse your folders.'
    : `No duplicates found in ${s.done} files with the current thresholds.`;
}

function drawEmpty() {
  const empty = document.querySelector('#main .tablewrap > .empty');
  const text = emptyMessage();
  if (empty && app.view !== 'folders' && empty.textContent !== text) empty.textContent = text;
}

/* Says that a scan ran, even when it took seconds and gave the same results. */
function reportEnd() {
  const s = app.state.scan;
  if (!app.scanBegan || s.state !== 'idle') return;
  const seconds = Math.max(1, Math.round((Date.now() - app.scanBegan) / 1000));
  app.scanBegan = null;
  const groups = tables.audio.source, pairs = groups.reduce((n, g) => n + g.dups.length, 0);
  const found = app.view === 'analysis' ? `${tables.analysis.source.length} file(s) analysed` : `${pairs} duplicate pair(s)`;
  app.summary = `${s.done < s.total ? 'Scan stopped' : 'Scan finished'} at ${new Date().toLocaleTimeString()}: ${s.done} of ${s.total} files in ${fmtDuration(seconds)} — ${found}`;
  $('statusText').textContent = app.summary;
  toast(app.summary);
}

function drawStartTitle() {
  const idle = app.state.scan.state === 'idle';
  $('btnStart').title = !idle ? '' : app.view === 'analysis' ? 'Analyse the files of your folders' : 'Find duplicates in your folders';
}

function drawStatus() {
  drawEmpty();
  const s = app.state.scan;
  const running = s.state !== 'idle';
  const label = s.state === 'running' ? '❚❚ Pause' : s.state === 'paused' ? '▶ Continue' : '▶ Start';
  if ($('btnStart').textContent !== label) $('btnStart').textContent = label;
  drawStartTitle();
  $('btnStop').disabled = !running;
  $('progress').hidden = !running;
  $('progress').value = s.total ? s.done / s.total * 100 : 0;
  $('eta').textContent = s.state === 'running' && s.secondsLeft >= 0 ? `Estimated Time Remaining: ${fmtDuration(s.secondsLeft)}` : '';
  $('statusText').textContent = s.state === 'running' ? `Scanning… ${s.done} / ${s.total} files` : s.state === 'paused' ? `Paused at ${s.done} / ${s.total}` : app.summary ?? 'Ready';
  $('failures').hidden = !app.state.failures.length;
  $('failures').textContent = `${app.state.failures.length} file(s) not read`;
  const banner = $('banner');
  banner.hidden = app.state.cache.available;
  if (!banner.hidden) banner.innerHTML = `The cache folder is unreachable: <b>${esc(app.state.cache.folder)}</b>. Reconnect its drive, then <button id="retry">Retry</button> or choose another folder in Preferences.`;
  const retry = $('retry');
  if (retry) retry.onclick = () => act('retryCache');
}

/* ---- toolbar and keyboard ---------------------------------------------------- */

const trace = text => backend('trace', { text });
addEventListener('error', e => trace(`Page error: ${e.message} (${e.filename}:${e.lineno})`));
addEventListener('unhandledrejection', e => trace(`Page error: ${e.reason?.stack ?? e.reason}`));
$('btnStart').onmousedown = () => trace('Start button: pressed');
$('btnStart').onclick = async () => {
  if (!app.state) return trace('Start button: clicked before the application was ready');
  const s = app.state.scan.state, began = Date.now();
  trace(`Start button: click, scan ${s}`);
  if (s === 'idle') {
    const analysis = app.view === 'analysis';   // the tab decides: Audio Analysis analyses, any other tab finds duplicates
    $('statusText').textContent = 'Starting…';
    app.scanBegan = Date.now();
    const accepted = await act('startScan', { analysis });
    if (!accepted) app.scanBegan = null;
    trace(`Start button: scan ${accepted ? 'accepted' : 'refused'} after ${Date.now() - began} ms`);
    if (accepted) {
      // A new duplicate scan starts from a clean pre-selection.
      if (!analysis) tables.audio.choice.clear();
      app.view = analysis ? 'analysis' : 'audio';
      render();
    }
  } else {
    await backend('pauseScan', { paused: s === 'running' });
    await poll();
  }
};
$('btnStop').onclick = async () => { await backend('stopScan'); await poll(); };
$('failures').onclick = () => ask('Files not read', app.state.failures.join('\n'), [{ label: 'OK', primary: true }]);

async function fileCommand(command) {
  if (command === 'open') {
    const r = await backend('open');
    if (r.error) return toast(r.error);
    if (r.opened) {
      await poll();
      tables.audio.choice = new Map(tables.audio.files().map(f => [f.id, r.marked.includes(f.id)]));
      tables.audio.applyMarks();
      app.view = 'audio';
      render();
    }
  } else if (command === 'save' || command === 'saveAs') {
    const { error } = await backend('save', { as: command === 'saveAs', marked: [...tables.audio.marked] });
    if (error) toast(error);
  } else if (command.startsWith('export:')) {
    const { error } = await backend('export', { format: command.slice(7) });
    if (error) toast(error);
  }
}
window.onMenu = command => {
  if (command === 'preferences') openPreferences();
  else if (command.startsWith('view:')) { app.view = command.slice(5); render(); }
  else fileCommand(command);
};

$('btnFile').onclick = e => {
  const r = e.target.getBoundingClientRect();
  const item = (label, command, key) => ({ label, key, run: () => fileCommand(command) });
  showMenu(r.left, r.bottom + 4, [item('Open…', 'open', '⌘O'), item('Save', 'save', '⌘S'), item('Save As…', 'saveAs', '⇧⌘S'), '-',
    item('Export CSV…', 'export:csv'), item('Export HTML…', 'export:html'), item('Export M3U…', 'export:m3u')]);
};
$('btnPrefs').onclick = openPreferences;
$('btnTheme').onclick = () => setSetting('theme', app.state.settings.theme === 'light' ? 'dark' : 'light');
$('btnHelp').onclick = () => openHelp(app.view);
addEventListener('click', e => { const h = e.target.closest('[data-help]'); if (h) openHelp(h.dataset.help); });
$('views').onclick = e => { const b = e.target.closest('button'); if (b) { app.view = b.dataset.view; render(); } };

/* Clicking a button or a checkbox must not take the keyboard away from the list. */
addEventListener('mousedown', e => { if (e.target.closest?.('button, input.mark')) e.preventDefault(); });

const SHORTCUTS = { k: 'keep', Delete: 'del', Enter: 'play', e: 'edit', b: 'finder', s: 'spectrogram', d: 'sonogram', a: 'automark', ' ': 'mark', i: 'ignore', m: 'move', Backspace: 'del', z: 'analyse' };
addEventListener('keydown', e => {
  const command = e.metaKey || e.ctrlKey;
  if (command && e.key === ',') { e.preventDefault(); return openPreferences(); }
  if (command && e.key.toLowerCase() === 'o') { e.preventDefault(); return fileCommand('open'); }
  if (command && e.key.toLowerCase() === 's') { e.preventDefault(); return fileCommand(e.shiftKey ? 'saveAs' : 'save'); }
  if (e.key === 'Escape') {
    $('menu').hidden = true;
    const top = [...document.querySelectorAll('.win')].pop();
    if (top) removeWindow(top);
    return;
  }
  if (!(e.target instanceof Element) || e.target.closest('input:not(.mark), select, textarea, .win') || app.view === 'folders') return;
  const table = tables[app.view];
  if (command && e.key === 'Backspace') {
    e.preventDefault();
    const all = actions(table).delMarked;
    return all.disabled ? undefined : all.run();
  }
  if (table.navigate(e)) return e.preventDefault();
  if (command) return;
  const id = SHORTCUTS[e.key.length === 1 ? e.key.toLowerCase() : e.key];
  if (!id || !MENUS[app.view].includes(id)) return;
  e.preventDefault();
  const action = actions(tables[app.view])[id];
  if (!action.disabled) action.run();
});

window.startApp = async () => {
  await poll();
  try {
    const layout = JSON.parse(app.state.settings.layout || '{}');
    tables.audio.restore(layout.audio);
    tables.analysis.restore(layout.analysis);
  } catch { /* first launch */ }
  if (tables.audio.source.length) app.view = 'audio';
  render();
  const tick = async () => {
    await poll();
    setTimeout(tick, app.state.scan.state === 'idle' && !app.state.player.playing ? 700 : 300);
  };
  tick();
  backend('ready');
};
