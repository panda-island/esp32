#pragma once
const char WEB_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="zh-Hant">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="theme-color" content="#103f36">
<title>借物所｜RFID 智慧借還箱</title>
<style>
:root {
  color-scheme: light;
  --bg: #f4f6f2; --paper: #fff; --ink: #172d27; --muted: #4f6259;
  --line: #dce5de; --accent: #145443; --deep: #103f36;
  --lime: #dbf3a7; --soft: #e9f3e9; --amber: #6d4715;
  --amber-bg: #fff0d8; --danger: #9a322b; --danger-bg: #fcecea;
  --radius: 18px;
}
* { box-sizing: border-box; }
body {
  margin: 0; background: var(--bg); color: var(--ink);
  font: 1rem/1.55 system-ui, "Microsoft JhengHei", "PingFang TC", sans-serif;
}
[hidden] { display: none !important; }
.wrap { width: min(100% - 32px, 72rem); margin-inline: auto; }
a { color: var(--accent); text-underline-offset: .25em; }
:focus-visible { outline: 3px solid #2764c5; outline-offset: 3px; }
.top { background: var(--paper); border-bottom: 1px solid var(--line); }
.top-inner {
  min-height: 72px; display: flex; align-items: center; justify-content: space-between;
  flex-wrap: wrap; gap: 8px 16px; padding-block: 12px;
}
.brand { display: flex; align-items: center; gap: 10px; font-weight: 800; }
.brand-mark {
  display: grid; place-items: center; inline-size: 36px; block-size: 36px;
  border-radius: 10px; background: var(--deep); color: var(--lime);
}
.badge, .chip {
  display: inline-flex; align-items: center; gap: 7px; max-width: 100%;
  padding: 4px 10px; border-radius: 999px; background: var(--soft);
  color: var(--accent); font-weight: 700; font-size: .8125rem; overflow-wrap: anywhere;
}
.badge::before { content: ""; width: 7px; height: 7px; flex: none; border-radius: 50%; background: currentColor; }
.badge[data-state="loading"], .chip.borrowed { color: var(--amber); background: var(--amber-bg); }
.badge[data-state="lost"], .chip.overdue { color: var(--danger); background: var(--danger-bg); }
main { padding-block: clamp(24px, 5vw, 56px) 28px; }
h1, h2, p { margin: 0; }
h1 { font-size: clamp(1.8rem, 4.5vw, 3rem); letter-spacing: -.035em; line-height: 1.2; }
h2 { font-size: 1.2rem; line-height: 1.35; }
.sub { margin-top: 8px; color: var(--muted); }
.overview { display: grid; gap: 16px; margin-block: 24px; }
.panel {
  min-width: 0; background: var(--paper); border: 1px solid var(--line);
  border-radius: var(--radius); padding: clamp(16px, 3vw, 24px);
  overflow-wrap: anywhere;
}
.operation { background: var(--deep); color: white; border-color: var(--deep); }
.operation :focus-visible { outline-color: var(--lime); }
.operation .sub { color: #d4e8dd; }
.operation-title { color: var(--lime); }
.operation-status { margin-top: 12px; font-size: clamp(1.3rem, 3.5vw, 1.875rem); font-weight: 800; line-height: 1.35; }
.operation-status[data-tone="warning"] { color: #ffe4aa; }
.session { margin-block: 8px 16px; color: #e7f4ec; }
.modes, .actions { display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 8px; }
.actions { margin-top: 8px; }
button, input { font: inherit; }
button {
  min-height: 48px; border: 1px solid #a6c6b7; border-radius: 10px;
  padding: 9px 6px; color: white; background: transparent; font-weight: 750;
  cursor: pointer; touch-action: manipulation;
}
button[aria-pressed="true"] { background: var(--lime); border-color: var(--lime); color: var(--deep); }
.actions button { color: #e7f4ec; font-weight: 550; border-color: transparent; text-decoration: underline; text-underline-offset: .25em; }
button:disabled { cursor: default; opacity: .68; }
button:active:enabled { filter: brightness(.85); }
@media (hover: hover) { button:hover:enabled { background: #255a4e; } button[aria-pressed="true"]:hover:enabled { background: #eefbd8; } }
.feedback { margin-top: 10px; color: #ffdfad; }
.summary-panel { display: flex; flex-direction: column; }
.summary {
  display: grid; grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 8px; margin-block: 12px 0;
}
.metric { background: var(--bg); border-radius: 12px; padding: 10px 12px; }
.metric dt { color: var(--muted); font-size: .875rem; }
.metric dd { margin: 0; font-size: clamp(1.5rem, 4vw, 2.3rem); font-weight: 800; font-variant-numeric: tabular-nums; line-height: 1.2; }
.metric.available { background: var(--soft); color: var(--accent); }
.metric.late dd { color: var(--danger); }
details { margin-top: 12px; }
details summary { cursor: pointer; min-height: 44px; padding-block: 10px; font-weight: 700; color: var(--accent); }
.tech { margin: 0; color: var(--muted); font-size: .875rem; }
.tools { display: grid; gap: 12px; }
.search { display: grid; gap: 4px; }
.search label { font-size: .875rem; font-weight: 700; }
.search input {
  width: 100%; min-width: 0; min-height: 48px; padding: 8px 12px; background: var(--paper);
  color: var(--ink); border: 1px solid #829b8d; border-radius: 10px;
}
.categories { display: flex; flex-wrap: wrap; gap: 8px; margin: 12px 0; }
.categories .chip { color: var(--ink); background: var(--bg); }
table { border-collapse: collapse; width: 100%; text-align: left; table-layout: fixed; }
th { background: var(--bg); color: var(--muted); font-size: .875rem; }
th, td { padding: 10px 8px; vertical-align: top; }
td { border-top: 1px solid var(--line); }
td:first-child, th:first-child { width: 32%; }
td small, .item-owner, .event-time { display: block; color: var(--muted); font-size: .875rem; }
.due { color: var(--danger); }
.empty { padding-block: 14px; color: var(--muted); }
.support { display: grid; gap: 16px; margin-top: 16px; }
.plain { padding: 0; list-style: none; margin: 8px 0 0; }
.plain li { padding-block: 10px; border-bottom: 1px solid var(--line); }
.plain li:last-child { border: 0; }
.member { display: flex; flex-wrap: wrap; justify-content: space-between; gap: 4px 12px; }
.member span { color: var(--muted); }
.event p { margin-block: 4px; }
footer { border-top: 1px solid var(--line); padding-block: 16px 24px; color: var(--muted); font-size: .875rem; }
@media (min-width: 44rem) {
  .tools { grid-template-columns: 1fr minmax(15rem, .55fr); align-items: end; }
  .overview { grid-template-columns: minmax(0, 1.35fr) minmax(0, 1fr); }
  .support { grid-template-columns: minmax(0, 1fr) minmax(0, 1fr); }
}
@media (max-width: 35rem) {
  table, tbody { display: block; }
  thead { position: absolute; width: 1px; height: 1px; overflow: hidden; clip-path: inset(50%); }
  tbody { display: grid; gap: 8px; }
  tbody tr {
    display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 6px 12px;
    border: 1px solid var(--line); border-radius: 12px; padding: 10px 12px;
  }
  td, td:first-child { display: block; width: auto; border: 0; padding: 0; }
  td:first-child { grid-column: 1 / -1; }
  td[data-label]::before { content: attr(data-label); display: block; color: var(--muted); font-size: .8125rem; }
}
</style>
</head>
<body>
<header class="top">
  <div class="wrap top-inner">
    <div class="brand"><span class="brand-mark" aria-hidden="true">借</span><span>借物所</span></div>
    <span id="connection" class="badge" data-state="loading">正在讀取裝置</span>
  </div>
</header>
<main class="wrap">
  <h1>智慧物品借還箱</h1>
  <p class="sub">選擇借出或歸還，先刷使用者卡，再刷物品卡。</p>
  <div class="overview">
    <section class="panel operation" aria-labelledby="operation-title">
      <h2 id="operation-title" class="operation-title">借還操作</h2>
      <p id="msg" class="operation-status" role="status" aria-atomic="true">正在連線…</p>
      <p id="session" class="session">目前模式：— · 使用者：—</p>
      <div class="modes" role="group" aria-label="借還模式">
        <button type="button" data-command="borrow" aria-pressed="false" disabled>借出模式</button>
        <button type="button" data-command="return" aria-pressed="false" disabled>歸還模式</button>
      </div>
      <div class="actions">
        <button type="button" data-command="clock" disabled>同步本機時間</button>
        <button type="button" data-command="cancel" disabled>結束操作</button>
      </div>
      <p id="feedback" class="feedback" role="status" hidden></p>
    </section>
    <section class="panel summary-panel" aria-labelledby="summary-title">
      <h2 id="summary-title">庫存總覽</h2>
      <dl class="summary">
        <div class="metric available"><dt>可借用</dt><dd id="available">—</dd></div>
        <div class="metric"><dt>借用中</dt><dd id="borrowed">—</dd></div>
        <div class="metric"><dt>登錄總數</dt><dd id="total">—</dd></div>
        <div class="metric late"><dt>已逾期</dt><dd id="overdue">—</dd></div>
      </dl>
      <details>
        <summary>裝置狀態</summary>
        <p id="hardware" class="tech">等待裝置資料。</p>
        <p id="last-uid" class="tech"></p>
      </details>
    </section>
  </div>
  <section class="panel" aria-labelledby="items-title">
    <div class="tools">
      <div><h2 id="items-title">物品清單</h2><p id="count" class="sub">等待裝置資料</p></div>
      <div class="search"><label for="search">搜尋物品</label><input id="search" type="search" placeholder="品名、分類、借用人或 UID"></div>
    </div>
    <div id="categories" class="categories" aria-label="各分類可借用數量"></div>
    <p id="items-empty" class="empty">連線後會顯示物品。</p>
    <table id="item-table" aria-labelledby="items-title" role="table" hidden>
      <thead role="rowgroup"><tr role="row"><th role="columnheader" scope="col">品名／UID</th><th role="columnheader" scope="col">分類</th><th role="columnheader" scope="col">狀態／借用人</th><th role="columnheader" scope="col">應還時間</th></tr></thead>
      <tbody id="items" role="rowgroup"></tbody>
    </table>
  </section>
  <div class="support">
    <section class="panel" aria-labelledby="events-title">
      <h2 id="events-title">最近借還</h2><p class="sub">顯示最近 20 筆成功紀錄。</p>
      <p id="events-empty" class="empty">尚無借還紀錄。</p><ul id="events" class="plain" hidden></ul>
    </section>
    <section class="panel" aria-labelledby="people-title">
      <h2 id="people-title">使用者額度</h2><p class="sub">已借件數／可借上限</p>
      <p id="people-empty" class="empty">尚無使用者資料。</p><ul id="people" class="plain" hidden></ul>
    </section>
  </div>
</main>
<footer class="wrap">ESP32 本機介面 · 使用時請保持連線至借還箱的 Wi-Fi。</footer>
<script>
'use strict';
const labels = {
  READY:'請刷使用者卡', LOCK_ERROR:'門鎖計時器異常，未解鎖',
  IDENTIFIED:'身分已確認，請刷物品卡', BORROWED:'借出成功', RETURNED:'歸還成功',
  UNKNOWN_CARD:'未登錄的卡片', UNKNOWN_ITEM:'找不到物品', NO_USER:'請先刷使用者卡',
  NOT_BORROWED:'物品目前未借出', WRONG_OWNER:'僅原借用人可歸還',
  UNAVAILABLE:'物品已被借走', QUOTA_REACHED:'借用額度已滿', SAVE_FAILED:'儲存失敗，操作未生效',
  STORAGE_ERROR:'儲存資料異常，已停止借還',
  REGISTERED:'登錄成功', MODE_CHANGED:'模式已切換，請刷使用者卡',
  CANCELLED:'已結束操作，可重新刷使用者卡', CLOCK_SET:'時間已同步',
};
const warnings = new Set(['LOCK_ERROR','UNKNOWN_CARD','UNKNOWN_ITEM','NO_USER','NOT_BORROWED',
  'WRONG_OWNER','UNAVAILABLE','QUOTA_REACHED','SAVE_FAILED','STORAGE_ERROR']);
const paths = {borrow:'/mode', return:'/mode', clock:'/clock', cancel:'/cancel'};
const $ = id => document.getElementById(id);
const buttons = Array.from(document.querySelectorAll('[data-command]'));
const esc = value => String(value ?? '').replace(/[&<>"']/g, c => ({
  '&':'&amp;', '<':'&lt;', '>':'&gt;', '"':'&quot;', "'":'&#39;',
})[c]);
const formatter = new Intl.DateTimeFormat('zh-TW', {
  timeZone:'Asia/Taipei', month:'numeric', day:'numeric', year:'numeric', hour:'2-digit', minute:'2-digit',
});
const time = epoch => formatter.format(new Date(epoch * 1000));
let data = null, online = false, pending = false, reading = null, lastView = '';
function setText(id, value) {
  if ($(id).textContent !== value) $(id).textContent = value;
}
function controls() {
  for (const button of buttons) button.disabled = !online || pending;
}
function feedback(message) {
  $('feedback').hidden = !message;
  setText('feedback', message);
}
function connection(isOnline) {
  online = isOnline;
  $('connection').dataset.state = online ? 'live' : 'lost';
  setText('connection', online ? '裝置已連線' : '裝置連線中斷');
  controls();
}
function setList(id, html) {
  $(id).innerHTML = html;
  $(id).hidden = !html;
  $(id + '-empty').hidden = Boolean(html);
}
function renderInventory() {
  if (!data) return;
  const {items, people, events} = data;
  const query = $('search').value.trim().toLowerCase();
  const now = Date.now() / 1000;
  const overdue = i => Boolean(i.borrower && i.due && i.due < now);
  const lateCount = items.filter(overdue).length;
  // Keep lists stable while polling, including when keyboard focus is elsewhere on the page.
  const signature = JSON.stringify([items, people, events, query, lateCount]);
  if (signature === lastView) return;
  lastView = signature;
  const owners = new Map(people.map(p => [p.uid, p.name]));
  const groups = new Map(), loans = new Map();
  for (const item of items) {
    const group = groups.get(item.category) || {available:0, total:0};
    group.total++;
    if (item.borrower) loans.set(item.borrower, (loans.get(item.borrower) || 0) + 1);
    else group.available++;
    groups.set(item.category, group);
  }
  const borrowed = items.filter(i => i.borrower).length;
  setText('available', String(items.length - borrowed));
  setText('borrowed', String(borrowed));
  setText('total', String(items.length));
  setText('overdue', String(lateCount));
  const matched = items.filter(i => [i.name, i.uid, i.category, owners.get(i.borrower) || '']
    .some(value => value.toLowerCase().includes(query)));
  setText('count', query ? '找到 ' + matched.length + ' 件' : '共 ' + items.length + ' 件物品');
  $('categories').innerHTML = Array.from(groups, ([name, g]) =>
    '<span class="chip">' + esc(name) + ' 可借 ' + g.available + '／' + g.total + '</span>').join('');
  $('items').innerHTML = matched.map(i => {
    const late = overdue(i), owner = owners.get(i.borrower) || i.borrower;
    const tag = late ? '已逾期' : i.borrower ? '借用中' : '可借用';
    const tone = late ? 'overdue' : i.borrower ? 'borrowed' : '';
    const due = i.borrower ? (i.due ? time(i.due) : '未設定') : '—';
    return '<tr role="row"><td role="cell"><strong>' + esc(i.name) + '</strong><small>' + esc(i.uid) + '</small></td>' +
      '<td role="cell" data-label="分類">' + esc(i.category) + '</td>' +
      '<td role="cell" data-label="狀態"><span class="chip ' + tone + '">' + tag + '</span>' +
      (i.borrower ? '<span class="item-owner">' + esc(owner) + '</span>' : '') + '</td>' +
      '<td role="cell" data-label="應還時間" class="' + (late ? 'due' : '') + '">' + esc(due) + '</td></tr>';
  }).join('');
  $('item-table').hidden = !matched.length;
  $('items-empty').hidden = Boolean(matched.length);
  setText('items-empty', items.length ? '找不到符合的物品。' : '尚未登錄物品。');
  setList('people', people.map(p => '<li class="member"><strong>' + esc(p.name) +
    '</strong><span>' + (loans.get(p.uid) || 0) + '／' + p.quota + ' 件</span></li>').join(''));
  setList('events', events.slice().reverse().map(e =>
    '<li class="event"><span class="chip ' + (e.action === 'BORROWED' ? 'borrowed' : '') + '">' +
    esc(labels[e.action] || e.action) + '</span><p><strong>' + esc(e.item) + '</strong> · ' + esc(e.user) +
    '</p><small class="event-time">' + esc(e.at ? time(e.at) : '開機後 ' + e.uptime + ' 秒（未校時）') +
    '</small></li>').join(''));
}
function render(d) {
  data = d;
  const message = d.status === 'IDENTIFIED' && d.unlockOutput ? '身分已確認，請開門並刷物品卡' :
    labels[d.status] || '請依借還流程刷卡';
  setText('msg', message);
  $('msg').dataset.tone = warnings.has(d.status) ? 'warning' : '';
  setText('session', '目前模式：' + (d.returning ? '歸還' : '借出') + ' · 使用者：' + (d.activeName || '尚未辨識'));
  setText('hardware', '讀卡器：' + (d.readerOk ? '已偵測' : '未偵測') +
    ' · 時間：' + (d.clockOk ? '已同步' : '未同步') +
    ' · 解鎖輸出：' + (d.relayEnabled ? (d.unlockOutput ? '開啟' : '關閉') : '未啟用'));
  setText('last-uid', '最後讀到的 UID：' + (d.lastUid || '—'));
  for (const button of buttons) {
    if (button.hasAttribute('aria-pressed')) {
      button.setAttribute('aria-pressed', String(button.dataset.command === (d.returning ? 'return' : 'borrow')));
    }
  }
  renderInventory();
}
async function request(path, options) {
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 5000);
  try {
    const response = await fetch(path, {...options, cache:'no-store', signal:controller.signal});
    if (!response.ok) throw Error('HTTP ' + response.status);
    return path === '/api/state' ? await response.json() : undefined;
  } finally {
    clearTimeout(timeout);
  }
}
async function refresh() {
  try {
    render(await request('/api/state'));
    connection(true);
    return true;
  } catch {
    connection(false);
    setText('msg', data ? '連線中斷，目前顯示上次庫存' : '讀不到裝置，請確認 Wi-Fi');
    $('msg').dataset.tone = 'warning';
    return false;
  }
}
async function poll() {
  if (pending || reading) return;
  reading = refresh();
  try { await reading; } finally { reading = null; }
}
async function command(button) {
  if (pending || !online) return;
  const cmd = button.dataset.command;
  const body = cmd === 'clock' ? 'epoch=' + Math.floor(Date.now() / 1000) :
    cmd === 'cancel' ? '' : 'value=' + cmd;
  pending = true;
  controls();
  feedback('處理中…');
  try {
    if (reading) await reading;
    if (!online) throw Error('offline');
    await request(paths[cmd], {
      method:'POST',
      headers:{'Content-Type':'application/x-www-form-urlencoded', 'X-Requested-With':'RFID'},
      body,
    });
    feedback(await refresh() ? '' : '操作已送出，請等連線恢復後確認結果。');
  } catch {
    feedback('未能確認操作。請確認 Wi-Fi；校時時也請確認手機或電腦日期正確。');
  } finally {
    pending = false;
    controls();
  }
}
$('search').addEventListener('input', renderInventory);
for (const button of buttons) button.addEventListener('click', () => command(button));
poll();
setInterval(poll, 1500);
</script>
</body>
</html>)HTML";
