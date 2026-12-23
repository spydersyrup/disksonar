const TOKEN = new URLSearchParams(location.search).get('token') || '';
const CAT_COLORS = ['#6366F1','#EC4899','#F43F5E','#F59E0B','#10B981','#0EA5E9','#8B5CF6','#64748B','#3B82F6'];
const CAT_NAMES  = ['Video','Audio','Image','Document','Developer','Archive','Apps','System','Other'];

function fmtBytes(b) {
  if (!b || b <= 0) return '0 B';
  const u = ['B','KB','MB','GB','TB'];
  let i = 0, v = b;
  while (v >= 1000 && i < u.length - 1) { v /= 1000; i++; }
  return (v >= 100 || i === 0 ? v.toFixed(0) : v >= 10 ? v.toFixed(1) : v.toFixed(2)) + ' ' + u[i];
}
function fmtParts(b) { const s = fmtBytes(b).split(' '); return { val: s[0], unit: s[1] || '' }; }
function shortPath(p) {
  if (!p) return '';
  return p.replace(/^\/home\/[^/]+/, '~');
}
function truncHub(name, maxLen = 16) {
  if (!name) return '';
  return name.length <= maxLen ? name : name.slice(0, maxLen - 1).replace(/[.\s_-]+$/, '') + '…';
}
function esc(s) {
  return String(s || '').replace(/[&<>"']/g, m => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[m]));
}

function catIcon(isDir, cat) {
  if (isDir) return '<svg viewBox="0 0 24 24" fill="currentColor"><path d="M2.5 6.75A2.75 2.75 0 0 1 5.25 4h4.1c.73 0 1.43.29 1.94.8l1.2 1.2h6.26A2.75 2.75 0 0 1 21.5 8.75v8.5A2.75 2.75 0 0 1 18.75 20H5.25A2.75 2.75 0 0 1 2.5 17.25v-10.5z"/></svg>';
  if (cat === 0) return '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round"><rect x="2" y="4" width="20" height="16" rx="3"/><polygon points="10 9 15.5 12 10 15 10 9" fill="currentColor" stroke="none"/></svg>';
  if (cat === 1) return '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round"><path d="M9 18V5l12-2v13"/><circle cx="6" cy="18" r="3"/><circle cx="18" cy="16" r="3"/></svg>';
  if (cat === 2) return '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round"><rect x="3" y="3" width="18" height="18" rx="3"/><circle cx="8.5" cy="8.5" r="1.5" fill="currentColor" stroke="none"/><path d="M21 15.5l-4.5-4.5L5 21"/></svg>';
  if (cat === 4) return '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.85" stroke-linecap="round" stroke-linejoin="round"><polyline points="16 17 21 12 16 7"/><polyline points="8 7 3 12 8 17"/><line x1="14" y1="4" x2="10" y2="20"/></svg>';
  if (cat === 5) return '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round"><rect x="3" y="4" width="18" height="4" rx="1"/><path d="M5 8v10a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8"/><path d="M10 12h4"/></svg>';
  if (cat === 6) return '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round"><rect x="3" y="3" width="18" height="18" rx="4"/><path d="M9 12h6M12 9v6"/></svg>';
  return '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round"><path d="M14 2H6.5A2.5 2.5 0 0 0 4 4.5v15A2.5 2.5 0 0 0 6.5 22h11a2.5 2.5 0 0 0 2.5-2.5V8z"/><polyline points="14 2 14 8 20 8"/></svg>';
}

function arcPath(cx, cy, rIn, rOut, a0, a1) {
  if (a1 - a0 >= Math.PI * 2 - 0.001) {
    const mid = a0 + Math.PI;
    return arcPath(cx, cy, rIn, rOut, a0, mid) + ' ' + arcPath(cx, cy, rIn, rOut, mid, a0 + Math.PI * 2 - 0.001);
  }
  const x0 = cx + rOut * Math.cos(a0), y0 = cy + rOut * Math.sin(a0);
  const x1 = cx + rOut * Math.cos(a1), y1 = cy + rOut * Math.sin(a1);
  const x2 = cx + rIn * Math.cos(a1),  y2 = cy + rIn * Math.sin(a1);
  const x3 = cx + rIn * Math.cos(a0),  y3 = cy + rIn * Math.sin(a0);
  const large = (a1 - a0) > Math.PI ? 1 : 0;
  return `M${x0.toFixed(2)},${y0.toFixed(2)} A${rOut},${rOut} 0 ${large},1 ${x1.toFixed(2)},${y1.toFixed(2)} L${x2.toFixed(2)},${y2.toFixed(2)} A${rIn},${rIn} 0 ${large},0 ${x3.toFixed(2)},${y3.toFixed(2)} Z`;
}
function findNode(node, id) {
  if (!node || id < 0) return null;
  if (node.id === id) return node;
  if (node.children) for (const c of node.children) { const f = findNode(c, id); if (f) return f; }
  return null;
}
