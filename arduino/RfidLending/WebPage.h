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
main { padding-block: clamp(16px, 3vw, 32px) 28px; }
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
.operation-status { margin-top: 12px; font-size: clamp(1.5rem, 4vw, 2.35rem); font-weight: 800; line-height: 1.3; }
.operation-status[data-tone="warning"] { color: #ffe4aa; }
.session { margin-block: 8px 16px; color: #e7f4ec; }
.countdown { margin-bottom: 12px; padding: 8px 12px; border: 1px solid #a6c6b7; border-radius: 10px; color: #fff; font-size: clamp(1rem, 2.4vw, 1.5rem); font-weight: 750; font-variant-numeric: tabular-nums; }
.countdown[data-urgent="true"] { background: #ffe4aa; color: #432b0b; }
.modes, .actions { display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 8px; }
.actions { margin-top: 8px; }
button, input { font: inherit; }
button {
  min-height: 48px; border: 1px solid #a6c6b7; border-radius: 10px;
  padding: 9px 6px; color: white; background: transparent; font-weight: 750;
  cursor: pointer; touch-action: manipulation;
}
button[aria-pressed="true"] { background: var(--lime); border-color: var(--lime); color: var(--deep); }
.modes button { min-height: 56px; font: 750 1.125rem/1.25 system-ui, sans-serif; }
.actions button { color: #e7f4ec; font-weight: 550; border-color: transparent; text-decoration: underline; text-underline-offset: .25em; }
button:disabled { cursor: default; opacity: .68; }
button:active:enabled { filter: brightness(.85); }
@media (hover: hover) { .operation button:hover:enabled { background: #255a4e; } .operation button[aria-pressed="true"]:hover:enabled { background: #eefbd8; } }
.feedback { margin-top: 10px; color: #ffdfad; }
.connection-button { border: 0; min-height: 44px; }
.connection-button:hover:enabled { background: var(--soft); }
.admin { margin-top: 16px; }
.admin form { display: grid; gap: 12px; margin-top: 16px; max-width: 32rem; }
.admin label { display: grid; gap: 4px; font-weight: 700; min-width: 0; }
.admin input, .admin select { min-height: 44px; width: 100%; border: 1px solid #829b8d; border-radius: 8px; padding: 8px; font: inherit; background: white; color: var(--ink); }
.admin button { background: var(--accent); color: white; padding-inline: 14px; }
.admin p { overflow-wrap: anywhere; }
.admin-actions { display: flex; flex-wrap: wrap; gap: 8px; margin-block: 12px; }
.admin .danger-button { background: var(--danger); }
.admin .quiet-button { background: var(--soft); color: var(--accent); border-color: #829b8d; }
.admin output { min-height: 1.6em; font-variant-numeric: tabular-nums; }
.wifi-settings { margin-block: 16px; }
.wifi-settings form { margin-block: 12px; }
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
    <button type="button" id="connection" class="badge connection-button" data-state="loading" aria-controls="card-admin" aria-expanded="false">正在連線</button>
  </div>
</header>
<main class="wrap">
  <h1>智慧物品借還箱</h1>
  <p class="sub">選擇借出或歸還模式，再刷使用者卡。</p>
  <div class="overview">
    <section class="panel operation" aria-labelledby="operation-title">
      <h2 id="operation-title" class="operation-title">借還操作</h2>
      <p id="msg" class="operation-status" role="status" aria-atomic="true">正在連線…</p>
      <p id="session" class="session">目前模式：—</p>
      <p id="countdown" class="countdown" role="timer" hidden></p>
      <div class="modes" role="group" aria-label="借還模式">
        <button type="button" data-command="borrow" aria-pressed="false" disabled>借出模式</button>
        <button type="button" data-command="return" aria-pressed="false" disabled>歸還模式</button>
      </div>
      <div class="actions">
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
    </section>
  </div>
  <section class="panel" aria-labelledby="items-title">
    <div class="tools">
      <div><h2 id="items-title">物品清單</h2><p id="count" class="sub">等待裝置資料</p></div>
      <div class="search"><label for="search">搜尋物品</label><input id="search" type="search" placeholder="品名或分類"></div>
    </div>
    <div id="categories" class="categories" aria-label="各分類可借用數量"></div>
    <p id="items-empty" class="empty">連線後會顯示物品。</p>
    <table id="item-table" aria-labelledby="items-title" role="table" hidden>
      <thead role="rowgroup"><tr role="row"><th role="columnheader" scope="col">品名</th><th role="columnheader" scope="col">分類</th><th role="columnheader" scope="col">狀態</th></tr></thead>
      <tbody id="items" role="rowgroup"></tbody>
    </table>
  </section>
  <section class="panel admin" id="card-admin" aria-labelledby="admin-title" hidden>
    <h2 id="admin-title">借還箱管理</h2>
    <details>
      <summary>裝置狀態</summary>
      <p id="hardware" class="tech">等待裝置資料。</p>
      <p id="last-uid" class="tech"></p>
      <div class="admin-actions"><button type="button" data-command="clock" disabled>同步本機時間</button></div>
    </details>
    <details class="wifi-settings" id="wifi-settings">
    <summary>設定借還箱 Wi-Fi</summary>
    <p id="wifi-status" class="sub" role="status">正在讀取 Wi-Fi 狀態…</p>
    <div class="admin-actions">
      <button type="button" id="wifi-scan">掃描附近 Wi-Fi</button>
    </div>
    <form id="wifi-form">
      <label id="wifi-results-row" hidden>附近的 Wi-Fi<select id="wifi-results"><option value="">選擇網路</option></select></label>
      <label>2.4 GHz Wi-Fi 名稱<input id="wifi-ssid" required maxlength="32" spellcheck="false" autocapitalize="none" autocomplete="off"></label>
      <label>Wi-Fi 密碼<input id="wifi-password" type="password" maxlength="63" autocomplete="new-password"></label>
      <p class="sub">找不到網路時可直接輸入名稱。開放網路的密碼可留空。</p>
      <button type="submit" id="wifi-join">連線並儲存</button>
    </form>
    <p id="wifi-feedback" class="sub" role="status"></p>
  </details>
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
    <h3>RFID 卡片管理</h3>
    <p class="sub">刷卡讀取 UID 後新增，或從清單選卡編輯。讀取 UID 時會暫停一般借還掃描。</p>
    <div class="admin-actions">
      <button type="button" id="admin-capture">刷卡取得 UID</button>
      <button type="button" id="admin-stop" class="quiet-button" hidden>取消讀取</button>
    </div>
    <p id="capture-feedback" class="sub" role="status"></p>
    <form id="card-form">
      <label>已登錄卡片<select id="admin-card"></select></label>
      <label id="admin-uid-row" hidden>新卡 UID<output id="admin-uid"></output></label>
      <label id="admin-kind-row" hidden>卡片用途<select id="admin-kind"><option value="item">物品卡</option><option value="user">使用者卡</option></select></label>
      <label>名稱<input id="admin-name" required maxlength="48"></label>
      <label id="admin-category-row">物品分類<input id="admin-category" maxlength="48"></label>
      <label id="admin-quota-row" hidden>使用者借用額度<input id="admin-quota" type="number" min="1" max="20" step="1"></label>
      <label id="admin-loan-hours-row" hidden>借用期限（小時）
        <input id="admin-loan-hours" type="number" min="1" max="8760" step="1" aria-describedby="admin-loan-hours-help">
        <small id="admin-loan-hours-help">下次借出起生效，24 小時為 1 天。</small>
      </label>
      <label id="admin-due-row" hidden>本次應還時間
        <input id="admin-due" type="datetime-local" aria-describedby="admin-due-help">
        <small id="admin-due-help">使用目前手機或電腦的時區。</small>
      </label>
      <div class="admin-actions">
        <button type="submit" id="admin-save" disabled>儲存修改</button>
        <button type="button" id="admin-delete" class="danger-button" disabled>刪除卡片</button>
      </div>
    </form>
    <p id="admin-feedback" class="sub" role="status"></p>
    <form id="strip-form">
      <h3>WS2812B 燈條</h3>
      <p id="strip-state" class="sub"></p>
      <label>燈珠顆數<input id="strip-count" type="number" min="1" max="1000" step="1" required></label>
      <button type="submit" id="strip-save">儲存燈條顆數</button>
    </form>
    <p id="strip-feedback" class="sub" role="status"></p>
    <button type="button" id="admin-close">關閉管理</button>
  </section>
</main>
<footer class="wrap">ESP32 本機介面 · 使用時請保持連線至借還箱的 Wi-Fi。</footer>
<script>
'use strict';
const labels = {
  READY:'請刷使用者卡', LOCK_ERROR:'門鎖計時器異常，未解鎖',
  DOOR_ALARM:'門被強制開啟！請刷已登錄的使用者卡解除警報',
  DOOR_HELD_ALARM:'箱門開啟逾時，請關門解除警報',
  DOOR_CLOSE_WARNING:'請關門',
  DOOR_LOCKED:'箱門已關閉，本次操作已結束',
  DOOR_CLOSE_REQUIRED:'請先關門，再刷使用者卡',
  DOOR_ALARM_CLEARED:'警報已解除，請刷使用者卡',
  IDENTIFIED:'身分已確認，請刷物品卡', BORROWED:'借出成功', RETURNED:'歸還成功',
  UNKNOWN_CARD:'未登錄的卡片', UNKNOWN_ITEM:'找不到物品', NO_USER:'請先刷使用者卡',
  PAIRING_NEEDS_USER_CARD:'App 綁定請刷已登錄的使用者卡', PAIRING_CARD_SENT:'使用者卡已讀取，請查看 App',
  NOT_BORROWED:'物品目前未借出', WRONG_OWNER:'僅原借用人可歸還',
  UNAVAILABLE:'物品已被借走', QUOTA_REACHED:'借用額度已滿', SAVE_FAILED:'儲存失敗，操作未生效',
  STORAGE_ERROR:'儲存資料異常，已停止借還',
  REGISTERED:'登錄成功', MODE_CHANGED:'模式已切換，請刷使用者卡',
  CANCELLED:'已結束操作，可重新刷使用者卡', TIMEOUT:'等待物品卡逾時，請重新刷使用者卡', CLOCK_SET:'時間已同步', DELETED:'已刪除卡片，請刷使用者卡',
};
const warnings = new Set(['LOCK_ERROR','UNKNOWN_CARD','UNKNOWN_ITEM','NO_USER','NOT_BORROWED',
  'WRONG_OWNER','UNAVAILABLE','QUOTA_REACHED','SAVE_FAILED','STORAGE_ERROR','TIMEOUT',
  'DOOR_ALARM','DOOR_HELD_ALARM','DOOR_CLOSE_WARNING','DOOR_CLOSE_REQUIRED']);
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
let sessionDeadline = 0;
let doorDeadline = 0;
const autoClockIntervalMs = 30 * 60 * 1000;
const autoClockRetryMs = 60 * 1000;
let nextAutoClockAt = 0, lastClockOk = null;
function updateCountdown() {
  const timer = $('countdown');
  timer.hidden = !online || (!doorDeadline && !sessionDeadline);
  if (timer.hidden) return;
  const now = performance.now();
  const seconds = Math.max(0, Math.ceil((sessionDeadline - now) / 1000));
  const doorSeconds = Math.max(0, Math.ceil((doorDeadline - now) / 1000));
  const cardText = sessionDeadline && seconds ? '刷物品卡剩 ' + seconds + ' 秒' : '';
  if (doorDeadline) {
    timer.dataset.urgent = String(doorSeconds <= 5);
    const doorText = doorSeconds ? (doorSeconds <= 5 ? '請關門 · 剩 ' : '關門倒數 · 剩 ') + doorSeconds + ' 秒' : '請立即關門';
    setText('countdown', cardText ? doorText + '｜' + cardText : doorText);
  } else {
    timer.dataset.urgent = String(seconds <= 3);
    setText('countdown', cardText || '刷物品卡時間已到');
  }
}
function setText(id, value) {
  if ($(id).textContent !== value) $(id).textContent = value;
}
function controls() {
  const doorBusy = data?.doorOpen || ['DOOR_ALARM', 'DOOR_HELD_ALARM', 'DOOR_CLOSE_REQUIRED'].includes(data?.status);
  for (const button of buttons) {
    const mode = button.dataset.command === 'borrow' || button.dataset.command === 'return';
    button.disabled = !online || pending || data?.captureRemainingMs > 0 || (mode && doorBusy);
  }
  const blocked = !online || pending;
  $('admin-save').disabled = blocked || captureWaiting || !(newCardUid || $('admin-card').value);
  $('admin-delete').disabled = blocked || captureWaiting || !($('admin-card').value && !newCardUid);
  $('admin-capture').disabled = blocked || doorBusy || captureWaiting || data?.captureRemainingMs > 0 || !data?.readerOk;
  $('admin-stop').disabled = blocked;
  $('strip-save').disabled = blocked;
}
function feedback(message) {
  $('feedback').hidden = !message;
  setText('feedback', message);
}
function connection(isOnline) {
  online = isOnline;
  $('connection').dataset.state = online ? 'live' : 'lost';
  setText('connection', online ? '裝置已連線' : '正在重新連線');
  controls();
}
function showConnectionLost() {
  connection(false);
  sessionDeadline = 0;
  doorDeadline = 0;
  updateCountdown();
  setText('msg', '裝置斷線，正在自動重連');
  setText('session', data ? '下方顯示上次讀取的庫存' : '請保持連線至借還箱的 Wi-Fi');
  $('msg').dataset.tone = 'warning';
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
  const showAdmin = !$('card-admin').hidden;
  const signature = JSON.stringify([items, showAdmin ? [people, events] : null, query, lateCount]);
  if (signature === lastView) return;
  lastView = signature;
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
  const matched = items.filter(i => [i.name, i.category]
    .some(value => value.toLowerCase().includes(query)));
  setText('count', query ? '找到 ' + matched.length + ' 件' : '共 ' + items.length + ' 件物品');
  $('categories').innerHTML = Array.from(groups, ([name, g]) =>
    '<span class="chip">' + esc(name) + ' 可借 ' + g.available + '／' + g.total + '</span>').join('');
  $('items').innerHTML = matched.map(i => {
    const late = overdue(i);
    const tag = late ? '已逾期' : i.borrower ? '借用中' : '可借用';
    const tone = late ? 'overdue' : i.borrower ? 'borrowed' : '';
    return '<tr role="row"><td role="cell"><strong>' + esc(i.name) + '</strong></td>' +
      '<td role="cell" data-label="分類">' + esc(i.category) + '</td>' +
      '<td role="cell" data-label="狀態"><span class="chip ' + tone + '">' + tag + '</span></td></tr>';
  }).join('');
  $('item-table').hidden = !matched.length;
  $('items-empty').hidden = Boolean(matched.length);
  setText('items-empty', items.length ? '找不到符合的物品。' : '尚未登錄物品。');
  if (!showAdmin) {
    setList('people', '');
    setList('events', '');
    return;
  }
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
  setText('strip-state', '目前使用 ' + d.pixelCount + ' 顆' +
    (d.savedPixelCount !== d.pixelCount ? ' · 已設定 ' + d.savedPixelCount + ' 顆，重啟後生效' : ''));
  updateCapture(d);
  sessionDeadline = d.sessionRemainingMs > 0 && !(d.unlockOutput && d.doorOpen === false)
    ? performance.now() + d.sessionRemainingMs : 0;
  doorDeadline = d.doorOpen && (d.doorRemainingMs > 0 || d.status === 'DOOR_CLOSE_WARNING')
    ? performance.now() + (d.doorRemainingMs || 0) : 0;
  const message = d.captureRemainingMs > 0 ? '正在讀取登錄用卡片' :
    d.status === 'IDENTIFIED' && d.unlockOutput && !d.doorOpen ? '身分已確認，請開門' :
    d.status === 'IDENTIFIED' && d.doorOpen ? '要登記借還請刷物品卡，也可直接關門' :
    labels[d.status] || '請依借還流程刷卡';
  setText('msg', message);
  $('msg').dataset.tone = warnings.has(d.status) ? 'warning' : '';
  setText('session', '目前模式：' + (d.returning ? '歸還' : '借出') +
    (typeof d.doorOpen === 'boolean' ? ' · 箱門' + (d.doorOpen ? '已開啟' : '已關閉') : ''));
  setText('hardware', '讀卡器：' + (d.readerOk ? '已偵測' : '未偵測') +
    ' · 時間：' + (d.clockOk ? '已同步' : '等待校時') +
    ' · 解鎖輸出：' + (d.relayEnabled ? (d.unlockOutput ? '開啟' : '關閉') : '未啟用') +
    (typeof d.doorOpen === 'boolean' ? ' · 箱門：' + (d.doorOpen ? '已開啟' : '已關閉') : ''));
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
  const timeout = setTimeout(() => controller.abort(), path === '/api/state' ? 3000 : 5000);
  try {
    const response = await fetch(path, {...options, cache:'no-store', signal:controller.signal});
    if (path.startsWith('/api/admin/') || path.startsWith('/api/wifi/')) {
      const message = await response.text();
      if (!response.ok) throw Error(message || ('HTTP ' + response.status));
      return message;
    }
    if (!response.ok) throw Error('HTTP ' + response.status);
    return path === '/api/state' || path === '/api/wifi' ? await response.json() : undefined;
  } finally {
    clearTimeout(timeout);
  }
}
async function refresh() {
  try {
    const reconnecting = !online;
    render(await request('/api/state'));
    connection(true);
    if (reconnecting && !$('feedback').hidden) feedback('已重新連線，請確認目前模式與裝置狀態。');
    updateCountdown();
    return true;
  } catch {
    showConnectionLost();
    return false;
  }
}
async function refreshAndSyncClock() {
  if (!await refresh()) return;
  const now = performance.now();
  if (lastClockOk && !data.clockOk) nextAutoClockAt = now;
  lastClockOk = data.clockOk;
  if (data.clockOk || pending || data.sessionRemainingMs > 0 || data.unlockOutput ||
      data.captureRemainingMs > 0 || now < nextAutoClockAt) return;
  try {
    await sendClock(true);
    lastClockOk = true;
    nextAutoClockAt = performance.now() + autoClockIntervalMs;
  } catch {
    nextAutoClockAt = performance.now() + autoClockRetryMs;
  }
}
function sendClock(automatic) {
  const body = 'epoch=' + Math.floor(Date.now() / 1000) + (automatic ? '&automatic=1' : '');
  return request(paths.clock, {
    method: 'POST',
    headers: {'Content-Type': 'application/x-www-form-urlencoded', 'X-Requested-With': 'RFID'},
    body,
  });
}
async function poll() {
  if (pending || reading) return;
  reading = refreshAndSyncClock();
  try { await reading; } finally { reading = null; }
}
async function command(button) {
  if (pending || !online) return;
  const cmd = button.dataset.command;
  const body = cmd === 'cancel' ? '' : 'value=' + cmd;
  pending = true;
  controls();
  feedback('處理中…');
  try {
    if (reading) await reading;
    if (!online) throw Error('offline');
    if (cmd === 'clock') {
      await sendClock(false);
      lastClockOk = true;
      nextAutoClockAt = performance.now() + autoClockIntervalMs;
    } else await request(paths[cmd], {
      method:'POST',
      headers:{'Content-Type':'application/x-www-form-urlencoded', 'X-Requested-With':'RFID'},
      body,
    });
    feedback(await refresh() ? '' : '操作已送出，請等連線恢復後確認結果。');
  } catch {
    const reachable = await refresh();
    feedback(reachable ? '未能確認操作，請查看目前裝置狀態。' : '未能確認操作，重連後請查看目前模式。');
  } finally {
    pending = false;
    controls();
  }
}
$('search').addEventListener('input', renderInventory);
let adminTaps = 0, lastAdminTap = 0;
let newCardUid = '', captureWaiting = false;
let dueEdit = null;

function localDateTime(timestamp) {
  if (!timestamp) return '';
  const date = new Date(timestamp * 1000);
  const local = new Date(date.getTime() - date.getTimezoneOffset() * 60000);
  return local.toISOString().slice(0, 16);
}

function fillCardList(selected = '') {
  const select = $('admin-card');
  select.replaceChildren(new Option('選擇已登錄的卡片', ''));
  for (const [kind, cards] of [['物品', data.items], ['使用者', data.people]]) {
    for (const card of cards) select.add(new Option(kind + ' · ' + card.name + ' · ' + card.uid, card.uid));
  }
  select.value = selected;
}
function showCardFields(reset = true) {
  const uid = $('admin-card').value;
  const item = data.items.find(card => card.uid === uid);
  const person = data.people.find(card => card.uid === uid);
  const adding = Boolean(newCardUid);
  const showCategory = adding ? $('admin-kind').value === 'item' : Boolean(item);
  const showQuota = adding ? !showCategory : Boolean(person);
  const showDue = !adding && Boolean(item?.borrower);
  if (reset) {
    $('admin-name').value = (item || person)?.name || '';
    $('admin-category').value = item?.category || '';
    $('admin-quota').value = person?.quota ?? (adding ? 3 : '');
    $('admin-loan-hours').value = person?.loanHours ?? 168;
    const currentDue = localDateTime(item?.due);
    $('admin-due').value = currentDue;
    dueEdit = showDue ? { value: currentDue, borrower: item.borrower, previousDue: item.due } : null;
  }
  $('admin-uid-row').hidden = !adding;
  $('admin-kind-row').hidden = !adding;
  setText('admin-uid', newCardUid);
  $('admin-category-row').hidden = !showCategory;
  $('admin-category').disabled = !showCategory;
  $('admin-category').required = showCategory;
  $('admin-quota-row').hidden = !showQuota;
  $('admin-quota').disabled = !showQuota;
  $('admin-quota').required = showQuota;
  $('admin-loan-hours-row').hidden = !showQuota;
  $('admin-loan-hours').disabled = !showQuota;
  $('admin-loan-hours').required = showQuota;
  $('admin-due-row').hidden = !showDue;
  $('admin-due').disabled = !showDue;
  setText('admin-save', adding ? '新增卡片' : '儲存修改');
  controls();
}
function openCardAdmin() {
  newCardUid = '';
  fillCardList();
  showCardFields();
  $('strip-count').value = data.savedPixelCount ?? '';
  for (const id of ['strip-feedback', 'capture-feedback', 'admin-feedback']) setText(id, '');
  $('card-admin').hidden = false;
  renderInventory();
  $('connection').setAttribute('aria-expanded', 'true');
  $('admin-capture').focus();
}
function updateCapture(d) {
  const remaining = Math.ceil((d.captureRemainingMs || 0) / 1000);
  $('admin-stop').hidden = !remaining;
  if ($('card-admin').hidden) return;
  if (remaining) {
    setText('capture-feedback', '請刷一張 RFID 卡 · 剩 ' + remaining + ' 秒');
    return;
  }
  if (!captureWaiting) return;
  captureWaiting = false;
  const uid = d.capturedUid || '';
  if (!uid) {
    setText('capture-feedback', '讀取時間已到，可再按一次「刷卡取得 UID」。');
    controls();
    return;
  }
  const exists = d.items.some(card => card.uid === uid) || d.people.some(card => card.uid === uid);
  newCardUid = exists ? '' : uid;
  fillCardList(exists ? uid : '');
  showCardFields();
  setText('capture-feedback', exists ? '這張卡已登錄，已選取供編輯。' : '已取得 UID，請選擇用途並填寫資料。');
}
async function adminPost(path, fields, feedbackId, onSaved) {
  if (pending || !online) return;
  pending = true;
  controls();
  setText(feedbackId, '處理中…');
  try {
    if (reading) await reading;
    if (!online) throw Error('裝置連線已中斷。');
    const message = await request(path, {
      method: 'POST', headers: {'X-Requested-With': 'RFID'}, body: new URLSearchParams(fields),
    });
    if (path === '/api/admin/capture' && fields.action === 'start') captureWaiting = true;
    const refreshed = await refresh();
    if (onSaved) onSaved(refreshed);
    if (path !== '/api/admin/capture' || fields.action !== 'start' || !refreshed) {
      setText(feedbackId, refreshed ? message : message + ' 請重新連線確認畫面。');
    }
  } catch (error) {
    if (path === '/api/admin/capture' && fields.action === 'start') captureWaiting = false;
    setText(feedbackId, error.message || '操作未完成，請確認連線。');
  } finally {
    pending = false;
    controls();
  }
}
$('connection').addEventListener('click', () => {
  if (!online || !data || !$('card-admin').hidden) return;
  const now = performance.now();
  if (now - lastAdminTap > 1800) adminTaps = 0;
  lastAdminTap = now;
  if (++adminTaps === 5) {
    adminTaps = 0;
    openCardAdmin();
  }
});
$('admin-close').addEventListener('click', async () => {
  if (pending) return;
  if (captureWaiting || data?.captureRemainingMs > 0) {
    await adminPost('/api/admin/capture', {action:'cancel'}, 'capture-feedback');
  }
  captureWaiting = false;
  $('card-admin').hidden = true;
  $('wifi-settings').open = false;
  $('wifi-password').value = '';
  renderInventory();
  $('connection').setAttribute('aria-expanded', 'false');
  $('connection').focus();
});
$('admin-card').addEventListener('change', () => {
  newCardUid = '';
  showCardFields();
  setText('admin-feedback', '');
});
$('admin-kind').addEventListener('change', () => showCardFields(false));
$('admin-capture').addEventListener('click', () => {
  if (pending || !online) return;
  newCardUid = '';
  $('admin-card').value = '';
  showCardFields();
  setText('admin-feedback', '');
  adminPost('/api/admin/capture', {action:'start'}, 'capture-feedback');
});
$('admin-stop').addEventListener('click', () => {
  captureWaiting = false;
  adminPost('/api/admin/capture', {action:'cancel'}, 'capture-feedback');
});
$('strip-form').addEventListener('submit', event => {
  event.preventDefault();
  adminPost('/api/admin/strip', {count: $('strip-count').value}, 'strip-feedback');
});
$('card-form').addEventListener('submit', event => {
  event.preventDefault();
  if (captureWaiting) return;
  const uid = newCardUid || $('admin-card').value;
  if (!uid) return;
  const fields = {
    action: newCardUid ? 'add' : 'edit', uid, kind: $('admin-kind').value,
    name: $('admin-name').value, category: $('admin-category').value, quota: $('admin-quota').value,
  };
  if (!$('admin-loan-hours').disabled) fields.loanHours = $('admin-loan-hours').value;
  if (!$('admin-due').disabled && dueEdit && $('admin-due').value !== dueEdit.value) {
    const due = new Date($('admin-due').value).getTime() / 1000;
    if (!Number.isSafeInteger(due) || due < 1704067200 || due > 4102444800) {
      setText('admin-feedback', '請選擇有效的應還日期和時間。');
      return;
    }
    fields.due = due;
    fields.borrower = dueEdit.borrower;
    fields.previousDue = dueEdit.previousDue;
  }
  adminPost('/api/admin/card', fields, 'admin-feedback', refreshed => {
    newCardUid = '';
    fillCardList(refreshed ? uid : '');
    showCardFields();
  });
});
$('admin-delete').addEventListener('click', () => {
  if (!online || pending || captureWaiting || newCardUid) return;
  const select = $('admin-card');
  if (!select.value || !window.confirm('確定刪除「' + select.selectedOptions[0].text + '」？歷史借還紀錄會保留。')) return;
  adminPost('/api/admin/card', {action:'delete', uid:select.value}, 'admin-feedback', () => {
    fillCardList();
    showCardFields();
  });
});
let wifiBusy = false, wifiReading = false, wifiConnecting = false, wifiScanning = false;
let wifiResultsKey = '', wifiGeneration = 0, routerConnected = false;
function wifiControls() {
  $('wifi-scan').disabled = wifiBusy || wifiConnecting || wifiScanning;
  $('wifi-join').disabled = wifiBusy || wifiConnecting || wifiScanning;
}
async function refreshWiFi() {
  if (!$('wifi-settings').open || wifiReading || wifiBusy) return;
  wifiReading = true;
  const generation = wifiGeneration;
  try {
    const state = await request('/api/wifi');
    if (generation !== wifiGeneration) return;
    const scanFinished = wifiScanning && !state.scanning;
    wifiConnecting = state.connecting;
    wifiScanning = state.scanning;
    routerConnected = state.connected;
    const message = state.scanning ? '正在掃描附近 Wi-Fi…' : state.message;
    setText('wifi-status', state.ssid && (state.connected || state.connecting) ?
      message + '（' + state.ssid + '）' : message);
    const key = JSON.stringify(state.networks);
    if (key !== wifiResultsKey) {
      wifiResultsKey = key;
      $('wifi-results').replaceChildren(new Option('選擇網路', ''));
      for (const ssid of state.networks) $('wifi-results').add(new Option(ssid, ssid));
    }
    $('wifi-results-row').hidden = state.networks.length === 0;
    if (scanFinished && !state.networks.length) {
      setText('wifi-feedback', '沒有掃描結果，可以直接輸入 Wi-Fi 名稱。');
    }
  } catch {
    if (generation === wifiGeneration) {
      setText('wifi-status', routerConnected ? '路由器先前已連線。請確認箱上面板仍連著借還箱熱點。' :
        '設定頁暫時連不上，請確認手機仍連著借還箱熱點。');
    }
  } finally {
    wifiReading = false;
    wifiControls();
  }
}
async function postWiFi(path, fields) {
  if (wifiBusy || wifiConnecting || wifiScanning) return;
  wifiBusy = true;
  ++wifiGeneration;
  wifiControls();
  try {
    const message = await request(path, {
      method:'POST', headers:{'X-Requested-With':'RFID'}, body:new URLSearchParams(fields),
    });
    if (path.endsWith('/connect')) {
      $('wifi-password').value = '';
      wifiConnecting = true;
      routerConnected = false;
    } else {
      wifiScanning = true;
    }
    setText('wifi-status', message);
    setText('wifi-feedback', '');
  } catch (error) {
    setText('wifi-feedback', error.message || '設定未送出，請再試。');
  } finally {
    wifiBusy = false;
    wifiControls();
  }
}
$('wifi-settings').addEventListener('toggle', refreshWiFi);
$('wifi-scan').addEventListener('click', () => postWiFi('/api/wifi/scan', {}));
$('wifi-results').addEventListener('change', () => {
  if ($('wifi-results').value) $('wifi-ssid').value = $('wifi-results').value;
});
$('wifi-form').addEventListener('submit', event => {
  event.preventDefault();
  postWiFi('/api/wifi/connect', {ssid:$('wifi-ssid').value, password:$('wifi-password').value});
});
for (const button of buttons) button.addEventListener('click', () => command(button));
window.addEventListener('online', poll);
window.addEventListener('pageshow', poll);
document.addEventListener('visibilitychange', () => {
  if (!document.hidden) poll();
});
poll();
setInterval(poll, 1500);
setInterval(refreshWiFi, 1700);
setInterval(updateCountdown, 200);
</script>
</body>
</html>)HTML";
