'use strict';
const $ = (id) => document.getElementById(id);
const esc = (v) => String(v ?? '').replace(/[&<>"']/g, (c) => `&#${c.charCodeAt(0)};`);
const TABS = { bang: 'Bảng', viec: 'Danh sách', thu: 'Thử trên máy', nhanh: 'Nhánh', firmware: 'Firmware', phathanh: 'Phát hành' };
const STATES = { review: 'Chờ duyệt gộp', wip: 'Đang dở', open: 'Chưa làm', choose: 'Chờ bạn chọn', unit: 'Chờ thử máy', done: 'Đã xong', dropped: 'Đã bỏ' };
const UNITS = { 'pokemon-x3': 'X3 / X4', 'pokemon-x4-pro': 'X4 Pro', 'pokemon-x4-classic': 'X4 Classic', 'pokemon-metalio-plus': 'Metalio Plus' };
let data, shown = '', ref = 'main', query = '', only = '';
const picked = new Set();

const day = (iso) => iso ? new Date(iso).toLocaleString('vi-VN', { day: '2-digit', month: '2-digit', hour: '2-digit', minute: '2-digit' }) : '';
const mb = (bytes) => `${(bytes / 1048576).toFixed(2).replace('.', ',')} MB`;

// --- the Markdown PLAN.md and CHANGELOG.md use ---
function inline(text) {
  const kept = [];
  const keep = (html) => `\u0001${kept.push(html) - 1}\u0002`;
  let s = text.replace(/`([^`]+)`/g, (_, c) => keep(`<code>${esc(c)}</code>`));
  s = s.replace(/\[([^\]]+)\]\(([^)\s]+)\)/g, (_, label, to) => {
    if (/^https:\/\//.test(to)) return keep(`<a href="${esc(to)}" target="_blank" rel="noreferrer">`) + label + keep('</a>');
    const file = to.split('#')[0].replace(/^(\.\.?\/)+/, '');
    return /\.md$/.test(file) ? keep(`<a href="#" data-doc="${esc(file)}">`) + label + keep('</a>') : label;
  });
  s = esc(s).replace(/\*\*([\s\S]+?)\*\*/g, '<strong>$1</strong>');
  return s.replace(/\u0001(\d+)\u0002/g, (_, i) => kept[i]);
}
function markdown(text) {
  const out = [], lists = [];
  let part = null, fence = null;
  const flush = () => { if (part) out.push(part.li ? `<li>${inline(part.t)}` : `<p>${inline(part.t)}</p>`); part = null; };
  const close = (indent) => { while (lists.length && lists.at(-1).indent > indent) out.push(`</li></${lists.pop().tag}>`); };
  for (const line of text.split('\n')) {
    if (/^\s*```/.test(line)) { flush(); if (fence) { out.push(`<pre>${esc(fence.join('\n'))}</pre>`); fence = null; } else fence = []; continue; }
    if (fence) { fence.push(line); continue; }
    const head = line.match(/^(#{1,6}) (.+)/), item = line.match(/^(\s*)(?:[-*]|(\d+)\.) (.*)$/);
    if (head) { flush(); close(-1); out.push(`<h3>${inline(head[2])}</h3>`); }
    else if (item) {
      flush();
      const indent = item[1].length, tag = item[2] ? 'ol' : 'ul';
      close(indent);
      if (lists.at(-1)?.indent === indent) out.push('</li>');
      else { out.push(item[2] ? `<ol start="${item[2]}">` : '<ul>'); lists.push({ indent, tag }); }
      part = { li: true, t: item[3] };
    } else if (!line.trim()) { flush(); }
    else if (part) part.t += `\n${line.trim()}`;
    else { if (/^\S/.test(line)) close(-1); part = { t: line.trim() }; }
  }
  flush(); close(-1);
  return `<div class="md">${out.join('\n')}</div>`;
}

// --- pieces ---
const itemKey = (i) => data.plan.items.indexOf(i);
const itemHtml = (i, withState = true) => `<div class="item">${i.id === null ? '<span></span>' : `<input type="checkbox" data-pick="${i.id}" aria-label="Chọn mục ${i.id}"${picked.has(i.id) ? ' checked' : ''}>`}
  <button data-item="${itemKey(i)}"><span class="n">${i.id ?? '•'}</span><span class="t">${esc(i.title)}</span>
  <span class="meta">${esc([withState && STATES[i.state], i.size && `cỡ ${i.size}`, i.branch && `nhánh ${i.branch}`].filter(Boolean).join(' · '))}</span></button></div>`;
const lane = (title, hint, items, you) => `<section class="${you ? 'you' : ''}"><p class="count">${items.length}</p><h2>${title}</h2><p class="hint">${hint}</p>${items.map((i) => itemHtml(i, false)).join('') || '<p class="hint">Không có mục nào.</p>'}</section>`;
const commitList = (list) => `<ul class="commits">${list.map((c) => `<li><code>${esc(c.sha)}</code>${esc(c.subject)}</li>`).join('')}</ul>`;
const flashBars = (f) => `${f.images.map((i) => `<div class="bar"><span>${esc(UNITS[i.env] ?? i.env)}</span>${i.flash
  ? `<div class="track" role="img" aria-label="Flash đã dùng ${i.flash.percent}%"><i class="${i.flash.percent >= 97 ? 'tight' : ''}" style="width:${Number(i.flash.percent)}%"></i></div><span>${String(i.flash.percent).replace('.', ',')}%, còn ${Math.round(i.flash.free / 1024)} KB</span>`
  : `<span></span><span>${mb(i.bytes)}</span>`}</div>`).join('')}`;

const pages = {
  bang() {
    const by = (...states) => data.plan.items.filter((i) => states.includes(i.state));
    const latest = data.firmware[0];
    return `<div class="lanes">
      ${lane('Chờ bạn duyệt gộp', 'Code xong trên nhánh, chưa vào main.', by('review'), true)}
      ${lane('Chờ thử trên máy thật', 'Đã vào main, cần cầm máy thử.', by('unit'), true)}
      ${lane('Đang dở và làm tiếp được', 'Bạn không cần quyết gì thêm.', by('wip', 'open').sort((a, b) => (a.state !== 'wip') - (b.state !== 'wip')))}
      ${lane('Chờ bạn chọn', 'Ý tưởng và việc cần quyết, chưa ai làm.', by('choose'))}</div>
      <div class="two"><section><h2>Ảnh firmware mới nhất</h2>${latest ? `<p class="hint">${esc(latest.name)}, ${day(latest.date)}</p>${flashBars(latest)}` : '<p class="hint">Chưa có ảnh nào.</p>'}</section>
      <section><h2>Mới vào main</h2><p class="hint">Tệp gốc của mọi mục trên trang này là PLAN.md.</p>${commitList(data.commits.slice(0, 8))}</section></div>`;
  },
  viec() {
    const states = Object.keys(STATES).filter((s) => data.plan.items.some((i) => i.state === s));
    return `<div class="tools"><input id="q" type="search" placeholder="Tìm số mục hoặc chữ" value="${esc(query)}" aria-label="Tìm trong danh sách">
      <select id="only" aria-label="Trạng thái"><option value="">Mọi việc còn mở</option>${states.map((s) => `<option value="${s}"${only === s ? ' selected' : ''}>${STATES[s]}</option>`).join('')}</select></div><div id="list"></div>`;
  },
  thu: () => `<h2>Thử trên máy một thể</h2><p class="hint">Mỗi khối ghi cách thử và thế nào là đạt.</p>${data.plan.tests.map((t) => `<div class="test">${markdown(t.body)}</div>`).join('')}`,
  nhanh() {
    const open = data.branches.filter((b) => b.name !== 'main' && b.ahead), merged = data.branches.filter((b) => b.name !== 'main' && !b.ahead);
    const main = data.branches.find((b) => b.name === 'main');
    return `<h2>main</h2><p>${esc(main.sha)}, ${day(main.date)}. ${main.localOnly ? `<strong>${main.localOnly} commit chưa đẩy lên GitHub.</strong>` : 'Khớp với lần lấy từ GitHub gần nhất.'}</p>
      <h2 class="group">Chưa gộp vào main (${open.length})</h2>${open.map((b) => `<div class="row"><div><strong>${esc(b.name)}</strong><span class="meta">${day(b.date)}${b.folder ? ` · ${esc(b.folder)}` : ''}</span>
        ${/^WIP\b/i.test(b.subject) ? '<span class="tag red">Đang dở</span>' : ''}${b.edited ? `<span class="tag red">${b.edited} tệp chưa commit</span>` : ''}
        <span class="tag">thêm ${b.ahead} commit</span>${b.behind ? `<span class="tag">thiếu ${b.behind} của main</span>` : ''}
        <span class="tag">${b.localOnly === null ? 'chỉ có trên máy này' : b.remoteOnly && b.localOnly ? 'khác bản trên GitHub' : b.localOnly ? `${b.localOnly} commit chưa đẩy` : b.remoteOnly ? 'GitHub mới hơn' : 'đã đẩy lên GitHub'}</span></div>${commitList(b.commits.slice(0, 12))}</div>`).join('')}
      <h2 class="group">Đã nằm trong main (${merged.length})</h2><p class="hint">${merged.map((b) => esc(b.name)).join(', ')}</p>`;
  },
  firmware: () => data.firmware.map((f) => `<h2 class="group">${esc(f.name)}</h2><p class="hint">${day(f.date)} · ${esc(f.folder)}</p>${flashBars(f)}`).join('') || '<p>Chưa có ảnh firmware nào trong thư mục.</p>',
  phathanh: () => data.changelog.map((r, i) => `<details${i < 2 ? ' open' : ''}><summary><h2 style="display:inline">${r.version === 'Unreleased' ? 'Chưa phát hành' : esc(r.version)}</h2> <span class="hint">${esc(r.date)}</span></summary>${r.parts.map((p) => `<h3>${esc(p.title)}</h3>${markdown(p.body)}`).join('') || '<p class="hint">Chưa ghi gì.</p>'}</details>`).join(''),
};

function fillList() {
  const words = query.toLocaleLowerCase('vi').split(/\s+/).filter(Boolean);
  const hit = (i) => (only ? i.state === only : !['done', 'dropped'].includes(i.state) || (words.length && i.id === Number(query)))
    && words.every((w) => /^\d+$/.test(w) ? String(i.id).startsWith(w) : `${i.title}\n${i.body}`.toLocaleLowerCase('vi').includes(w));
  $('list').innerHTML = data.plan.groups.map((g) => {
    const items = data.plan.items.filter((i) => i.group === g.key && hit(i));
    return items.length ? `<h2 class="group">${esc(g.title)}</h2><div class="wide">${items.map((i) => itemHtml(i)).join('')}</div>` : '';
  }).join('') || '<p>Không có mục nào khớp.</p>';
}

const tab = () => (TABS[location.hash.slice(1)] ? location.hash.slice(1) : 'bang');
function draw() {
  const now = tab();
  $('tabs').innerHTML = Object.entries(TABS).map(([k, v]) => `<a href="#${k}"${k === now ? ' aria-current="page"' : ''}>${v}</a>`).join('');
  if (!data) return;
  $('version').innerHTML = `Bản mới nhất ${esc(data.tag)} · PLAN cập nhật ${esc(data.plan.updated)}${data.refs.length > 1 ? ` · đọc từ nhánh <select id="ref" aria-label="Nhánh của PLAN.md" style="min-height:30px;padding:0 6px;border-width:1px">${data.refs.map((r) => `<option${r === ref ? ' selected' : ''}>${esc(r)}</option>`).join('')}</select>` : ''}`;
  $('page').innerHTML = pages[now]();
  if (now === 'viec') fillList();
  drawPicked();
}
function drawPicked() {
  $('picked').hidden = !picked.size;
  $('pickedtext').textContent = `Đã chọn PLAN ${[...picked].sort((a, b) => a - b).join(', ')}`;
}
function openDetail(html) { $('detailbody').innerHTML = html; if (!$('detail').open) $('detail').showModal(); $('detail').scrollTop = 0; }

async function load() {
  try {
    const reply = await fetch(`/api/board?ref=${encodeURIComponent(ref)}`);
    if (reply.status === 404 && ref !== 'main') { ref = 'main'; return load(); }
    if (!reply.ok) throw new Error(await reply.text());
    const next = await reply.json();
    $('read').textContent = `Đọc lúc ${new Date(next.readAt).toLocaleTimeString('vi-VN')}`;
    const { readAt, ...rest } = next, text = JSON.stringify(rest);
    // Redraw only for news, so typing and scrolling are left alone.
    if (text !== shown) { data = next; shown = text; draw(); }
  } catch (error) {
    $('read').innerHTML = `<span class="error">Không đọc được: ${esc(error.message)}. Số liệu trên trang có thể cũ.</span>`;
  }
}

addEventListener('hashchange', () => { draw(); scrollTo(0, 0); });
document.addEventListener('visibilitychange', () => { if (!document.hidden) load(); });
document.addEventListener('input', (e) => { if (e.target.id === 'q') { query = e.target.value.trim(); fillList(); } });
document.addEventListener('change', (e) => {
  if (e.target.id === 'only') { only = e.target.value; fillList(); }
  if (e.target.id === 'ref') { ref = e.target.value; load(); }
  if (e.target.dataset.pick) { const n = Number(e.target.dataset.pick); if (e.target.checked) picked.add(n); else picked.delete(n); drawPicked(); }
});
document.addEventListener('click', async (e) => {
  const doc = e.target.closest('[data-doc]'), item = e.target.closest('[data-item]');
  if (doc) {
    e.preventDefault();
    const reply = await fetch(`/api/doc?file=${encodeURIComponent(doc.dataset.doc)}`);
    openDetail(`<h2>${esc(doc.dataset.doc)}</h2>${reply.ok ? markdown(await reply.text()) : '<p>Tệp này không có trên main.</p>'}`);
  } else if (item) {
    const i = data.plan.items[item.dataset.item], b = i.branch && data.branches.find((x) => x.name === i.branch);
    openDetail(`<h2>${i.id ? `${i.id}. ` : ''}${esc(i.title)}</h2><p class="hint">${esc([STATES[i.state], data.plan.groups.find((g) => g.key === i.group)?.title].join(' · '))}</p>${markdown(i.body.split('\n').map((l) => l.replace(/^ {2,5}/, '')).join('\n'))}
      ${b ? `<h3>Commit trên ${esc(b.name)}</h3>${commitList(b.commits.filter((c) => c.plan.includes(i.id)))}` : ''}`);
  } else if (e.target.id === 'clear') { picked.clear(); draw(); }
  else if (e.target.id === 'copy') {
    const text = `Làm tiếp PLAN ${[...picked].sort((a, b) => a - b).join(', ')}`;
    try { await navigator.clipboard.writeText(text); e.target.textContent = 'Đã chép'; } catch { prompt('Chép câu này:', text); }
    setTimeout(() => { e.target.textContent = 'Chép câu giao việc'; }, 1500);
  } else if (e.target === $('detail')) $('detail').close();
});
draw(); load(); setInterval(() => { if (!document.hidden) load(); }, 30000);
