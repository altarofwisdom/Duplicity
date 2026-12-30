'use strict';
/* Views, toolbar, menus, scan simulation, keyboard shortcuts. */

const AUDIO_COLS = 'file pairs folder filename content tags duration size date bitrate artist title album format group samplerate channels clipping absmean absmax minstep maxfreq silence clicks spectrogram';
const ANALYSIS_COLS = 'file folder filename artist title album format samplerate size date bitrate channels duration clipping silence absmean minstep absmax maxfreq clicks spectrogram';

const tables = {
  audio: new Table('audio', AUDIO_COLS, 'file pairs folder content tags duration size bitrate spectrogram', AUDIO_GROUPS, true),
  analysis: new Table('analysis', ANALYSIS_COLS, 'file folder format samplerate bitrate channels duration clipping absmean minstep absmax maxfreq spectrogram', ANALYSIS, false),
};
const VIEWS = [['folders', 'Folders'], ['audio', 'Audio Results'], ['analysis', 'Audio Analysis']];
let view = 'audio', folderIndex = 0, scan = null;

const $ = id => document.getElementById(id);

function toast(text) {
  const t = $('toast');
  t.textContent = text;
  t.hidden = false;
  clearTimeout(toast.timer);
  toast.timer = setTimeout(() => t.hidden = true, 2600);
}

/* Pre-selection of lower-quality copies (REQ-MARK-004).
   Lossless beats lossy. FLAC and WAV are equal: both are kept. */
const LOSSLESS = new Set(['FLAC', 'WAV', 'AIFF', 'ALAC']);
const SAME_RECORDING = 90; // content score from which a copy is safe to pre-select

function lowerQualityCopies(group) {
  const copies = [group.base, ...group.dups.filter(d => d.content >= SAME_RECORDING)];
  const rank = f => LOSSLESS.has(f.format) ? 1e9 + f.samplerate : f.bitrate;
  const best = Math.max(...copies.map(rank));
  const kept = new Set();
  return copies.filter(f => {
    if (rank(f) < best) return true;
    const slot = LOSSLESS.has(f.format) ? f.format : 'lossy'; // an extra identical copy is selected too
    if (kept.has(slot)) return true;
    kept.add(slot);
    return false;
  });
}

function applyPreselection() {
  const t = tables.audio;
  t.marked.clear();
  if (settings.preselect) t.source.forEach(g => lowerQualityCopies(g).forEach(f => t.marked.add(f.id)));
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

/* Every row action; each view lists the ids it offers. */
function actions(table) {
  const sel = table.selection(), marked = table.markedFiles(), one = sel[0];
  const ignore = files => { if (!files.length) return; ignored += files.length; table.remove(files); render(); toast(`${files.length} file(s) added to the ignore list`); };
  const analyse = files => { toast(`${files.length} file(s) analysed`); render(); };
  const a = (label, run, key, needs = one) => ({ label, run, key, disabled: !needs });
  return {
    play: a('Play', () => openPlayer(one), '↩'),
    edit: a('Edit', () => openTagEditor(table, one), 'E'),
    finder: a('Show in Finder', () => toast(`Finder shows ${one.folder}/${one.filename}`), 'B'),
    spectrogram: a('Spectrogram analysis', () => openPlot(one, 'spectrogram'), 'S'),
    sonogram: a('Sonogram analysis', () => openPlot(one, 'sonogram'), 'D'),
    automark: a('Automark files', () => openAutomark(table), 'A', table.source.length),
    clear: a('Clear', () => { table.source.length = 0; table.selected.clear(); table.marked.clear(); render(); }, '', table.source.length),
    mark: a('Mark/Unmark', () => { sel.forEach(f => table.marked.has(f.id) ? table.marked.delete(f.id) : table.marked.add(f.id)); render(); }, 'Space'),
    unmarkAll: a('Unmark all', () => { table.marked.clear(); render(); }, '', marked.length),
    invert: a('Invert Marked Selection', () => { table.files().forEach(f => table.marked.has(f.id) ? table.marked.delete(f.id) : table.marked.add(f.id)); render(); }, '', table.source.length),
    ignore: a('Ignore', () => ignore(sel), 'I'),
    ignoreMarked: a('Ignore marked', () => ignore(marked), '', marked.length),
    move: a('Move', () => moveFiles(table, sel), 'M'),
    moveMarked: a('Move marked', () => moveFiles(table, marked), '', marked.length),
    del: a('Delete', () => confirmDelete(table, sel), '⌫'),
    delMarked: a('Delete marked', () => confirmDelete(table, marked), '', marked.length),
    analyse: a('Analyse', () => analyse(sel), 'Z'),
    analyseMarked: a('Analyse marked', () => analyse(marked), '', marked.length),
    analyseAll: a('Analyse all', () => analyse(table.files()), '', table.source.length),
    swap: a('Swap files', () => {
      const g = table.groupOf(one), other = one === g.base ? g.dups[0] : g.base;
      [one.folder, other.folder] = [other.folder, one.folder];
      render();
      toast('The two files exchanged their folders');
    }, '', one && table.grouped),
  };
}
const COMMON_MARK = ['mark', 'unmarkAll', 'invert', '-', 'ignore', 'ignoreMarked', '-', 'move', 'moveMarked', '-', 'del', 'delMarked'];
const MENUS = {
  audio: ['play', 'edit', 'finder', 'spectrogram', 'sonogram', '-', 'automark', 'clear', '-', ...COMMON_MARK, '-', 'analyse', 'analyseMarked', 'analyseAll', '-', 'swap'],
  analysis: ['play', 'finder', 'spectrogram', 'sonogram', '-', 'clear', '-', ...COMMON_MARK],
};
const menuItems = () => { const all = actions(tables[view]); return MENUS[view].map(id => id === '-' ? '-' : all[id]); };

function renderSubbar() {
  const bar = $('subbar');
  bar.innerHTML = '';
  const button = (label, run, disabled) => {
    const b = document.createElement('button');
    b.textContent = label;
    b.disabled = !!disabled;
    b.onclick = e => run(e);
    bar.append(b);
  };
  if (view === 'folders') {
    button('+ Add folder', addFolder);
    button('− Remove', () => { SELECTED_FOLDERS.splice(folderIndex, 1); folderIndex = 0; render(); }, !SELECTED_FOLDERS.length);
    button('Clear', () => { SELECTED_FOLDERS.length = 0; render(); }, !SELECTED_FOLDERS.length);
    return;
  }
  const t = tables[view], all = actions(t);
  const quick = { audio: ['play', 'edit', 'spectrogram', 'automark', 'mark', 'move', 'del', 'delMarked'], analysis: ['play', 'spectrogram', 'sonogram', 'mark', 'move', 'del'] };
  quick[view].forEach(id => button(all[id].label, all[id].run, all[id].disabled));
  button('Actions ▾', e => { const r = e.target.getBoundingClientRect(); showMenu(r.left, r.bottom + 4, menuItems()); });
  const space = document.createElement('div');
  space.className = 'spacer';
  bar.append(space);
  if (t.grouped) {
    const l = document.createElement('label');
    l.innerHTML = `<input type="checkbox" ${settings.flat ? 'checked' : ''}> Flat grouping mode`;
    l.firstChild.onchange = e => { settings.flat = e.target.checked; render(); };
    bar.append(l);
  }
  button('Columns ▾', e => { const r = e.target.getBoundingClientRect(); t.columnMenu({ clientX: r.left, clientY: r.bottom + 4 }, render); });
}

function addFolder() {
  SELECTED_FOLDERS.push({ path: '/Music/New folder ' + (SELECTED_FOLDERS.length + 1), group: 'None' });
  folderIndex = SELECTED_FOLDERS.length - 1;
  render();
}

function filesOf(path) {
  return ANALYSIS.filter(f => f.folder === path);
}

function renderFolders(main) {
  main.innerHTML = `<div class="split"><div class="tree">
    ${SELECTED_FOLDERS.map((f, i) => `<div class="folder ${i === folderIndex ? 'selected' : ''}" data-i="${i}"><span>📁</span><span class="name">${esc(f.path)}</span><span class="badge">Group: ${f.group}</span></div>`).join('')}
    <div class="drop">${SELECTED_FOLDERS.length ? 'Drag folders here' : 'Empty folders list, add music folders with the button above or drag them here'}</div></div>
    <div class="column"></div></div>`;
  const tree = main.querySelector('.tree'), column = main.querySelector('.column');
  const current = SELECTED_FOLDERS[folderIndex];
  const files = current ? filesOf(current.path) : [];
  column.innerHTML = files.length
    ? `<div class="tablewrap"><table class="grid"><thead><tr><th>Name</th><th>Modified</th><th>Size</th></tr></thead><tbody>${files.map((f, i) => `<tr data-i="${i}"><td>${esc(f.filename)}</td><td>${f.date}</td><td class="num">${f.size} MB</td></tr>`).join('')}</tbody></table></div>`
    : '<p class="empty">No files to show.</p>';
  const analyse = n => ({ label: 'Analyse', run: () => { view = 'analysis'; render(); toast(`${n} file(s) analysed`); } });
  const groups = ['None', '#1', '#2', '#3', '#4', '#5'];
  tree.onclick = e => { const f = e.target.closest('.folder'); if (f) { folderIndex = +f.dataset.i; render(); } };
  tree.oncontextmenu = e => {
    e.preventDefault();
    const row = e.target.closest('.folder');
    if (row) folderIndex = +row.dataset.i;
    const target = SELECTED_FOLDERS[folderIndex];
    showMenu(e.clientX, e.clientY, [
      ...groups.map(g => ({ label: `${target?.group === g ? '✓' : '　'} Group ${g}`, disabled: !row, run: () => { target.group = g; render(); } })),
      '-', { label: 'Add', run: addFolder }, { label: 'Remove', disabled: !row, run: () => { SELECTED_FOLDERS.splice(folderIndex, 1); folderIndex = 0; render(); } },
      analyse(target ? filesOf(target.path).length : 0), { label: 'Clear', run: () => { SELECTED_FOLDERS.length = 0; render(); } },
    ]);
  };
  const drop = tree.querySelector('.drop');
  drop.ondragover = e => { e.preventDefault(); drop.classList.add('over'); };
  drop.ondragleave = () => drop.classList.remove('over');
  drop.ondrop = e => { e.preventDefault(); addFolder(); };
  column.oncontextmenu = e => { e.preventDefault(); if (e.target.closest('tbody tr')) showMenu(e.clientX, e.clientY, [analyse(1)]); };
  column.ondblclick = e => { const tr = e.target.closest('tbody tr'); if (tr) toast(`The default application opens ${files[tr.dataset.i].filename}`); };
}

function counters() {
  if (view === 'folders') return `${SELECTED_FOLDERS.length} folder(s)`;
  const t = tables[view], files = t.files(), mb = list => list.reduce((s, f) => s + f.size, 0).toFixed(1);
  const pairs = t.grouped ? `${t.source.reduce((s, g) => s + g.dups.length, 0)} pair(s) · ` : '';
  const marked = t.markedFiles();
  return `${pairs}${files.length} item(s) (${mb(files)} MB) · ${marked.length} marked (${mb(marked)} MB)`;
}

function render() {
  $('views').innerHTML = VIEWS.map(([id, label]) => `<button data-view="${id}" aria-current="${id === view}">${label}</button>`).join('');
  Object.values(tables).forEach(t => t.flat = settings.flat);
  renderSubbar();
  const main = $('main');
  if (view === 'folders') {
    renderFolders(main);
  } else {
    if (main.dataset.view !== view) main.innerHTML = '';
    tables[view].render(main, render, (x, y) => showMenu(x, y, menuItems()), openPlayer);
  }
  main.dataset.view = view;
  $('counters').textContent = counters();
}

function updateScan() {
  const total = 4812, done = Math.round(scan.percent / 100 * total), left = Math.round((100 - scan.percent) * 1.4);
  $('statusText').textContent = scan.paused ? 'Paused' : `Scanning… ${done} / ${total} files`;
  $('progress').value = scan.percent;
  $('eta').textContent = scan.paused ? '' : `Estimated Time Remaining: ${fmtDuration(left)}`;
  document.title = `${Math.round(scan.percent)}% — Duplicity`;
}
function stopScan(message) {
  clearInterval(scan?.timer);
  scan = null;
  $('btnStart').textContent = '▶ Start';
  $('btnStop').disabled = true;
  $('progress').hidden = true;
  $('eta').textContent = '';
  $('statusText').textContent = message;
  document.title = 'Duplicity — UI mock-up';
}
$('btnStart').onclick = () => {
  if (!scan) {
    scan = { percent: 0, paused: false };
    scan.timer = setInterval(() => {
      if (scan.paused) return;
      scan.percent += .8;
      if (scan.percent >= 100) { applyPreselection(); stopScan('Scan complete'); return render(); }
      updateScan();
    }, 200);
    view = $('mode').value === 'dups' ? 'audio' : 'analysis';
    render();
  } else {
    scan.paused = !scan.paused;
  }
  $('btnStart').textContent = scan.paused ? '▶ Continue' : '❚❚ Pause';
  $('btnStop').disabled = false;
  $('progress').hidden = false;
  updateScan();
};
$('btnStop').onclick = () => stopScan('Scan stopped, results kept');

$('btnFile').onclick = e => {
  const r = e.target.getBoundingClientRect();
  const item = (label, key) => ({ label, key, run: () => toast(`${label.replace('…', '')}: the system file dialog opens here`) });
  showMenu(r.left, r.bottom + 4, [item('Open…', '⌘O'), item('Save', '⌘S'), item('Save As…', '⇧⌘S'), '-', item('Export CSV…'), item('Export HTML…'), item('Export M3U…')]);
};
$('btnPrefs').onclick = openPreferences;
const openHelp = topic => openWindow('help', 'Help', 420, `<p>Bundled help page: <b>${esc(topic)}</b></p>`);
$('btnHelp').onclick = () => openHelp(view);
addEventListener('click', e => { const h = e.target.closest('[data-help]'); if (h) openHelp(h.dataset.help); });
$('views').onclick = e => { const b = e.target.closest('button'); if (b) { view = b.dataset.view; render(); } };

const SHORTCUTS = { Enter: ['play'], e: ['edit'], b: ['finder'], s: ['spectrogram'], d: ['sonogram'], a: ['automark'], ' ': ['mark'], i: ['ignore'], m: ['move'], Backspace: ['del'], z: ['analyse'] };
addEventListener('keydown', e => {
  if ((e.metaKey || e.ctrlKey) && e.key === ',') { e.preventDefault(); return openPreferences(); }
  if (e.key === 'Escape') { $('menu').hidden = true; [...document.querySelectorAll('.win')].pop()?.remove(); return; }
  if (e.metaKey || e.ctrlKey || e.target.closest('input, select, button, .win') || view === 'folders') return;
  const ids = SHORTCUTS[e.key.length === 1 ? e.key.toLowerCase() : e.key];
  const id = ids?.find(i => MENUS[view].includes(i));
  if (!id) return;
  e.preventDefault();
  const action = actions(tables[view])[id];
  if (!action.disabled) action.run();
});

applyPreselection();
render();
