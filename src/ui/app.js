let state = null;
let activeTab = 'overview';
let lastRenderedKey = '';
let browseMode = localStorage.getItem('diskdive_browse_mode') || 'ring';
let searchQuery = '';
let appQuery = '';
let appFilter = 'all';
let appSort = localStorage.getItem('diskdive_app_sort') || 'size';
let cleanupFilter = 'all';
let cleanupExpanded = new Set([0, 1]);
let fileSort = localStorage.getItem('diskdive_file_sort') || 'size';
let fileSortAsc = localStorage.getItem('diskdive_file_sort_asc') === '1';
let showHidden = localStorage.getItem('diskdive_show_hidden') !== '0';
let filterCat = -1;
let hoveredId = -1;
let confirmedQueueVersion = 0;
let scanStartMs = 0;
let dupScanStartMs = 0;
let toastTimer = null;

const savedTheme = localStorage.getItem('diskdive_theme') || 'dark';
document.documentElement.setAttribute('data-theme', savedTheme);

function updateThemeIcon() {
  const btn = document.getElementById('theme-btn');
  if (!btn) return;
  const isDark = document.documentElement.getAttribute('data-theme') === 'dark';
  btn.innerHTML = isDark
    ? '<svg viewBox="0 0 24 24" width="15" height="15" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="4"/><path d="M12 2v2M12 20v2M4.93 4.93l1.41 1.41M17.66 17.66l1.41 1.41M2 12h2M20 12h2M6.34 17.66l-1.41 1.41M19.07 4.93l-1.41 1.41"/></svg>'
    : '<svg viewBox="0 0 24 24" width="15" height="15" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round"><path d="M21 12.79A9 9 0 1 1 11.21 3 7 7 0 0 0 21 12.79z"/></svg>';
}
function toggleTheme() {
  const next = document.documentElement.getAttribute('data-theme') === 'dark' ? 'light' : 'dark';
  document.documentElement.setAttribute('data-theme', next);
  localStorage.setItem('diskdive_theme', next);
  updateThemeIcon();
}
updateThemeIcon();

let fetchInFlight = false;
let fetchPending = false;
async function fetchState() {
  if (fetchInFlight) {
    fetchPending = true;
    return;
  }
  fetchInFlight = true;
  try {
    do {
      fetchPending = false;
      const r = await fetch('/api/state', { headers: { 'X-DiskDive-Token': TOKEN } });
      if (!r.ok) break;
      state = await r.json();
      if (state.scanning && !scanStartMs) scanStartMs = Date.now();
      else if (!state.scanning) scanStartMs = 0;
      if (state.duplicates && state.duplicates.scanning && !dupScanStartMs) dupScanStartMs = Date.now();
      else if (!state.duplicates || !state.duplicates.scanning) dupScanStartMs = 0;
      renderAll();
    } while (fetchPending);
  } catch (_) {
  } finally {
    fetchInFlight = false;
  }
}
async function doAction(action, arg1 = '', arg2 = 0) {
  try {
    const r = await fetch('/api/action', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json', 'X-DiskDive-Token': TOKEN },
      body: JSON.stringify({ action, arg1, arg2 })
    });
    const res = r.ok ? await r.json() : { ok: false, error: 'Request failed' };
    if (res && res.ok === false && res.error) showToast(res.error);
    await fetchState();
    return res;
  } catch (_) {
    showToast('Action failed. Please try again.');
    return { ok: false };
  }
}

function showToast(msg) {
  document.getElementById('toast-msg').textContent = msg;
  document.getElementById('toast').classList.add('visible');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(hideToast, 7000);
}
function hideToast() { document.getElementById('toast').classList.remove('visible'); }

function openConfirmModal() {
  if (!state || !state.queue.count) return;
  confirmedQueueVersion = state.queue.version || 0;
  document.getElementById('confirm-title').textContent =
    `Move ${state.queue.count} item${state.queue.count===1?'':'s'} (${fmtBytes(state.queue.total_size)}) to Trash?`;
  document.getElementById('confirm-backdrop').classList.add('open');
}
function setBrowseMode(mode) {
  browseMode = mode;
  localStorage.setItem('diskdive_browse_mode', mode);
  renderMain();
}
function toggleShowHidden() {
  showHidden = !showHidden;
  localStorage.setItem('diskdive_show_hidden', showHidden ? '1' : '0');
  renderMain();
}
function refocusSearch(id, value, isApp) {
  const inp = document.getElementById(id);
  const pos = inp ? inp.selectionStart : value.length;
  if (isApp) appQuery = value;
  else searchQuery = value;
  renderMain();
  const next = document.getElementById(id);
  if (next) {
    next.focus();
    try { next.setSelectionRange(pos, pos); } catch (_) {}
  }
}
function openShortcutsModal() {
  document.getElementById('shortcuts-backdrop').classList.add('open');
}
function openReviewModal() {
  if (!state) return;
  if (!state.queue.count) { closeModals(); return; }
  const shownNote = state.queue.count > state.queue.items.length
    ? ` (showing first ${state.queue.items.length})` : '';
  document.getElementById('review-sub').textContent =
    `${state.queue.count} item${state.queue.count===1?'':'s'}${shownNote} · ${fmtBytes(state.queue.total_size)} ready for Trash`;
  const listEl = document.getElementById('review-list');
  listEl.innerHTML = '';
  state.queue.items.forEach(it => {
    const row = document.createElement('div');
    row.className = 'dup-copy';
    const info = document.createElement('div');
    info.style.cssText = 'flex:1;min-width:0';
    const nm = document.createElement('div');
    nm.style.cssText = 'font-size:12.5px;font-weight:600;overflow:hidden;text-overflow:ellipsis;white-space:nowrap';
    nm.textContent = it.name;
    const p = document.createElement('div');
    p.className = 'dup-path';
    p.textContent = shortPath(it.path);
    info.appendChild(nm);
    info.appendChild(p);
    const sz = document.createElement('span');
    sz.className = 'num';
    sz.style.cssText = 'font-size:12.5px;font-weight:600;color:var(--text)';
    sz.textContent = fmtBytes(it.size);
    const btn = document.createElement('button');
    btn.className = 'btn btn-sm btn-ghost btn-remove-item';
    btn.textContent = 'Remove';
    btn.addEventListener('click', () => {
      btn.disabled = true;
      doAction('unstage_path', it.path).then(openReviewModal);
    });
    row.appendChild(info);
    row.appendChild(sz);
    row.appendChild(btn);
    listEl.appendChild(row);
  });
  document.getElementById('review-backdrop').classList.add('open');
}
function closeCtxMenu() {
  const m = document.getElementById('ctx-menu');
  if (m) m.classList.remove('open');
}
function openFileCtxMenu(e, id) {
  e.preventDefault();
  e.stopPropagation();
  if (!state || !state.children) return;
  const ch = state.children.find(c => c.id === id);
  const m = document.getElementById('ctx-menu');
  if (!ch || !m) return;
  m.innerHTML = '';

  const addTitle = (txt) => {
    const el = document.createElement('div');
    el.className = 'ctx-title';
    el.textContent = txt;
    m.appendChild(el);
  };
  const addSep = () => {
    const el = document.createElement('div');
    el.className = 'ctx-sep';
    m.appendChild(el);
  };
  const addItem = (label, onClick, opts = {}) => {
    const btn = document.createElement('button');
    btn.className = 'ctx-item' + (opts.danger ? ' danger' : '');
    btn.textContent = label;
    if (opts.disabled) btn.disabled = true;
    else btn.addEventListener('click', () => { closeCtxMenu(); onClick(); });
    m.appendChild(btn);
  };

  addTitle(ch.name);
  if (ch.is_dir) addItem('Open Folder', () => { hoveredId = -1; doAction('navigate', '', ch.id); });
  addItem('Reveal in File Manager', () => doAction('reveal_node', '', ch.id));
  addSep();
  addItem('Copy Name', () => copyPath(ch.name));
  addItem('Copy Full Path', () => copyPath(ch.path));
  addSep();
  if (ch.protected) addItem('Protected Path', () => {}, { disabled: true });
  else addItem(ch.staged ? 'Remove from Trash' : 'Move to Trash', () => doAction('stage_node', 'Files', ch.id), { danger: !ch.staged });

  m.classList.add('open');
  const mw = 220, mh = 210;
  const x = Math.min(window.innerWidth - mw - 10, Math.max(8, e.clientX));
  const y = Math.min(window.innerHeight - mh - 10, Math.max(8, e.clientY));
  m.style.left = x + 'px';
  m.style.top = y + 'px';
}
function closeModals() {
  closeCtxMenu();
  document.getElementById('confirm-backdrop').classList.remove('open');
  document.getElementById('review-backdrop').classList.remove('open');
  const sb = document.getElementById('shortcuts-backdrop');
  if (sb) sb.classList.remove('open');
}
function fmtElapsed(ms) {
  const sec = Math.max(0, Math.floor(ms / 1000));
  const h = Math.floor(sec / 3600);
  const m = Math.floor((sec % 3600) / 60);
  const s = sec % 60;
  if (h > 0) return `${h}h ${String(m).padStart(2, '0')}m`;
  return `${m}:${String(s).padStart(2, '0')}`;
}
function fmtDupTiming(d) {
  const elapsedMs = dupScanStartMs ? (Date.now() - dupScanStartMs) : 0;
  const elapsed = fmtElapsed(elapsedMs);
  if (d.done >= 5 && d.total > d.done && elapsedMs >= 2000) {
    const rate = d.done / (elapsedMs / 1000);
    const remSec = Math.round((d.total - d.done) / rate);
    return `${elapsed} elapsed · ~${fmtElapsed(remSec * 1000)} left`;
  }
  return `${elapsed} elapsed`;
}
function copyPath(path) {
  if (!path) return;
  if (navigator.clipboard && navigator.clipboard.writeText) {
    navigator.clipboard.writeText(path).then(() => showToast('Path copied to clipboard'));
  } else {
    showToast(shortPath(path));
  }
}

document.addEventListener('keydown', e => {
  const inInput = e.target && (e.target.tagName === 'INPUT' || e.target.tagName === 'TEXTAREA');
  if (e.key === 'Escape') {
    const cm = document.getElementById('ctx-menu');
    if (cm && cm.classList.contains('open')) { closeCtxMenu(); return; }
    if (document.querySelector('.backdrop.open')) { closeModals(); return; }
    if (searchQuery || filterCat >= 0 || appQuery) {
      searchQuery = ''; appQuery = ''; filterCat = -1; renderMain(); return;
    }
    if (inInput) { e.target.blur(); return; }
    return;
  }
  if ((e.ctrlKey || e.metaKey) && (e.key === 'f' || e.key === 'F' || e.key === 'k' || e.key === 'K')) {
    const sb = document.getElementById('search-box') || document.getElementById('app-search-box');
    if (sb) { e.preventDefault(); sb.focus(); sb.select(); }
    return;
  }
  if ((e.ctrlKey || e.metaKey) && (e.key === 'r' || e.key === 'R')) {
    e.preventDefault();
    if (state && state.has_tree) doAction('rescan');
    return;
  }
  if ((e.ctrlKey || e.metaKey) && (e.key === 'd' || e.key === 'D')) {
    e.preventDefault();
    toggleTheme();
    return;
  }
  if (inInput) return;
  if (e.key === '/' ) {
    const sb = document.getElementById('search-box') || document.getElementById('app-search-box');
    if (sb) { e.preventDefault(); sb.focus(); }
    return;
  }
  if (e.key === 'Backspace' && activeTab === 'browse' && state && state.current_folder && state.current_folder.parent_id >= 0) {
    e.preventDefault();
    hoveredId = -1;
    doAction('nav_back');
    return;
  }
  if (e.key === '?') {
    e.preventDefault();
    openShortcutsModal();
    return;
  }
  if ((e.key === 'h' || e.key === 'H') && activeTab === 'browse') {
    toggleShowHidden();
    return;
  }
  if ((e.key === 'm' || e.key === 'M') && activeTab === 'browse') {
    setBrowseMode(browseMode === 'ring' ? 'map' : 'ring');
    return;
  }
  const tabMap = { '1': 'overview', '2': 'browse', '3': 'cleanup', '4': 'duplicates', '5': 'apps' };
  if (tabMap[e.key]) {
    switchTab(tabMap[e.key]);
  }
});
// Prevent webpage text selection, drag, and default context menu outside inputs.
document.addEventListener('contextmenu', e => { if (e.target.tagName !== 'INPUT') e.preventDefault(); });
document.addEventListener('dragstart', e => e.preventDefault());
document.addEventListener('selectstart', e => { if (e.target.tagName !== 'INPUT') e.preventDefault(); });
document.addEventListener('mousedown', e => {
  if (!e.target.closest('#ctx-menu')) closeCtxMenu();
  const active = document.activeElement;
  if (active && (active.tagName === 'INPUT' || active.tagName === 'TEXTAREA') && e.target !== active) {
    active.blur();
  }
});
document.addEventListener('click', e => {
  const copyBtn = e.target.closest('[data-copy-path]');
  if (copyBtn) {
    e.stopPropagation();
    copyPath(copyBtn.dataset.copyPath);
    return;
  }
  const revBtn = e.target.closest('[data-reveal-path]');
  if (revBtn) {
    e.stopPropagation();
    doAction('reveal_path', revBtn.dataset.revealPath);
  }
});

async function commitTrash() {
  const expectedVer = confirmedQueueVersion;
  closeModals();
  const res = await doAction('commit_trash', '', expectedVer);
  if (res.stale) return;
  if (res.trashed_count > 0 && res.failed_count > 0) {
    showToast(`Freed ${fmtBytes(res.freed_bytes)} (${res.trashed_count} moved to Trash); ${res.failed_count} failed. Check permissions.`);
  } else if (res.trashed_count > 0) {
    showToast(`Freed ${fmtBytes(res.freed_bytes)} · ${res.trashed_count} item${res.trashed_count===1?'':'s'} moved safely to Trash`);
  } else if (res.failed_count > 0) {
    showToast(`Could not move ${res.failed_count} item(s). Check permissions.`);
  }
}

document.querySelectorAll('.nav-item').forEach(btn => {
  btn.addEventListener('click', () => {
    activeTab = btn.dataset.tab;
    hoveredId = -1;
    document.querySelectorAll('.nav-item').forEach(b => b.classList.toggle('active', b === btn));
    if (activeTab === 'apps' && state && !state.apps.loaded && !state.apps.loading) doAction('apps_load');
    else renderMain();
  });
});

function switchTab(tab) {
  activeTab = tab;
  hoveredId = -1;
  document.querySelectorAll('.nav-item').forEach(b => b.classList.toggle('active', b.dataset.tab === tab));
  renderMain();
}
function scanLocation(path) {
  if (!path) return;
  filterCat = -1; searchQuery = ''; hoveredId = -1;
  switchTab('overview');
  doAction('scan', path);
}
function jumpCategory(catId) { filterCat = catId; switchTab('browse'); }

function renderSidebar() {
  if (!state) return;
  const v = state.volume;
  const pct = v.total > 0 ? Math.min(100, Math.round((v.used / v.total) * 100)) : 0;
  document.getElementById('vol-name').textContent = v.name || 'System Volume';
  document.getElementById('vol-pct').textContent = pct + '%';
  const arc = document.getElementById('vol-arc');
  if (arc) {
    const circ = 2 * Math.PI * 15.5;
    arc.setAttribute('stroke-dasharray', circ.toFixed(1));
    arc.setAttribute('stroke-dashoffset', (circ * (1 - pct / 100)).toFixed(1));
    arc.setAttribute('stroke', pct > 88 ? 'var(--danger-solid)' : 'var(--accent)');
  }
  document.getElementById('vol-sub').textContent = `${fmtBytes(v.free)} free of ${fmtBytes(v.total)}`;

  const badge = document.getElementById('nav-safe-badge');
  if (state.has_tree && state.quick_wins && state.quick_wins.safe_total > 0) {
    badge.style.display = ''; badge.textContent = fmtBytes(state.quick_wins.safe_total);
  } else badge.style.display = 'none';

  document.getElementById('loc-list').innerHTML = (state.locations || []).map(l => {
    const isAct = state.has_tree && state.root && state.root.path === l.path;
    return `
      <button class="loc-item ${isAct ? 'active' : ''}" data-path="${esc(l.path)}" onclick="scanLocation(this.dataset.path)">
        <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round">
          ${l.kind==='home' ? '<path d="M3 10.5L12 3l9 7.5V20a1.5 1.5 0 0 1-1.5 1.5H15v-6.5h-6v6.5H4.5A1.5 1.5 0 0 1 3 20z"/>' :
            l.kind==='downloads' ? '<path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/><polyline points="7.5 10 12 14.5 16.5 10"/><line x1="12" y1="14.5" x2="12" y2="3"/>' :
            '<rect x="2" y="5" width="20" height="14" rx="2.5"/><line x1="2" y1="14" x2="22" y2="14"/><circle cx="6" cy="16.8" r="0.9" fill="currentColor" stroke="none"/>'}
        </svg>
        <span>${esc(l.name)}</span>
      </button>
    `;
  }).join('');

  const tb = document.getElementById('trash-bar');
  if (state.queue && state.queue.count > 0) {
    document.getElementById('tb-title').textContent = `${state.queue.count} item${state.queue.count===1?'':'s'} · ${fmtBytes(state.queue.total_size)}`;
    tb.classList.add('visible');
  } else tb.classList.remove('visible');
}

function setHover(id) {
  if (hoveredId === id) return;
  hoveredId = id;
  document.querySelectorAll('.sunburst-svg').forEach(s => s.classList.toggle('has-hover', id >= 0));
  document.querySelectorAll('.arc-slice').forEach(el => el.classList.toggle('hovered', Number(el.dataset.id) === id));
  document.querySelectorAll('.file-row[data-id], .finder-tile[data-id]').forEach(el => el.classList.toggle('linked', Number(el.dataset.id) === id));
  document.querySelectorAll('.files-bar, .treemap-wrap').forEach(b => b.classList.toggle('has-hover', id >= 0));
  document.querySelectorAll('.files-bar-seg[data-id], .files-legend-item[data-id]').forEach(el => el.classList.toggle('hovered', Number(el.dataset.id) === id));
  document.querySelectorAll('.tm-cell[data-id]').forEach(el => el.classList.toggle('hovered', Number(el.dataset.id) === id));
  const readout = document.getElementById('files-readout');
  if (readout && state && state.children) {
    const ch = state.children.find(c => c.id === id);
    if (ch) {
      const tot = Math.max(1, state.current_folder ? state.current_folder.size : 1);
      const pct = (ch.size / tot) * 100;
      readout.innerHTML = `<strong>${esc(ch.name)}</strong> · <span class="num">${fmtBytes(ch.size)} (${pct < 0.1 ? '<0.1' : pct.toFixed(1)}%)</span>`;
    } else {
      const isHid = (state.breadcrumbs || []).some(b => b.name && b.name.startsWith('.'));
      readout.textContent = isHid
        ? 'System / app folder - only move items you recognize to Trash'
        : 'Click a folder to open · Right-click any item for options';
    }
  }
  if (state && state.sunburst) {
    const hub = findNode(state.sunburst, id) || state.sunburst;
    const isHov = id >= 0 && hub.id !== state.sunburst.id;
    const total = state.sunburst.size > 0 ? state.sunburst.size : 1;
    const pct = Math.min(100, (hub.size / total) * 100);
    const canBack = state.current_folder && state.current_folder.parent_id >= 0 && activeTab === 'browse';
    const hn = document.getElementById('hub-name'), hs = document.getElementById('hub-size'), hb = document.getElementById('hub-sub');
    if (hn) hn.textContent = truncHub(hub.name, 16);
    if (hs) { hs.textContent = fmtBytes(hub.size); hs.setAttribute('fill', isHov ? 'var(--accent-text)' : 'var(--text)'); }
    if (hb) hb.textContent = isHov ? `${pct < 0.1 ? '<0.1' : pct.toFixed(1)}% of folder` : (canBack ? '↑ Click for Back' : `${state.root.node_count.toLocaleString()} items`);
  }
}

function onSliceClick(id, isDir) {
  if (!isDir) return;
  hoveredId = -1;
  doAction('navigate', '', id).then(() => { if (activeTab === 'overview') switchTab('browse'); });
}

function renderTreemap(children, colorMap = {}, totalFolderSize = 0) {
  const sorted = children.filter(c => c.size > 0).slice().sort((a, b) => b.size - a.size);
  if (!sorted.length) {
    return '<div style="display:grid;place-items:center;height:100%;color:var(--text-3)">No items to map.</div>';
  }
  const MAX_CELLS = 16;
  const shown = sorted.slice(0, MAX_CELLS);
  const rest = sorted.slice(MAX_CELLS);
  const restSz = rest.reduce((s, c) => s + c.size, 0);
  const cells = shown.map(c => ({
    id: c.id,
    name: c.name,
    size: c.size,
    items: c.items || 0,
    is_dir: c.is_dir,
    color: colorMap[c.id] || '#32323a',
    is_other: false,
  }));
  if (restSz > 0) {
    cells.push({
      id: -2,
      name: `${rest.length} smaller items`,
      size: restSz,
      items: rest.length,
      is_dir: false,
      color: '#25252b',
      is_other: true,
    });
  }

  const totalVal = cells.reduce((s, c) => s + c.size, 0) || 1;
  const denom = Math.max(totalFolderSize || 0, totalVal);

  const rects = [];
  function layoutRow(row, x, y, w, h, horizontal) {
    const rowSum = row.reduce((s, c) => s + c.size, 0) || 1;
    let pos = 0;
    for (const c of row) {
      const frac = c.size / rowSum;
      if (horizontal) {
        const cw = w * frac;
        rects.push({ c, x: x + pos, y, w: cw, h });
        pos += cw;
      } else {
        const ch = h * frac;
        rects.push({ c, x, y: y + pos, w, h: ch });
        pos += ch;
      }
    }
  }
  function worstRatio(row, side, remArea, remSum) {
    const rowSum = row.reduce((s, c) => s + c.size, 0);
    const sArea = (rowSum / remSum) * remArea;
    if (sArea <= 0 || side <= 0) return Infinity;
    const thick = sArea / side;
    let worst = 0;
    for (const c of row) {
      const cArea = (c.size / remSum) * remArea;
      const len = cArea / thick;
      const r = Math.max(len / thick, thick / len);
      if (r > worst) worst = r;
    }
    return worst;
  }

  let idx = 0, x = 0, y = 0, w = 100, h = 100, remSum = totalVal;
  while (idx < cells.length) {
    const remArea = w * h;
    const horizontal = w < h;
    const side = horizontal ? w : h;
    const row = [cells[idx++]];
    while (idx < cells.length) {
      const cand = row.concat([cells[idx]]);
      if (worstRatio(cand, side, remArea, remSum) <= worstRatio(row, side, remArea, remSum)) {
        row.push(cells[idx++]);
      } else {
        break;
      }
    }
    const rowSum = row.reduce((s, c) => s + c.size, 0);
    const frac = rowSum / remSum;
    if (horizontal) {
      const rh = h * frac;
      layoutRow(row, x, y, w, rh, true);
      y += rh; h -= rh;
    } else {
      const rw = w * frac;
      layoutRow(row, x, y, rw, h, false);
      x += rw; w -= rw;
    }
    remSum -= rowSum;
  }

  return `<div class="treemap-wrap ${hoveredId>=0?'has-hover':''}">${rects.map(({ c, x: rx, y: ry, w: rw, h: rh }) => {
    const pct = (c.size / denom) * 100;
    const pctTxt = pct < 0.1 ? '<0.1%' : (pct >= 10 ? pct.toFixed(0) : pct.toFixed(1)) + '%';
    const isHero = rw >= 24 && rh >= 28;
    const isMed = !isHero && rw >= 11 && rh >= 12;
    const isTiny = !isHero && !isMed && rw >= 6 && rh >= 7;
    return `<div class="tm-cell ${c.is_other?'other':''} ${hoveredId===c.id?'hovered':''}" data-id="${c.id}"
      style="left:${rx.toFixed(3)}%;top:${ry.toFixed(3)}%;width:${rw.toFixed(3)}%;height:${rh.toFixed(3)}%;background:${c.color}"
      title="${esc(c.name)} · ${fmtBytes(c.size)} (${pctTxt})"
      ${c.is_other ? '' : `onmouseenter="setHover(${c.id})" onmouseleave="setHover(-1)" onclick="onSliceClick(${c.id},${c.is_dir})"`}>
      ${isHero ? `
        <div class="tm-hero-title">${esc(c.name)}</div>
        <div class="tm-hero-size num">${fmtBytes(c.size)} <span>· ${pctTxt}</span></div>
        ${c.items > 0 ? `<div class="tm-hero-meta num">${c.items.toLocaleString()} items</div>` : ''}
      ` : isMed ? `
        <div class="tm-title">${esc(c.name)}</div>
        <div class="tm-size num">${fmtBytes(c.size)} · ${pctTxt}</div>
      ` : isTiny ? `
        <div class="tm-title" style="font-size:10.5px">${esc(c.name)}</div>
      ` : ''}
    </div>`;
  }).join('')}</div>`;
}

function shouldAnimate() {
  const key = state && state.scanning ? 'scanning' : (!state || !state.has_tree ? 'empty' : activeTab);
  return key !== lastRenderedKey;
}

function renderAll() { renderSidebar(); renderMain(); }

let polling = false;
setInterval(async () => {
  if (!state || polling) return;
  if (state.scanning || (state.duplicates && state.duplicates.scanning) || (state.apps && state.apps.loading)) {
    polling = true;
    try { await fetchState(); } finally { polling = false; }
  }
}, 450);

fetchState();
