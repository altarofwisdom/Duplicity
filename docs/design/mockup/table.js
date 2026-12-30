'use strict';
/* Result table: sort, resize, reorder, show/hide, selection, marking, groups. */

const fmtDuration = s => `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));

/* [key, title, width, kind] */
const C = {
  file: ['file', 'File', 290, 'file'], pairs: ['pairs', 'Pairs', 55, 'num'], folder: ['folder', 'Folder', 160], filename: ['filename', 'Filename', 220],
  content: ['content', '% content', 90, 'score'], tags: ['tags', '% tags', 90, 'score'],
  duration: ['duration', 'Duration', 75, 'num'], size: ['size', 'Size', 80, 'num'], date: ['date', 'Date', 95], bitrate: ['bitrate', 'Bitrate', 75, 'num'],
  artist: ['artist', 'Artist', 120], title: ['title', 'Title', 140], album: ['album', 'Album', 130], format: ['format', 'Format', 70], group: ['group', 'Group', 60],
  samplerate: ['samplerate', 'Sample rate', 95, 'num'], channels: ['channels', 'Channels', 75],
  clipping: ['clipping', 'Clipping', 70, 'num'], absmean: ['absmean', 'Mean(abs.)', 85, 'num'], absmax: ['absmax', 'Max(abs.)', 80, 'num'],
  minstep: ['minstep', 'Step', 80, 'num'], maxfreq: ['maxfreq', 'Max Freq.', 85, 'num'], silence: ['silence', 'Silence', 65, 'num'],
  clicks: ['clicks', 'Clicks', 55, 'num'], spectrogram: ['spectrogram', 'Spectrogram', 112, 'spec'],
};
const cols = keys => keys.split(' ').map(k => C[k]);

/* Warning rules of REQ-ANA-004 */
const FLAGS = {
  samplerate: f => f.samplerate <= 22050, bitrate: f => f.bitrate <= 64, channels: f => f.channels === 'Mono',
  clipping: f => f.clipping >= 100, absmean: f => f.absmean >= .1, minstep: f => f.minstep >= .00004,
  absmax: f => f.absmax <= .25, maxfreq: f => f.maxfreq <= 12000,
};

class Table {
  constructor(name, columns, shown, source, grouped) {
    Object.assign(this, { name, columns: cols(columns), source, grouped, sort: null, selected: new Set(), marked: new Set(), anchor: null, flat: false });
    this.hidden = new Set(this.columns.map(c => c[0]).filter(k => !shown.split(' ').includes(k)));
    this.widths = Object.fromEntries(this.columns.map(c => [c[0], c[2]]));
  }

  /* Visible rows, in display order. */
  rows() {
    const key = this.sort?.key, dir = this.sort?.dir ?? 1;
    const value = f => key === 'file' ? f.filename : f[key] ?? -1;
    const cmp = (a, b) => dir * (value(a) > value(b) ? 1 : value(a) < value(b) ? -1 : 0);
    if (!this.grouped) {
      const list = [...this.source];
      if (key) list.sort(cmp);
      return list.map(file => ({ file }));
    }
    const groups = [...this.source];
    if (key) groups.sort((a, b) => cmp(a.base, b.base));
    const out = [];
    for (const g of groups) {
      out.push({ file: g.base, group: g, base: true });
      if (g.open || this.flat) for (const d of key ? [...g.dups].sort(cmp) : g.dups) out.push({ file: d, group: g });
    }
    return out;
  }

  files() { return this.grouped ? this.source.flatMap(g => [g.base, ...g.dups]) : this.source; }
  selection() { return this.files().filter(f => this.selected.has(f.id)); }
  markedFiles() { return this.files().filter(f => this.marked.has(f.id)); }
  groupOf(file) { return this.grouped ? this.source.find(g => g.base === file || g.dups.includes(file)) : null; }

  remove(files) {
    const gone = new Set(files.map(f => f.id));
    if (!this.grouped) {
      for (let i = this.source.length - 1; i >= 0; i--) if (gone.has(this.source[i].id)) this.source.splice(i, 1);
    } else {
      for (let i = this.source.length - 1; i >= 0; i--) {
        const g = this.source[i];
        const left = [g.base, ...g.dups].filter(f => !gone.has(f.id));
        if (left.length < 2) this.source.splice(i, 1);
        else { g.base = left[0]; g.dups = left.slice(1); }
      }
    }
    for (const id of gone) { this.selected.delete(id); this.marked.delete(id); }
  }

  cell(row, [key, , , kind]) {
    const f = row.file;
    if (kind === 'file') {
      const arrow = row.base ? `<button class="disclose" ${this.flat ? 'disabled' : ''}>${row.group.open || this.flat ? '▾' : '▸'}</button>` : '';
      return `<span class="${this.grouped && !row.base ? 'child' : ''}">${arrow}${esc(f.filename)}</span>`;
    }
    if (key === 'pairs') return row.base ? row.group.dups.length : '';
    if (kind === 'spec') return `<canvas class="mini" width="96" height="18" data-id="${f.id}"></canvas>`;
    const v = f[key];
    if (v === undefined || v === '') return '';
    if (kind === 'score') return `<span class="score"><i style="width:${v}%"></i><b>${v}%</b></span>`;
    const text = key === 'duration' ? fmtDuration(v) : key === 'size' ? `${v} MB` : key === 'bitrate' ? `${v}k` : esc(v);
    return FLAGS[key]?.(f) ? `<span class="warn">${text}</span>` : text;
  }

  render(host, onChange, onMenu, onOpen) {
    const scroll = host.querySelector('.tablewrap');
    const pos = scroll ? [scroll.scrollLeft, scroll.scrollTop] : [0, 0];
    const visible = this.columns.filter(c => !this.hidden.has(c[0]));
    const rows = this.rows();
    const wrap = document.createElement('div');
    wrap.className = 'tablewrap';
    if (!rows.length) {
      wrap.innerHTML = '<p class="empty">No results. Add folders, then press Start.</p>';
    } else {
      wrap.innerHTML = `<table class="grid"><colgroup>${visible.map(c => `<col style="width:${this.widths[c[0]]}px">`).join('')}</colgroup>
        <thead><tr>${visible.map(c => `<th draggable="true" data-key="${c[0]}">${c[1]}${this.sort?.key === c[0] ? (this.sort.dir > 0 ? ' ↑' : ' ↓') : ''}<span class="grip"></span></th>`).join('')}</tr></thead>
        <tbody>${rows.map((r, i) => `<tr data-i="${i}" class="${r.base ? 'base' : ''} ${this.selected.has(r.file.id) ? 'selected' : ''} ${this.marked.has(r.file.id) ? 'marked' : ''}">
          ${visible.map(c => `<td class="${c[3] === 'num' ? 'num' : ''}">${this.cell(r, c)}</td>`).join('')}</tr>`).join('')}</tbody></table>`;
    }
    scroll ? scroll.replaceWith(wrap) : host.prepend(wrap);
    wrap.scrollLeft = pos[0];
    wrap.scrollTop = pos[1];
    this.paintSpectra(wrap, rows);
    this.bind(wrap, rows, onChange, onMenu, onOpen);
  }

  paintSpectra(wrap, rows) {
    const byId = new Map(rows.map(r => [String(r.file.id), r.file]));
    for (const cv of wrap.querySelectorAll('canvas.mini')) {
      const g = cv.getContext('2d');
      g.fillStyle = getComputedStyle(document.body).getPropertyValue('--accent');
      byId.get(cv.dataset.id).spectrogram.forEach((v, i) => g.fillRect(i * 3, 18 - v * 18, 2, v * 18));
    }
  }

  bind(wrap, rows, onChange, onMenu, onOpen) {
    const rowOf = e => { const tr = e.target.closest('tbody tr'); return tr ? rows[+tr.dataset.i] : null; };
    const select = (e, row) => {
      const id = row.file.id;
      if (e.shiftKey && this.anchor !== null) {
        const ids = rows.map(r => r.file.id), a = ids.indexOf(this.anchor), b = ids.indexOf(id);
        this.selected = new Set(ids.slice(Math.min(a, b), Math.max(a, b) + 1));
      } else if (e.metaKey || e.ctrlKey) {
        this.selected.has(id) ? this.selected.delete(id) : this.selected.add(id);
        this.anchor = id;
      } else {
        this.selected = new Set([id]);
        this.anchor = id;
      }
    };
    wrap.addEventListener('click', e => {
      const th = e.target.closest('th');
      if (th && !e.target.classList.contains('grip')) {
        const key = th.dataset.key;
        this.sort = this.sort?.key === key ? { key, dir: -this.sort.dir } : { key, dir: 1 };
        return onChange();
      }
      const row = rowOf(e);
      if (!row) return;
      if (e.target.classList.contains('disclose')) row.group.open = !row.group.open;
      else select(e, row);
      onChange();
    });
    wrap.addEventListener('dblclick', e => { const row = rowOf(e); if (row) onOpen(row.file); });
    wrap.addEventListener('contextmenu', e => {
      e.preventDefault();
      if (e.target.closest('th')) return this.columnMenu(e, onChange);
      const row = rowOf(e);
      if (!row) return;
      if (!this.selected.has(row.file.id)) { this.selected = new Set([row.file.id]); this.anchor = row.file.id; onChange(); }
      onMenu(e.clientX, e.clientY);
    });
    for (const th of wrap.querySelectorAll('th')) {
      const key = th.dataset.key;
      th.addEventListener('dragstart', e => e.dataTransfer.setData('text/plain', key));
      th.addEventListener('dragover', e => e.preventDefault());
      th.addEventListener('drop', e => {
        e.preventDefault();
        const from = this.columns.findIndex(c => c[0] === e.dataTransfer.getData('text/plain'));
        const to = this.columns.findIndex(c => c[0] === key);
        if (from >= 0 && to >= 0) { this.columns.splice(to, 0, this.columns.splice(from, 1)[0]); onChange(); }
      });
      th.querySelector('.grip').addEventListener('pointerdown', e => {
        e.preventDefault();
        const start = e.clientX, width = this.widths[key];
        const move = ev => { this.widths[key] = Math.max(40, width + ev.clientX - start); wrap.querySelectorAll('col')[th.cellIndex].style.width = this.widths[key] + 'px'; };
        const up = () => { removeEventListener('pointermove', move); removeEventListener('pointerup', up); };
        addEventListener('pointermove', move);
        addEventListener('pointerup', up);
      });
    }
  }

  columnMenu(e, onChange) {
    showMenu(e.clientX, e.clientY, this.columns.map(([key, title]) => ({
      label: `${this.hidden.has(key) ? '　' : '✓'} ${title}`,
      run: () => { this.hidden.has(key) ? this.hidden.delete(key) : this.hidden.add(key); onChange(); },
    })));
  }
}
