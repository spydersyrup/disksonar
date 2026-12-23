function buildRingSVG(node, maxPx = 380) {
  if (!node) return '';
  const cx = 250, cy = 250, rHub = 96, ringW = 70;
  const totalSize = node.size > 0 ? node.size : 1;
  const slices = [];

  const RING_PALETTE = ['#3B82F6','#10B981','#F59E0B','#8B5CF6','#EC4899','#0EA5E9','#64748B'];
  const colorForIdx = (ch, idx) => RING_PALETTE[idx % RING_PALETTE.length];

  if (node.children && node.children.length) {
    const childSum = node.children.reduce((s, c) => s + (c.size > 0 ? c.size : 0), 0);
    const psize = Math.max(totalSize, childSum, 1);
    let cur = -Math.PI / 2, accounted = 0, sidx = 0;
    const rIn = rHub + 10, rOut = rIn + ringW;
    for (const ch of node.children) {
      if (ch.size <= 0) continue;
      const frac = ch.size / psize;
      if (sidx >= 7 || frac < 0.015) break;
      const span = frac * Math.PI * 2;
      const col = colorForIdx(ch, sidx++);
      const dim = (filterCat >= 0 && ch.cat !== filterCat);
      slices.push(`
        <g class="arc-slice ${hoveredId===ch.id?'hovered':''} ${dim?'dimmed':''}" data-id="${ch.id}"
           onmouseenter="setHover(${ch.id})" onmouseleave="setHover(-1)" onclick="onSliceClick(${ch.id},${ch.is_dir})">
          <path d="${arcPath(cx, cy, rIn, rOut, cur, cur + span)}" fill="${col}" stroke="var(--ring-gap)" stroke-width="2.5"/>
        </g>
      `);
      cur += span; accounted += ch.size;
    }
    const remSpan = (Math.PI * 1.5) - cur;
    if (psize - accounted > 0 && remSpan >= 0.012) {
      slices.push(`<g class="arc-slice" style="pointer-events:none"><path d="${arcPath(cx, cy, rIn, rOut, cur, Math.PI * 1.5)}" fill="var(--track)" stroke="var(--ring-gap)" stroke-width="2.5"/></g>`);
    }
  }

  const hub = findNode(node, hoveredId) || node;
  const isHov = hoveredId >= 0 && hub.id !== node.id;
  const pct = Math.min(100, (hub.size / totalSize) * 100);
  const canBack = state.current_folder && state.current_folder.parent_id >= 0 && activeTab === 'browse';
  const hubSub = isHov ? `${pct < 0.1 ? '<0.1' : pct.toFixed(1)}% of folder`
    : (canBack ? '↑ Click for Back' : `${state.root ? state.root.node_count.toLocaleString() : ''} items`);

  return `
    <svg class="sunburst-svg ${hoveredId>=0?'has-hover':''}" viewBox="0 0 500 500" style="max-width:${maxPx}px;max-height:${maxPx}px">
      ${slices.join('')}
      <g class="hub-circle" ${canBack ? 'onclick="doAction(\'nav_back\')"' : ''}>
        <circle cx="${cx}" cy="${cy}" r="${rHub}" fill="var(--bg)"/>
        <text id="hub-name" x="${cx}" y="${cy - 15}" text-anchor="middle" fill="var(--text)" font-size="13" font-weight="600">${esc(truncHub(hub.name, 16))}</text>
        <text id="hub-size" x="${cx}" y="${cy + 10}" text-anchor="middle" fill="${isHov?'var(--accent-text)':'var(--text)'}" font-size="20" font-weight="700" class="num">${fmtBytes(hub.size)}</text>
        <text id="hub-sub" x="${cx}" y="${cy + 30}" text-anchor="middle" fill="var(--text-3)" font-size="11">${esc(hubSub)}</text>
      </g>
    </svg>
  `;
}

function renderOverview() {
  const v = state.volume;
  const free = fmtParts(v.free);
  const cats = [...(state.categories || [])].sort((a, b) => b.size - a.size);
  const rootSz = state.root.size > 0 ? state.root.size : 1;
  const qw = state.quick_wins || { safe_total: 0, groups: [] };
  const topChildren = (state.children || []).slice(0, 6);
  const topMax = topChildren[0] ? Math.max(1, topChildren[0].size) : 1;
  const RING_PALETTE = ['#3B82F6','#10B981','#F59E0B','#8B5CF6','#EC4899','#0EA5E9','#64748B'];
  const ovColorMap = {};
  (state.sunburst && state.sunburst.children ? state.sunburst.children : []).filter(c => c.size > 0).forEach((c, i) => {
    if (i < 7 && (c.size / rootSz) >= 0.015) ovColorMap[c.id] = RING_PALETTE[i % RING_PALETTE.length];
  });

  return `
    <div class="scroll-view ${shouldAnimate()?'view-enter':''}">
      <div class="page-max">
        <div class="panel ov-band">
          <div class="ov-band-top">
            <div>
              <div class="ov-path">${esc(v.name)} / ${esc(state.root.name)}</div>
              <div class="ov-hero-num num">${free.val}<span>${free.unit} free</span></div>
              <div class="ov-hero-sub num">of ${fmtBytes(v.total)} total · Scanned ${fmtBytes(state.root.size)} across ${state.root.node_count.toLocaleString()} items</div>
            </div>
            <div class="ov-actions">
              <button class="btn" onclick="doAction('rescan')">Rescan</button>
              <button class="btn btn-primary" onclick="switchTab('browse')">Browse Files</button>
            </div>
          </div>

          <div class="dist-bar">
            ${cats.map(c => `<div class="dist-seg" style="width:${Math.max(1.2,(c.size/rootSz)*100)}%;background:${CAT_COLORS[c.id]}" title="${esc(c.name)}: ${fmtBytes(c.size)}" onclick="jumpCategory(${c.id})"></div>`).join('')}
          </div>

          <div class="cat-grid">
            ${cats.map(c => `
              <button class="cat-item" onclick="jumpCategory(${c.id})">
                <span class="cat-dot" style="background:${CAT_COLORS[c.id]}"></span>
                <span>${esc(c.name)}</span>
                <span class="cat-item-val num">${fmtBytes(c.size)}</span>
              </button>
            `).join('')}
          </div>
        </div>

        <div class="ov-split">
          <div class="panel ring-panel">
            ${buildRingSVG(state.sunburst, 370)}
            <div class="ring-caption" id="viz-hint">Hover a slice or row · Click folder to open</div>
          </div>

          <div class="ov-right-col">
            <div class="panel reclaim-panel">
              <div class="reclaim-top">
                <div>
                  <div class="reclaim-val num">${qw.safe_total > 0 ? fmtBytes(qw.safe_total) : 'All clear'}</div>
                  <div class="reclaim-sub">${qw.safe_total > 0 ? 'Safe caches & build outputs ready to remove' : 'No temporary clutter found in this folder'}</div>
                </div>
                ${qw.safe_total > 0 ? `<button class="btn btn-primary" onclick="doAction('stage_safe')">Select Safe</button>` : `<button class="btn" onclick="switchTab('cleanup')">Open Cleanup</button>`}
              </div>
              ${qw.groups.length > 0 ? `
                <div class="reclaim-list">
                  ${qw.groups.slice(0, 3).map(g => `
                    <div class="reclaim-row" onclick="switchTab('cleanup')">
                      <span style="font-weight:550">${esc(g.title)} <span style="color:var(--text-3);font-weight:450">(${g.item_count})</span></span>
                      <span class="num" style="font-weight:600;color:var(--text-2)">${fmtBytes(g.total_size)}</span>
                    </div>
                  `).join('')}
                </div>
              ` : ''}
            </div>

            <div class="panel largest-panel">
              <div class="panel-head">
                <div class="panel-title">Largest in ${esc(state.root.name)}</div>
                <button class="link-btn" onclick="switchTab('browse')">View all</button>
              </div>
              ${topChildren.map(ch => {
                const col = ovColorMap[ch.id] || 'var(--text-3)';
                const pct = (ch.size / rootSz) * 100;
                return `
                  <div class="file-row ${hoveredId===ch.id?'linked':''}" data-id="${ch.id}"
                       onmouseenter="setHover(${ch.id})" onmouseleave="setHover(-1)"
                       onclick="${ch.is_dir ? `hoveredId=-1;doAction('navigate','',${ch.id}).then(()=>switchTab('browse'))` : `switchTab('browse')`}">
                    <div class="ico-dot" style="color:${col}">${catIcon(ch.is_dir, ch.cat)}</div>
                    <div class="file-info">
                      <div class="file-name">${esc(ch.name)}</div>
                      <div class="file-meta">${ch.is_dir ? `${ch.items.toLocaleString()} items` : esc(ch.cat_name)} · ${pct < 0.1 ? '<0.1' : pct.toFixed(1)}%</div>
                    </div>
                    <div class="file-bar"><div class="file-bar-fill" style="width:${Math.max(4,(ch.size/topMax)*100)}%;background:${col}"></div></div>
                    <div class="file-size num">${fmtBytes(ch.size)}</div>
                  </div>
                `;
              }).join('')}
            </div>
          </div>
        </div>
      </div>
    </div>
  `;
}

function toggleFileSort(col) {
  if (fileSort === col) fileSortAsc = !fileSortAsc;
  else { fileSort = col; fileSortAsc = (col === 'name'); }
  localStorage.setItem('diskdive_file_sort', fileSort);
  localStorage.setItem('diskdive_file_sort_asc', fileSortAsc ? '1' : '0');
  renderMain();
}

function renderBrowse() {
  const cf = state.current_folder || { id: 0, name: '', size: 0, parent_id: -1 };
  const q = searchQuery.trim().toLowerCase();
  const list = (state.children || []).filter(ch => {
    if (!showHidden && ch.name.startsWith('.')) return false;
    if (filterCat >= 0 && ch.cat !== filterCat) return false;
    if (q && !ch.name.toLowerCase().includes(q)) return false;
    return true;
  }).sort((a, b) => {
    const cmp = fileSort === 'name'
      ? a.name.localeCompare(b.name)
      : fileSort === 'items'
        ? ((a.is_dir ? a.items : 1) - (b.is_dir ? b.items : 1))
        : (a.size - b.size);
    return fileSortAsc ? cmp : -cmp;
  });

  const BAR_PALETTE = ['#3B82F6','#10B981','#F59E0B','#8B5CF6','#EC4899','#0EA5E9'];
  const totalSz = Math.max(1, cf.size || list.reduce((s, c) => s + (c.size || 0), 0));
  const sortedKids = (state.children || []).filter(c => c.size > 0).slice().sort((a, b) => b.size - a.size);
  const segColorMap = {};
  const topSegs = [];
  let topSum = 0;
  for (let i = 0; i < sortedKids.length && topSegs.length < 6; i++) {
    const ch = sortedKids[i];
    if ((ch.size / totalSz) < 0.012 && topSegs.length >= 3) break;
    segColorMap[ch.id] = BAR_PALETTE[topSegs.length % BAR_PALETTE.length];
    topSegs.push(ch);
    topSum += ch.size;
  }
  const otherSz = Math.max(0, totalSz - topSum);
  const otherPct = (otherSz / totalSz) * 100;
  const maxSz = Math.max(1, ...list.map(c => c.size || 0));
  const hiddenCount = (state.children || []).filter(c => c.name.startsWith('.')).length;
  const isHiddenFolder = (state.breadcrumbs || []).some(b => b.name && b.name.startsWith('.'));
  const szParts = fmtParts(cf.size);
  const totalItems = (state.root && cf.id === 0) ? state.root.node_count : list.reduce((s, c) => s + (c.is_dir ? c.items : 1), 0);

  return `
    <div class="browse-shell ${shouldAnimate()?'view-enter':''}">
      <div class="toolbar">
        <button class="btn btn-ghost btn-icon" style="width:28px;height:28px" title="Go back" aria-label="Back" ${cf.parent_id < 0 ? 'disabled' : ''} onclick="doAction('nav_back')">
          <svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"><polyline points="15 18 9 12 15 6"/></svg>
        </button>
        <div class="crumbs">
          ${(state.breadcrumbs || []).map((b, i, arr) => `
            ${i > 0 ? '<span class="crumb-sep">›</span>' : ''}
            <button class="crumb ${i===arr.length-1?'current':''}" onclick="hoveredId=-1;doAction('navigate','',${b.id})">${esc(b.name)}</button>
          `).join('')}
        </div>
        <button class="btn btn-ghost btn-icon" style="width:28px;height:28px" title="Rescan root folder" aria-label="Rescan root" onclick="doAction('rescan')">
          <svg viewBox="0 0 24 24" width="14" height="14" fill="none" stroke="currentColor" stroke-width="1.9" stroke-linecap="round" stroke-linejoin="round"><path d="M21 12a9 9 0 1 1-2.64-6.36"/><polyline points="21 3 21 9 15 9"/></svg>
        </button>
        ${hiddenCount > 0 ? `<button class="toolbar-toggle ${showHidden?'active':''}" title="Show or hide system/dot folders" onclick="toggleShowHidden()">${showHidden ? 'Hide hidden' : `Show hidden (${hiddenCount})`}</button>` : ''}
        <div class="search-wrap">
          <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.85"><circle cx="11" cy="11" r="7"/><line x1="21" y1="21" x2="16.65" y2="16.65"/></svg>
          <input class="search-input" id="search-box" placeholder="Search this folder..." value="${esc(searchQuery)}" oninput="refocusSearch('search-box',this.value,false)" />
          ${searchQuery ? '<button class="search-clear" onclick="searchQuery=\'\';renderMain()">×</button>' : ''}
        </div>
        <div class="seg-switch" title="Switch view">
          <button class="seg-opt ${browseMode==='ring'?'active':''}" onclick="setBrowseMode('ring')">List</button>
          <button class="seg-opt ${browseMode==='map'?'active':''}" onclick="setBrowseMode('map')">Map</button>
        </div>
      </div>

      <div class="files-hero">
        <div class="files-hero-row">
          <div class="files-hero-stat">
            <span class="files-hero-val num">${szParts.val}</span>
            <span class="files-hero-unit">${szParts.unit}</span>
            <span class="files-hero-meta num">${list.length} item${list.length===1?'':'s'} here · ${totalItems.toLocaleString()} files inside</span>
          </div>
          <div class="files-hover-readout" id="files-readout">${isHiddenFolder ? 'System / app folder - only move items you recognize to Trash' : 'Click a folder to open · Right-click any item for options'}</div>
        </div>

        <div class="files-bar">
          ${topSegs.map(seg => {
            const pct = Math.max(0.8, (seg.size / totalSz) * 100);
            return `<div class="files-bar-seg ${hoveredId===seg.id?'hovered':''}" data-id="${seg.id}"
                         style="width:${pct}%;background:${segColorMap[seg.id]}"
                         title="${esc(seg.name)}: ${fmtBytes(seg.size)}"
                         onmouseenter="setHover(${seg.id})" onmouseleave="setHover(-1)"
                         onclick="onSliceClick(${seg.id},${seg.is_dir})"></div>`;
          }).join('')}
          ${otherPct >= 0.6 ? `<div class="files-bar-seg other" style="width:${otherPct}%" title="Other: ${fmtBytes(otherSz)}"></div>` : ''}
        </div>

        <div class="files-legend">
          ${topSegs.map(seg => {
            const pct = (seg.size / totalSz) * 100;
            return `<button class="files-legend-item ${hoveredId===seg.id?'hovered':''}" data-id="${seg.id}"
                            onmouseenter="setHover(${seg.id})" onmouseleave="setHover(-1)"
                            onclick="onSliceClick(${seg.id},${seg.is_dir})">
              <span class="cat-dot" style="background:${segColorMap[seg.id]}"></span>
              <span>${esc(seg.name)}</span>
              <span class="num files-legend-pct">${pct < 1 ? '<1' : pct.toFixed(0)}%</span>
            </button>`;
          }).join('')}
          ${otherPct >= 0.6 ? `<span class="files-legend-item muted"><span class="cat-dot" style="background:var(--track)"></span><span>Other</span><span class="num files-legend-pct">${otherPct.toFixed(0)}%</span></span>` : ''}
        </div>
      </div>

      ${browseMode === 'map' ? `
        <div class="files-map-stage">
          ${renderTreemap(list, segColorMap, totalSz)}
        </div>
      ` : `
        <div class="files-grid-wrap">
          ${filterCat >= 0 ? `
            <div class="filter-strip">
              <span style="display:inline-flex;align-items:center;gap:8px">
                <span class="cat-dot" style="background:${CAT_COLORS[filterCat]}"></span>
                ${CAT_NAMES[filterCat] || 'Category'} (${list.length})
              </span>
              <button class="btn btn-sm btn-ghost" onclick="filterCat=-1;renderMain()">Clear</button>
            </div>
          ` : `
            <div class="files-sort-row">
              <span class="files-section-label">${list.filter(c=>c.is_dir).length} folder${list.filter(c=>c.is_dir).length===1?'':'s'} · ${list.filter(c=>!c.is_dir).length} file${list.filter(c=>!c.is_dir).length===1?'':'s'}</span>
              <div style="display:flex;align-items:center;gap:14px">
                <button class="sort-btn ${fileSort==='name'?'active':''}" onclick="toggleFileSort('name')">Name ${fileSort==='name'?(fileSortAsc?'↑':'↓'):''}</button>
                <button class="sort-btn ${fileSort==='size'?'active':''}" onclick="toggleFileSort('size')">Size ${fileSort==='size'?(fileSortAsc?'↑':'↓'):''}</button>
              </div>
            </div>
          `}
          <div class="list-scroll files-grid-scroll">
            ${list.length === 0 ? `
              <div style="padding:56px 16px;text-align:center;color:var(--text-3)">
                <div style="margin-bottom:10px">No files match your search.</div>
                ${(searchQuery || filterCat >= 0) ? '<button class="btn btn-sm" onclick="searchQuery=\'\';filterCat=-1;renderMain()">Clear Search</button>' : ''}
              </div>
            ` : `
              <div class="files-grid">
                ${list.map(ch => {
                  const col = segColorMap[ch.id] || 'var(--text-3)';
                  const pct = Math.min(100, (ch.size / totalSz) * 100);
                  const pctTxt = pct < 0.1 ? '<0.1%' : pct.toFixed(pct >= 10 ? 0 : 1) + '%';
                  const barW = Math.max(2, (ch.size / maxSz) * 100);
                  return `
                    <div class="finder-tile ${hoveredId===ch.id?'linked':''}" data-id="${ch.id}"
                         onmouseenter="setHover(${ch.id})" onmouseleave="setHover(-1)"
                         oncontextmenu="openFileCtxMenu(event,${ch.id})"
                         ondblclick="${!ch.is_dir ? `doAction('reveal_node','',${ch.id})` : ''}"
                         onclick="${ch.is_dir ? `hoveredId=-1;doAction('navigate','',${ch.id})` : `doAction('reveal_node','',${ch.id})`}">
                      <div class="tile-top">
                        <div class="tile-icon" style="color:${col}">${catIcon(ch.is_dir, ch.cat)}</div>
                        <div class="tile-size-col">
                          <div class="tile-size num">${fmtBytes(ch.size)}</div>
                          <div class="tile-pct num">${pctTxt}</div>
                        </div>
                      </div>
                      <div class="tile-name">${esc(ch.name)}</div>
                      <div class="tile-bar"><div class="tile-bar-fill" style="width:${barW}%;background:${segColorMap[ch.id] || 'var(--text-3)'}"></div></div>
                      <div class="tile-bottom">
                        <span class="tile-meta">${ch.is_dir ? `${ch.items.toLocaleString()} items` : esc(ch.cat_name)} · ${esc(ch.age)}</span>
                        <div class="tile-actions">
                          ${ch.protected
                            ? '<span class="protected-tag" style="padding:0">Protected</span>'
                            : `<button class="btn btn-sm ${ch.staged?'btn-staged':'btn-ghost btn-remove-item'}" style="height:22px;padding:0 6px;font-size:11px" onclick="event.stopPropagation();doAction('stage_node','Files',${ch.id})">${ch.staged?'✓ Trash':'Trash'}</button>`}
                        </div>
                      </div>
                    </div>
                  `;
                }).join('')}
              </div>
            `}
          </div>
        </div>
      `}
    </div>
  `;
}

function toggleCleanupGroup(idx) {
  if (cleanupExpanded.has(idx)) cleanupExpanded.delete(idx);
  else cleanupExpanded.add(idx);
  renderMain();
}

function toggleCleanupAll() {
  const allGroups = (state.quick_wins && state.quick_wins.groups) ? state.quick_wins.groups : [];
  const groups = allGroups.filter(g => {
    if (cleanupFilter === 'safe') return g.is_safe_auto;
    if (cleanupFilter === 'review') return !g.is_safe_auto;
    return true;
  });
  const allOpen = groups.every(g => cleanupExpanded.has(g.index));
  if (allOpen) groups.forEach(g => cleanupExpanded.delete(g.index));
  else groups.forEach(g => cleanupExpanded.add(g.index));
  renderMain();
}

function renderCleanup() {
  const qw = state.quick_wins || { safe_total: 0, groups: [] };
  const allGroups = qw.groups || [];
  const safeCnt = allGroups.filter(g => g.is_safe_auto).length;
  const revCnt = allGroups.length - safeCnt;
  const groups = allGroups.filter(g => {
    if (cleanupFilter === 'safe') return g.is_safe_auto;
    if (cleanupFilter === 'review') return !g.is_safe_auto;
    return true;
  });
  const allOpen = groups.length > 0 && groups.every(g => cleanupExpanded.has(g.index));
  const grand = allGroups.reduce((s, g) => s + (g.total_size || 0), 0);
  const shownGrand = groups.reduce((s, g) => s + (g.total_size || 0), 0);
  const maxGrp = Math.max(1, ...allGroups.map(g => g.total_size || 0));
  const barColors = ['#10B981','#0EA5E9','#F59E0B','#6366F1','#EC4899','#8B5CF6'];

  return `
    <div class="scroll-view ${shouldAnimate()?'view-enter':''}">
      <div class="editorial">
        <div class="page-head">
          <div>
            <div class="page-title">Cleanup</div>
            <div class="page-sub">Caches, build outputs, and temporary files. Keys, .env, and .git stay protected.</div>
          </div>
          ${allGroups.length > 0 ? `
            <div style="display:flex;gap:8px;align-items:center">
              <button class="btn btn-sm btn-ghost" onclick="toggleCleanupAll()">${allOpen ? 'Collapse All' : 'Expand All'}</button>
              <div class="seg-switch">
                <button class="seg-opt ${cleanupFilter==='all'?'active':''}" onclick="cleanupFilter='all';renderMain()">All (${allGroups.length})</button>
                <button class="seg-opt ${cleanupFilter==='safe'?'active':''}" onclick="cleanupFilter='safe';renderMain()">Safe (${safeCnt})</button>
                <button class="seg-opt ${cleanupFilter==='review'?'active':''}" onclick="cleanupFilter='review';renderMain()">Review (${revCnt})</button>
              </div>
            </div>
          ` : ''}
        </div>

        ${allGroups.length === 0 ? `
          <div style="padding:48px 0;border-top:1px solid var(--hairline);text-align:center">
            <div style="font-size:16px;font-weight:650;color:var(--emerald);margin-bottom:4px">Everything looks clean</div>
            <div style="color:var(--text-2);font-size:12.5px">No caches or build artifacts were found in this folder.</div>
          </div>
        ` : `
          <div class="summary-band" style="flex-direction:column;align-items:stretch;gap:14px">
            <div style="display:flex;align-items:center;justify-content:space-between;gap:16px;flex-wrap:wrap">
              <div>
                <div class="summary-val num">${fmtBytes(qw.safe_total > 0 ? qw.safe_total : grand)} ${qw.safe_total > 0 ? 'safe to reclaim' : 'found'}</div>
                <div class="summary-sub num">${fmtBytes(shownGrand)} shown across ${groups.length} categor${groups.length===1?'y':'ies'} · ${fmtBytes(grand)} total detected</div>
              </div>
              <div style="display:flex;gap:8px">
                ${qw.safe_total > 0 ? `<button class="btn btn-primary" onclick="doAction('stage_safe')">Select All Safe</button>` : ''}
              </div>
            </div>
            <div class="dist-bar" style="height:8px">
              ${allGroups.map((g, i) => `<div class="dist-seg" style="width:${Math.max(1.5,(g.total_size/Math.max(1,grand))*100)}%;background:${g.is_safe_auto?barColors[i%2]:'var(--amber)'}" title="${esc(g.title)}: ${fmtBytes(g.total_size)}" onclick="cleanupExpanded.add(${g.index});cleanupFilter='all';renderMain()"></div>`).join('')}
            </div>
          </div>

          ${groups.length === 0 ? `
            <div style="padding:36px 0;text-align:center;color:var(--text-3)">No categories match this filter.</div>
          ` : `
            <div class="card-stack">
              ${groups.map(g => {
                const allStaged = g.items.length > 0 && g.items.every(i => i.staged);
                const isOpen = cleanupExpanded.has(g.index);
                return `
                  <div class="group-card">
                    <div class="group-head">
                      <div class="cleanup-toggle" onclick="toggleCleanupGroup(${g.index})">
                        <svg class="cleanup-chev ${isOpen?'':'collapsed'}" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><polyline points="6 9 12 15 18 9"/></svg>
                        <span class="group-title">${esc(g.title)}</span>
                        <span class="safety-tag ${g.is_safe_auto?'':'review'}">${esc(g.safety_label)}</span>
                        <span style="font-size:11.5px;color:var(--text-3)">${g.item_count} item${g.item_count===1?'':'s'}</span>
                      </div>
                      <div style="display:flex;align-items:center;gap:12px">
                        <div class="file-bar"><div class="file-bar-fill" style="width:${Math.max(6,(g.total_size/maxGrp)*100)}%;background:${g.is_safe_auto?'var(--emerald)':'var(--amber)'}"></div></div>
                        <span class="num" style="font-size:14px;font-weight:650;min-width:68px;text-align:right">${fmtBytes(g.total_size)}</span>
                        <button class="btn btn-sm ${allStaged?'btn-staged':''}" onclick="event.stopPropagation();doAction('stage_group','',${g.index})">${allStaged?'✓ Selected':'Select All'}</button>
                      </div>
                    </div>
                    <div class="group-desc" style="padding-left:26px;margin-bottom:${isOpen?'10px':'4px'}">${esc(g.explanation)}</div>
                    ${isOpen ? `
                      <div style="padding-left:18px">
                        ${g.items.map(it => `
                          <div class="file-row">
                            <div class="ico-dot" style="color:var(--text-2)">${catIcon(it.is_dir, 4)}</div>
                            <div class="file-info">
                              <div class="file-name">${esc(it.name)}</div>
                              <div class="file-meta">${esc(shortPath(it.path))} · ${esc(it.age)}</div>
                            </div>
                            <div class="file-size num">${fmtBytes(it.size)}</div>
                            <div class="row-actions always">
                              <button class="btn btn-sm btn-ghost btn-icon" style="width:26px;height:26px" onclick="doAction('reveal_node','',${it.id})" title="Show in Files">
                                <svg viewBox="0 0 24 24" width="13" height="13" fill="none" stroke="currentColor" stroke-width="1.85"><path d="M18 13v6a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h6"/><polyline points="15 3 21 3 21 9"/><line x1="10" y1="14" x2="21" y2="3"/></svg>
                              </button>
                              <button class="btn btn-sm ${it.staged?'btn-staged':''}" onclick="doAction('stage_node','Cleanup',${it.id})">${it.staged?'✓ Added':'Select'}</button>
                            </div>
                          </div>
                        `).join('')}
                      </div>
                    ` : ''}
                  </div>
                `;
              }).join('')}
            </div>
          `}
        `}
      </div>
    </div>
  `;
}

function renderDuplicates() {
  const d = state.duplicates;
  const pct = d.total > 0 ? Math.min(100, Math.round((d.done / d.total) * 100)) : 8;
  return `
    <div class="scroll-view ${shouldAnimate()?'view-enter':''}">
      <div class="editorial">
        <div class="page-head">
          <div>
            <div class="page-title">Duplicates</div>
            <div class="page-sub">3-pass SHA-256 verification to guarantee zero false positives.</div>
          </div>
          <div style="display:flex;gap:8px">
            ${d.has_run && d.group_count > 0 ? '<button class="btn" onclick="doAction(\'dup_keep_newest\')">Keep Newest in All</button>' : ''}
            <button class="btn btn-primary" ${d.scanning?'disabled':''} onclick="doAction('dup_scan')">${d.scanning?'Scanning...':'Scan for Duplicates'}</button>
          </div>
        </div>

        ${d.scanning ? `
          <div class="panel center-state" id="dup-progress-box" style="margin-top:28px;max-width:520px">
            <div class="spinner"></div>
            <div id="dup-pass" style="font-size:16px;font-weight:650">Verifying duplicates (Pass ${d.pass} of 3)</div>
            <div id="dup-progress" class="num" style="color:var(--text-2);margin-top:6px">${d.done.toLocaleString()} / ${d.total.toLocaleString()} candidates</div>
            <div id="dup-time" class="num" style="font-size:12px;color:var(--text-3);margin-top:4px">${fmtDupTiming(d)}</div>
            <div class="scan-progress-track"><div id="dup-bar-fill" class="scan-progress-fill" style="width:${pct}%"></div></div>
            <div class="scan-steps">
              <span id="step-1" class="scan-step ${d.pass===1?'active':(d.pass>1?'done':'')}">1. Size</span>
              <span id="step-2" class="scan-step ${d.pass===2?'active':(d.pass>2?'done':'')}">2. Sample</span>
              <span id="step-3" class="scan-step ${d.pass===3?'active':''}">3. SHA-256</span>
            </div>
          </div>
        ` : !d.has_run ? `
          <div class="panel" style="padding:44px 28px;text-align:center">
            <div style="font-size:17px;font-weight:650;margin-bottom:6px">Find identical copies</div>
            <div style="color:var(--text-2);margin-bottom:20px;max-width:420px;margin-left:auto;margin-right:auto">Clusters files by exact size, compares 64 KB samples, and verifies full SHA-256 hashes before suggesting anything for Trash.</div>
            <button class="btn btn-primary" onclick="doAction('dup_scan')">Scan for Duplicates</button>
          </div>
        ` : d.group_count === 0 ? `
          <div class="panel" style="padding:40px 24px;text-align:center;color:var(--emerald);font-weight:600">Zero duplicate files found in this folder.</div>
        ` : `
          <div class="panel summary-band">
            <div>
              <div class="summary-val num">${fmtBytes(d.reclaimable)} reclaimable</div>
              <div class="summary-sub">${d.group_count} verified duplicate groups</div>
            </div>
            <button class="btn" onclick="doAction('dup_keep_newest')">Keep Newest in All</button>
          </div>
          <div class="card-stack">
            ${d.groups.map(g => `
              <div class="panel group-card">
                <div class="group-head" style="margin-bottom:10px">
                  <div class="group-title">Group ${g.index+1} <span style="color:var(--text-3);font-weight:450">· ${g.copies.length} copies · ${fmtBytes(g.file_size)} each</span></div>
                  <div class="num" style="color:var(--emerald);font-weight:650">+${fmtBytes(g.wasted)} wasted</div>
                </div>
                <div class="group-rows">
                  ${g.copies.map((c, j) => {
                    const parts = c.path.split('/');
                    const fname = parts.pop() || c.path;
                    const fdir = shortPath(parts.join('/'));
                    return `
                    <div class="dup-copy">
                      <div style="flex:1;min-width:0">
                        <div style="font-size:12.5px;font-weight:550;overflow:hidden;text-overflow:ellipsis;white-space:nowrap">${esc(fname)}</div>
                        <div class="dup-path">${esc(fdir)}</div>
                      </div>
                      <button class="btn btn-sm btn-ghost btn-icon" style="width:26px;height:26px" title="Copy path" data-copy-path="${esc(c.path)}">
                        <svg viewBox="0 0 24 24" width="13" height="13" fill="none" stroke="currentColor" stroke-width="1.85" stroke-linecap="round" stroke-linejoin="round"><rect x="9" y="9" width="13" height="13" rx="2"/><path d="M5 15H4a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h9a2 2 0 0 1 2 2v1"/></svg>
                      </button>
                      <button class="btn btn-sm btn-ghost btn-icon" style="width:26px;height:26px" title="Show in Files" data-reveal-path="${esc(c.path)}">
                        <svg viewBox="0 0 24 24" width="13" height="13" fill="none" stroke="currentColor" stroke-width="1.85"><path d="M18 13v6a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h6"/><polyline points="15 3 21 3 21 9"/><line x1="10" y1="14" x2="21" y2="3"/></svg>
                      </button>
                      <button class="btn btn-sm ${c.staged?'btn-danger-soft':''}" onclick="doAction('dup_keep_one','',${(g.index<<16)|j})">${c.staged?'In Trash':'Keep this'}</button>
                    </div>
                  `; }).join('')}
                </div>
              </div>
            `).join('')}
          </div>
        `}
      </div>
    </div>
  `;
}

function renderApps() {
  const a = state.apps;
  const items = a.items || [];
  const aq = appQuery.trim().toLowerCase();
  const leftoverCount = items.filter(x => x.leftovers_size > 0).length;
  const list = items.filter(ap => {
    if (appFilter === 'leftovers' && !(ap.leftovers_size > 0)) return false;
    if (aq && !ap.name.toLowerCase().includes(aq) && !(ap.bundle_id || '').toLowerCase().includes(aq)) return false;
    return true;
  }).sort((x, y) => appSort === 'name' ? x.name.localeCompare(y.name) : ((y.total_size || 0) - (x.total_size || 0)));
  const maxSz = Math.max(1, ...items.map(x => x.total_size || 0));
  const topApps = items.slice(0, 5);
  const appTot = Math.max(1, a.grand_total || 1);

  return `
    <div class="scroll-view ${shouldAnimate()?'view-enter':''}">
      <div class="editorial">
        <div class="page-head">
          <div>
            <div class="page-title">Apps</div>
            <div class="page-sub">${a.loaded ? `${a.count} installed applications · ${fmtBytes(a.grand_total)} total footprint` : 'Cataloging installed applications...'}</div>
          </div>
          <div style="display:flex;gap:8px;align-items:center;flex-wrap:wrap">
            <button class="toolbar-toggle active" title="Sort order" onclick="appSort=appSort==='size'?'name':'size';localStorage.setItem('diskdive_app_sort',appSort);renderMain()">${appSort === 'size' ? 'Size ↓' : 'Name ↑'}</button>
            <div class="seg-switch">
              <button class="seg-opt ${appFilter==='all'?'active':''}" onclick="appFilter='all';renderMain()">All</button>
              <button class="seg-opt ${appFilter==='leftovers'?'active':''}" onclick="appFilter='leftovers';renderMain()">Leftovers (${leftoverCount})</button>
            </div>
            <div class="search-wrap" style="width:180px">
              <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.85"><circle cx="11" cy="11" r="7"/><line x1="21" y1="21" x2="16.65" y2="16.65"/></svg>
              <input class="search-input" id="app-search-box" placeholder="Filter apps... (/)" value="${esc(appQuery)}" oninput="refocusSearch('app-search-box',this.value,true)" />
              ${appQuery ? '<button class="search-clear" onclick="appQuery=\'\';renderMain()">×</button>' : ''}
            </div>
            <button class="btn" onclick="doAction('apps_load')">Refresh</button>
          </div>
        </div>

        ${a.loading && !a.loaded ? `
          <div class="panel center-state"><div class="spinner"></div><div style="font-weight:650">Scanning applications...</div></div>
        ` : `
          ${topApps.length > 0 ? `
            <div class="panel" style="padding:18px 20px;margin-bottom:16px">
              <div style="font-size:11.5px;font-weight:600;color:var(--text-3);margin-bottom:10px;text-transform:uppercase;letter-spacing:0.04em">Largest Footprints</div>
              <div class="dist-bar" style="height:10px">
                ${topApps.map((t, i) => `<div class="dist-seg" style="width:${Math.max(2,(t.total_size/appTot)*100)}%;background:${CAT_COLORS[i%CAT_COLORS.length]}" title="${esc(t.name)}: ${fmtBytes(t.total_size)}"></div>`).join('')}
              </div>
              <div style="display:flex;flex-wrap:wrap;gap:6px 18px;margin-top:10px;font-size:12px;color:var(--text-2)">
                ${topApps.map((t, i) => `<span style="display:inline-flex;align-items:center;gap:6px"><span class="cat-dot" style="background:${CAT_COLORS[i%CAT_COLORS.length]}"></span>${esc(t.name)} <strong class="num" style="color:var(--text)">${fmtBytes(t.total_size)}</strong></span>`).join('')}
              </div>
            </div>
          ` : ''}

          <div class="panel app-list-panel">
            ${list.length === 0 ? '<div style="padding:36px 0;color:var(--text-3);text-align:center">No applications match your filter.</div>' : list.map(ap => `
              <div class="app-row">
                ${ap.has_icon ? `
                  <img class="app-icon-img" src="/api/icon?index=${ap.index}&token=${encodeURIComponent(TOKEN)}" alt="" loading="lazy"
                       onerror="this.style.display='none';this.nextElementSibling.style.display='grid'" />
                  <div class="ico-dot" style="display:none;color:var(--text-2)">${catIcon(false, 6)}</div>
                ` : `<div class="ico-dot" style="color:var(--text-2)">${catIcon(false, 6)}</div>`}
                <div class="file-info">
                  <div class="file-name">${esc(ap.name)}</div>
                  <div class="file-meta">${esc(ap.bundle_id || ap.path)}</div>
                </div>
                ${ap.leftovers_size > 0 ? `<span class="app-leftover num">+${fmtBytes(ap.leftovers_size)} leftovers</span>` : ''}
                <div class="file-bar"><div class="file-bar-fill" style="width:${Math.max(4,(ap.total_size/maxSz)*100)}%;background:var(--accent)"></div></div>
                <div class="file-size num">${fmtBytes(ap.total_size)}</div>
                <button class="btn btn-sm ${ap.staged?'btn-staged':''}" onclick="doAction('stage_app','',${ap.index})">${ap.staged?'✓ Added':'Remove'}</button>
              </div>
            `).join('')}
          </div>
        `}
      </div>
    </div>
  `;
}

function updateScanningInPlace() {
  if (!state) return false;
  if (state.scanning && document.getElementById('scan-items')) {
    document.getElementById('scan-items').textContent = `${state.scan_files.toLocaleString()} items · ${fmtBytes(state.scan_bytes)}`;
    const stEl = document.getElementById('scan-time');
    if (stEl) stEl.textContent = `${fmtElapsed(scanStartMs ? Date.now() - scanStartMs : 0)} elapsed`;
    const sp = document.getElementById('scan-path');
    if (sp) sp.textContent = state.scan_path || '';
    return true;
  }
  if (activeTab === 'duplicates' && state.duplicates && state.duplicates.scanning && document.getElementById('dup-progress-box')) {
    const d = state.duplicates;
    const pct = d.total > 0 ? Math.min(100, Math.round((d.done / d.total) * 100)) : 8;
    document.getElementById('dup-pass').textContent = `Verifying duplicates (Pass ${d.pass} of 3)`;
    document.getElementById('dup-progress').textContent = `${d.done.toLocaleString()} / ${d.total.toLocaleString()} candidates`;
    const dtEl = document.getElementById('dup-time');
    if (dtEl) dtEl.textContent = fmtDupTiming(d);
    document.getElementById('dup-bar-fill').style.width = `${pct}%`;
    for (let i = 1; i <= 3; i++) {
      const el = document.getElementById('step-' + i);
      if (el) el.className = 'scan-step ' + (d.pass === i ? 'active' : (d.pass > i ? 'done' : ''));
    }
    return true;
  }
  return false;
}

function renderMain() {
  const el = document.getElementById('main-area');
  if (!state) { el.innerHTML = ''; return; }
  if (updateScanningInPlace()) return;

  if (state.scanning) {
    el.innerHTML = `
      <div class="panel center-state" style="max-width:460px">
        <div class="spinner"></div>
        <div style="font-size:19px;font-weight:700;letter-spacing:-0.02em">Scanning storage...</div>
        <div id="scan-items" class="num" style="font-size:14px;font-weight:600;color:var(--accent-text);margin-top:8px">${state.scan_files.toLocaleString()} items · ${fmtBytes(state.scan_bytes)}</div>
        <div id="scan-time" class="num" style="font-size:12px;color:var(--text-3);margin-top:4px">${fmtElapsed(scanStartMs ? Date.now() - scanStartMs : 0)} elapsed</div>
        <div id="scan-path" style="font-size:11.5px;color:var(--text-3);margin:8px 0 22px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap">${esc(state.scan_path)}</div>
        <button class="btn" onclick="doAction('cancel_scan')">Cancel</button>
      </div>
    `;
    lastRenderedKey = 'scanning';
    return;
  }

  if (!state.has_tree) {
    el.innerHTML = `
      <div class="panel center-state" style="max-width:460px">
        <div style="font-size:24px;font-weight:700;letter-spacing:-0.03em;margin-bottom:8px">See what is taking up space</div>
        <div style="color:var(--text-2);margin-bottom:22px">Scan your Home folder or pick any directory to analyze storage and safely free space.</div>
        <div style="display:flex;gap:10px;justify-content:center">
          <button class="btn btn-primary" onclick="doAction('scan_home')">Scan Home</button>
          <button class="btn" onclick="doAction('scan_pick')">Choose Folder</button>
        </div>
      </div>
    `;
    lastRenderedKey = 'empty';
    return;
  }

  if (activeTab === 'overview') el.innerHTML = renderOverview();
  else if (activeTab === 'browse') el.innerHTML = renderBrowse();
  else if (activeTab === 'cleanup') el.innerHTML = renderCleanup();
  else if (activeTab === 'duplicates') el.innerHTML = renderDuplicates();
  else if (activeTab === 'apps') el.innerHTML = renderApps();
  lastRenderedKey = activeTab;
}
