'use strict';
/* Result table: sort, resize, reorder, show/hide, selection, marking, groups.
   Only the rows on screen are in the page, whatever the number of results. */

const fmtDuration = s => `${Math.floor(s / 60)}:${String(Math.floor(s % 60)).padStart(2, '0')}`;
const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
const ROW = 25;
const MARK_WIDTH = 64;   // the delete checkbox column, always first

/* [key, title, width, kind] */
const C = {
  file: ['file', 'File', 290, 'file'], pairs: ['pairs', 'Pairs', 55, 'num'], folder: ['folder', 'Folder', 200], filename: ['filename', 'Filename', 220],
  content: ['content', '% content', 90, 'score'], tags: ['tags', '% tags', 90, 'score'],
  duration: ['duration', 'Duration', 75, 'num'], size: ['size', 'Size', 80, 'num'], date: ['date', 'Date', 95], bitrate: ['bitrate', 'Bitrate', 75, 'num'],
  artist: ['artist', 'Artist', 120], title: ['title', 'Title', 140], album: ['album', 'Album', 130], format: ['format', 'Format', 70], group: ['group', 'Group', 60],
  samplerate: ['samplerate', 'Sample rate', 95, 'num'], channels: ['channels', 'Channels', 75],
  clipping: ['clipping', 'Clipping', 70, 'num'], absmean: ['absmean', 'Mean(abs.)', 85, 'num'], absmax: ['absmax', 'Max(abs.)', 80, 'num'],
  minstep: ['minstep', 'Step', 80, 'num'], maxfreq: ['maxfreq', 'Max Freq.', 85, 'num'], silence: ['silence', 'Silence', 65, 'num'],
  clicks: ['clicks', 'Clicks', 55, 'num'], spectrogram: ['spectrogram', 'Spectrogram', 112, 'spec'],
  waveform: ['waveform', 'Waveform', 112, 'wave'],
  genre: ['genre', 'Genre', 130], bpm: ['bpm', 'BPM', 60, 'num'], rating: ['rating', 'Rating', 80, 'stars'],
  key: ['key', 'Key', 60], energy: ['energy', 'Energy', 65, 'num'],
};
const cols = keys => keys.split(' ').map(k => C[k]);

/* Warning rules of REQ-ANA-004 */
const FLAGS = {
  samplerate: f => f.samplerate <= 22050, bitrate: f => f.bitrate <= 64, channels: f => f.channels === 'Mono',
  clipping: f => f.clipping >= 100, absmean: f => f.absmean >= .1, minstep: f => f.minstep >= .00004,
  absmax: f => f.absmax <= .25, maxfreq: f => f.maxfreq <= 12000,
};

class Table {
  constructor(name, columns, shown, grouped) {
    Object.assign(this, { name, columns: cols(columns), source: [], grouped, sort: null, selected: new Set(), marked: new Set(),
      choice: new Map(), preselected: new Set(), anchor: null, cursor: null, cursorIndex: 0, flat: false, host: null, wrap: null, view: [] });
    this.hidden = new Set(this.columns.map(c => c[0]).filter(k => !shown.split(' ').includes(k)));
    this.widths = Object.fromEntries(this.columns.map(c => [c[0], c[2]]));
  }

  /* ---- layout persistence */
  layout() { return { order: this.columns.map(c => c[0]), hidden: [...this.hidden], widths: this.widths, sort: this.sort }; }
  restore(saved) {
    if (!saved) return;
    const rank = k => { const i = saved.order.indexOf(k); return i < 0 ? 999 : i; };
    this.columns.sort((a, b) => rank(a[0]) - rank(b[0]));
    // A column added since the layout was saved starts as this table defines it (shown or hidden).
    const added = this.columns.map(c => c[0]).filter(k => !saved.order.includes(k) && this.hidden.has(k));
    this.hidden = new Set([...saved.hidden, ...added]);
    Object.assign(this.widths, saved.widths);
    this.sort = saved.sort;
  }

  /* ---- data */
  rows() {
    const key = this.sort?.key, dir = this.sort?.dir ?? 1;
    const value = f => key === 'file' ? f.filename : f[key] ?? -1;
    const cmp = (a, b) => dir * (value(a) > value(b) ? 1 : value(a) < value(b) ? -1 : 0);
    if (!this.grouped) {
      const list = [...this.source];
      if (key) list.sort(cmp);
      return list.map(file => ({ file }));
    }
    // Flat mode: every file is an entry of its own with all its duplicates under it.
    const groups = [...(this.flat && this.flatSource ? this.flatSource : this.source)];
    if (key) groups.sort((a, b) => cmp(a.base, b.base));
    const out = [];
    for (const g of groups) {
      out.push({ file: g.base, group: g, base: true });
      if (g.open || this.flat) for (const d of key ? [...g.dups].sort(cmp) : g.dups) out.push({ file: d, group: g });
    }
    return out;
  }

  files() {
    const all = this.grouped ? this.source.flatMap(g => [g.base, ...g.dups]) : this.source;
    return [...new Map(all.map(f => [f.id, f])).values()];
  }
  selection() { return this.files().filter(f => this.selected.has(f.id)); }
  markedFiles() { return this.files().filter(f => this.marked.has(f.id)); }
  groupOf(file) { return this.grouped ? this.source.find(g => g.base.id === file.id || g.dups.some(d => d.id === file.id)) : null; }

  /* A choice made by the user wins over the automatic pre-selection. */
  setMarked(ids, on) {
    for (const id of ids) this.choice.set(id, on);
    this.applyMarks();
  }
  applyMarks() {
    this.marked = new Set(this.files().map(f => f.id).filter(id => this.choice.has(id) ? this.choice.get(id) : this.preselected.has(id)));
  }
  /* Rows analysed since the last update; a flat list only. */
  append(rows) {
    for (const row of rows) this.source.push(row);
  }
  update(source, preselected, flatSource = null) {
    this.source = source;
    this.flatSource = flatSource;
    this.preselected = new Set(preselected);
    const present = new Set(this.files().map(f => f.id));
    this.selected = new Set([...this.selected].filter(id => present.has(id)));
    this.applyMarks();
    if (this.cursor !== null && !present.has(this.cursor)) {
      const rows = this.rows();
      const row = rows[Math.min(this.cursorIndex, rows.length - 1)];
      this.cursor = this.anchor = row?.file.id ?? null;
      this.selected = new Set(row ? [row.file.id] : []);
    }
  }

  /* ---- keyboard */
  rowIndex() {
    if (this.view[this.cursorIndex]?.file.id === this.cursor) return this.cursorIndex;
    return this.view.findIndex(r => r.file.id === this.cursor);
  }

  go(index, extend = false) {
    if (!this.view.length) return;
    index = Math.max(0, Math.min(index, this.view.length - 1));
    const id = this.view[index].file.id;
    this.cursor = id;
    this.cursorIndex = index;
    if (extend && this.anchor !== null) {
      const a = this.view.findIndex(r => r.file.id === this.anchor);
      this.selected = new Set(this.view.slice(Math.min(a, index), Math.max(a, index) + 1).map(r => r.file.id));
    } else {
      this.selected = new Set([id]);
      this.anchor = id;
    }
    this.reveal(index);
    this.handlers.changed();
  }

  reveal(index) {
    const top = index * ROW, visible = this.wrap.clientHeight - ROW;   // minus the header
    if (top < this.wrap.scrollTop) this.wrap.scrollTop = top;
    else if (top + ROW > this.wrap.scrollTop + visible) this.wrap.scrollTop = top + ROW - visible;
  }

  /* Returns true when the key moved around the list. */
  navigate(e) {
    if (!this.view.length || !this.wrap) return false;
    const at = this.rowIndex(), page = Math.max(1, Math.floor(this.wrap.clientHeight / ROW) - 2);
    const row = this.view[at];
    const nextGroup = step => {
      for (let i = at + step; i >= 0 && i < this.view.length; i += step) if (this.view[i].base) return i;
      return at;
    };
    if ((e.metaKey || e.ctrlKey) && e.key.toLowerCase() === 'a') {
      this.selected = new Set(this.view.map(r => r.file.id));
      this.handlers.changed();
      return true;
    }
    if (e.metaKey || e.ctrlKey) return false;
    const target = {
      ArrowDown: () => at < 0 ? 0 : e.altKey && this.grouped ? nextGroup(1) : at + 1,
      ArrowUp: () => at < 0 ? 0 : e.altKey && this.grouped ? nextGroup(-1) : at - 1,
      PageDown: () => at + page, PageUp: () => at - page,
      Home: () => 0, End: () => this.view.length - 1,
    }[e.key];
    if (target) { this.go(target(), e.shiftKey); return true; }
    if (!this.grouped || !row || (e.key !== 'ArrowLeft' && e.key !== 'ArrowRight')) return false;
    if (e.key === 'ArrowRight') {
      if (row.base && !row.group.open) { row.group.open = true; this.handlers.changed(); }
      else this.go(at + 1);
    } else if (row.base) {
      if (row.group.open && !this.flat) { row.group.open = false; this.handlers.changed(); }
    } else {
      this.go(this.view.findIndex(r => r.base && r.group === row.group));
    }
    return true;
  }

  /* ---- drawing */
  cell(row, [key, , , kind]) {
    const f = row.file;
    if (kind === 'file') {
      const arrow = row.base ? `<button class="disclose" ${this.flat ? 'disabled' : ''}>${row.group.open || this.flat ? '▾' : '▸'}</button>` : '';
      return `<span class="${this.grouped && !row.base ? 'child' : ''}">${arrow}<span class="name">${esc(f.filename)}</span></span>`;
    }
    if (key === 'pairs') return row.base ? row.group.dups.length : '';
    if (kind === 'spec' || kind === 'wave') return `<canvas class="mini ${kind}" width="96" height="18" data-id="${f.id}"></canvas>`;
    const v = f[key];
    if (key === 'bpm' || key === 'energy') return v ? v : '';
    if (key === 'rating') return v ? `<span class="stars" title="${v} / 5">${'★'.repeat(v)}<span class="off">${'★'.repeat(5 - v)}</span></span>` : '';
    if (v === undefined || v === '' || (row.base && kind === 'score')) return '';
    if (kind === 'score') return `<span class="score"><i style="width:${v}%"></i><b>${v}%</b></span>`;
    const text = key === 'duration' ? fmtDuration(v) : key === 'size' ? `${v} MB` : key === 'bitrate' ? `${v}k` : esc(v);
    return FLAGS[key]?.(f) ? `<span class="warn">${text}</span>` : text;
  }

  render(host, handlers) {
    this.handlers = handlers;
    this.view = this.rows();
    const visible = this.columns.filter(c => !this.hidden.has(c[0]));
    const fresh = !this.wrap || this.wrap.parentElement !== host;
    if (fresh) {
      this.wrap = document.createElement('div');
      this.wrap.className = 'tablewrap';
      host.replaceChildren(this.wrap);
      this.bind(this.wrap);
    }
    const position = [this.wrap.scrollLeft, this.wrap.scrollTop];
    if (!this.view.length) {
      this.wrap.innerHTML = '<p class="empty" style="white-space:pre-line"></p>';
      return;
    }
    this.wrap.innerHTML = `<table class="grid"><colgroup><col style="width:${MARK_WIDTH}px">${visible.map(c => `<col style="width:${this.widths[c[0]]}px">`).join('')}</colgroup>
      <thead><tr><th class="markcol" title="Checked files are the ones “Delete marked” removes">Delete</th>${visible.map(c => `<th data-key="${c[0]}">${c[1]}${this.sort?.key === c[0] ? (this.sort.dir > 0 ? ' ↑' : ' ↓') : ''}<span class="grip"></span></th>`).join('')}</tr></thead>
      <tbody></tbody></table>`;
    this.visible = visible;
    this.fit();
    this.bindHeader();
    this.drawn = null;
    this.drawBody(position[1]);
    this.wrap.scrollLeft = position[0];
    this.wrap.scrollTop = position[1];
  }

  drawBody(scrollTop = this.wrap.scrollTop) {
    const body = this.wrap.querySelector('tbody');
    if (!body) return;
    const height = this.wrap.clientHeight || 800;
    const first = Math.max(0, Math.min(Math.floor(scrollTop / ROW) - 10, this.view.length - 1));
    const last = Math.min(this.view.length, first + Math.ceil(height / ROW) + 20);
    if (this.drawn && this.drawn[0] === first && this.drawn[1] === last) return;
    this.drawn = [first, last];
    const spacer = n => n > 0 ? `<tr class="spacer-row"><td colspan="${this.visible.length + 1}" style="height:${n * ROW}px"></td></tr>` : '';
    body.innerHTML = spacer(first) + this.view.slice(first, last).map((r, i) => `<tr data-i="${first + i}"
        class="${r.base ? 'base' : ''} ${(first + i) % 2 ? 'odd' : ''} ${this.selected.has(r.file.id) ? 'selected' : ''} ${this.marked.has(r.file.id) ? 'marked' : ''} ${first + i === this.rowIndex() ? 'cursor' : ''}">
        <td class="markcol"><input type="checkbox" class="mark" tabindex="-1" aria-label="Delete ${esc(r.file.filename)}" ${this.marked.has(r.file.id) ? 'checked' : ''}></td>
        ${this.visible.map(c => `<td class="${c[3] === 'num' ? 'num' : ''}">${this.cell(r, c)}</td>`).join('')}</tr>`).join('')
      + spacer(this.view.length - last);
    const colour = getComputedStyle(document.body).getPropertyValue('--accent');
    for (const cv of body.querySelectorAll('canvas.mini')) {
      const g = cv.getContext('2d');
      const file = this.view[+cv.closest('tr').dataset.i].file;
      g.fillStyle = colour;
      if (cv.classList.contains('wave')) {
        const bar = (levels, alpha) => { g.globalAlpha = alpha; levels.forEach((v, i) => { const h = Math.max(1, v * 18); g.fillRect(i, (18 - h) / 2, 1, h); }); };
        bar(file.wavePeak, 0.4);   // peak behind, semi-transparent
        bar(file.waveRms, 1);      // RMS in front, opaque
        g.globalAlpha = 1;
      }
      else file.spectrogram.forEach((v, i) => g.fillRect(i * 3, 18 - v * 18, 2, v * 18));
    }
  }

  rowOf(e) {
    const tr = e.target.closest('tbody tr[data-i]');
    return tr ? this.view[+tr.dataset.i] : null;
  }

  select(e, row) {
    const id = row.file.id;
    if (e.shiftKey && this.anchor !== null) {
      const ids = this.view.map(r => r.file.id), a = ids.indexOf(this.anchor), b = ids.indexOf(id);
      this.selected = new Set(ids.slice(Math.min(a, b), Math.max(a, b) + 1));
    } else if (e.metaKey || e.ctrlKey) {
      this.selected.has(id) ? this.selected.delete(id) : this.selected.add(id);
      this.anchor = id;
    } else {
      this.selected = new Set([id]);
      this.anchor = id;
    }
    this.cursor = id;
    this.cursorIndex = this.view.indexOf(row);
  }

  bind(wrap) {
    wrap.addEventListener('scroll', () => this.drawBody());
    wrap.addEventListener('click', e => {
      const th = e.target.closest('th');
      if (th) {
        if (!th.dataset.key) return;
        if (e.target.classList.contains('grip') || this.justDragged) return;
        const key = th.dataset.key;
        this.sort = this.sort?.key === key ? { key, dir: -this.sort.dir } : { key, dir: 1 };
        return this.handlers.layoutChanged();
      }
      const row = this.rowOf(e);
      if (!row) return;
      if (e.target.classList.contains('mark')) {
        // The checkbox of a selected row applies to the whole selection.
        const ids = this.selected.has(row.file.id) ? [...this.selected] : [row.file.id];
        this.setMarked(ids, e.target.checked);
        return this.handlers.changed();
      }
      if (e.target.classList.contains('disclose')) row.group.open = !row.group.open;
      else this.select(e, row);
      this.handlers.changed();
    });
    wrap.addEventListener('dblclick', e => { const row = this.rowOf(e); if (row && !e.target.closest('.markcol')) this.handlers.open(row.file); });
    wrap.addEventListener('contextmenu', e => {
      e.preventDefault();
      if (e.target.closest('th')) return this.columnMenu(e.clientX, e.clientY);
      const row = this.rowOf(e);
      if (!row) return;
      if (!this.selected.has(row.file.id)) { this.select(e, row); this.handlers.changed(); }
      this.handlers.menu(e.clientX, e.clientY);
    });
  }

  bindHeader() {
    for (const th of this.wrap.querySelectorAll('th[data-key]')) {
      const key = th.dataset.key;
      th.addEventListener('pointerdown', e => {
        if (e.button !== 0 || e.target.classList.contains('grip')) return;
        const startX = e.clientX;
        const up = ev => {
          removeEventListener('pointerup', up);
          if (Math.abs(ev.clientX - startX) < 8) return;
          const target = document.elementFromPoint(ev.clientX, ev.clientY)?.closest('th')?.dataset.key;
          this.justDragged = true;
          setTimeout(() => this.justDragged = false, 50);
          if (target) this.moveColumn(key, target);
        };
        addEventListener('pointerup', up);
      });
      th.querySelector('.grip').addEventListener('pointerdown', e => {
        e.preventDefault();
        const start = e.clientX, width = this.widths[key];
        const move = ev => { this.widths[key] = Math.max(40, width + ev.clientX - start); this.wrap.querySelectorAll('col')[th.cellIndex].style.width = this.widths[key] + 'px'; this.fit(); };
        const up = () => { removeEventListener('pointermove', move); removeEventListener('pointerup', up); this.handlers.layoutChanged(); };
        addEventListener('pointermove', move);
        addEventListener('pointerup', up);
      });
    }
  }

  moveColumn(from, to) {
    const a = this.columns.findIndex(c => c[0] === from), b = this.columns.findIndex(c => c[0] === to);
    if (a < 0 || b < 0 || a === b) return;
    this.columns.splice(b, 0, this.columns.splice(a, 1)[0]);
    this.handlers.layoutChanged();
  }

  /* The table is exactly as wide as its columns. */
  fit() {
    const table = this.wrap.querySelector('table');
    if (table) table.style.width = this.visible.reduce((sum, c) => sum + this.widths[c[0]], MARK_WIDTH) + 'px';
  }

  columnMenu(x, y) {
    showMenu(x, y, this.columns.map(([key, title]) => ({
      label: `${this.hidden.has(key) ? '　' : '✓'} ${title}`,
      run: () => { this.hidden.has(key) ? this.hidden.delete(key) : this.hidden.add(key); this.handlers.layoutChanged(); },
    })));
  }
}
