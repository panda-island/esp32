import { createServer } from "node:http";
import { readFileSync } from "node:fs";
import { performance } from "node:perf_hooks";

const root = new URL("../", import.meta.url);
const source = readFileSync(new URL("include/WebPage.h", root), "utf8");
const panel = source.split('R"HTML(')[1].split(')HTML"')[0];
const config = readFileSync(new URL("include/Config.h", root), "utf8");
const setting = name => Number(config.match(new RegExp(`\\b${name}\\s*=\\s*(\\d+)`))[1]);
const times = {
    relay: setting("RELAY_MS"), door: setting("DOOR_OPEN_MS"),
    warning: setting("DOOR_WARNING_MS"), grace: setting("DOOR_ALARM_DELAY_MS"), alarm: setting("DOOR_ALARM_MS"),
    message: setting("IDLE_MESSAGE_MS")
};
const epoch = () => Math.floor(Date.now() / 1000);
const now = () => performance.now() + timeOffset;
let timeOffset = 0;
let box = freshBox();

function freshBox() {
    return {
        version: 1, readerOk: true, relayEnabled: true, clockOk: true, dashboardCors: true,
        returning: false, status: "READY", statusAt: now(), active: "", lastUid: "", capturedUid: "",
        doorOpen: false, openedAt: null, alarm: null, forcedUntil: 0, unlockUntil: 0, sessionUntil: 0,
        captureUntil: 0, disconnectedUntil: 0, pixelCount: 10, savedPixelCount: 10, events: [],
        people: [
            { uid: "11111111", name: "測試使用者 A", quota: 1, loanMinutes: 10080 },
            { uid: "22222222", name: "測試使用者 B", quota: 3, loanMinutes: 10080 }
        ],
        items: [
            { uid: "AAAA0001", name: "無線耳機", category: "音訊", borrower: "", due: 0 },
            { uid: "AAAA0002", name: "USB-C 轉接器", category: "配件", borrower: "", due: 0 }
        ]
    };
}

function endRound(status) {
    box.active = "";
    box.sessionUntil = 0;
    box.unlockUntil = 0;
    setStatus(status);
}

function setStatus(status) {
    box.status = status;
    box.statusAt = now();
}

function update() {
    const t = now();
    if (box.active && !box.doorOpen && t >= box.unlockUntil) endRound("CANCELLED");
    else if (box.active && t >= box.sessionUntil) endRound("TIMEOUT");
    if (box.alarm === "forced" && t >= box.forcedUntil) {
        box.alarm = null;
        setStatus(box.doorOpen ? "DOOR_CLOSE_REQUIRED" : "DOOR_LOCKED");
    }
    if (box.openedAt !== null && t >= box.openedAt + times.door + times.grace) {
        box.openedAt = null;
        box.alarm = "held";
        endRound("DOOR_HELD_ALARM");
    }
    if (box.status !== "READY" && !box.active && !box.doorOpen && !box.alarm &&
        t >= box.unlockUntil && t >= box.captureUntil && t - box.statusAt >= times.message) {
        setStatus("READY");
    }
}

function doorStatus() {
    if (box.alarm === "forced") return "DOOR_ALARM";
    if (box.alarm === "held") return "DOOR_HELD_ALARM";
    if (box.doorOpen && box.openedAt === null) return "DOOR_CLOSE_REQUIRED";
    if (box.openedAt !== null && now() >= box.openedAt + times.door - times.warning) return "DOOR_CLOSE_WARNING";
    return box.status;
}

function scan(uid) {
    box.lastUid = uid;
    const person = box.people.find(entry => entry.uid === uid);
    if (box.alarm) {
        if (box.alarm === "forced" && person) {
            box.alarm = null;
            endRound(box.doorOpen ? "DOOR_CLOSE_REQUIRED" : "DOOR_ALARM_CLEARED");
        }
        return;
    }
    if (box.doorOpen && box.openedAt === null) return;
    if (now() < box.captureUntil) {
        box.capturedUid = uid;
        box.captureUntil = 0;
        return;
    }
    if (person) {
        if (box.doorOpen || now() < box.unlockUntil) return;
        box.active = uid;
        box.unlockUntil = now() + times.relay;
        box.sessionUntil = now() + times.relay;
        setStatus("IDENTIFIED");
        return;
    }
    const item = box.items.find(entry => entry.uid === uid);
    if (!item) { setStatus("UNKNOWN_CARD"); return; }
    if (!box.active) { setStatus("NO_USER"); return; }
    if (!box.doorOpen) return;
    if (box.returning && !item.borrower) { setStatus("NOT_BORROWED"); return; }
    if (box.returning && item.borrower !== box.active) { setStatus("WRONG_OWNER"); return; }
    if (!box.returning && item.borrower) { setStatus("UNAVAILABLE"); return; }
    const borrower = box.people.find(entry => entry.uid === box.active);
    if (!box.returning && box.items.filter(entry => entry.borrower === box.active).length >= borrower.quota) {
        setStatus("QUOTA_REACHED");
        return;
    }
    item.borrower = box.returning ? "" : box.active;
    item.due = box.returning ? 0 : epoch() + borrower.loanMinutes * 60;
    const action = box.returning ? "RETURNED" : "BORROWED";
    box.events = [...box.events, { action, user: borrower.name, item: item.name, at: epoch(), uptime: 0 }].slice(-20);
    setStatus(action);
}

function simulate(command, value) {
    switch (command) {
    case "scan": if (/^(?:[\dA-F]{8}|[\dA-F]{14}|[\dA-F]{20})$/.test(value)) scan(value); break;
    case "open":
        if (box.doorOpen) break;
        box.doorOpen = true;
        if (now() < box.unlockUntil) { box.openedAt = now(); box.sessionUntil = box.openedAt + times.door; }
        else {
            box.alarm = "forced";
            box.forcedUntil = now() + times.alarm;
            box.captureUntil = 0;
            endRound("DOOR_ALARM");
        }
        break;
    case "close":
        if (!box.doorOpen) break;
        box.doorOpen = false;
        box.openedAt = null;
        if (box.alarm === "held") box.alarm = null;
        endRound("DOOR_LOCKED");
        break;
    case "disconnect": box.disconnectedUntil = now() + 8000; break;
    case "advance": timeOffset += 5000; break;
    case "restart": {
        const { people, items, events, savedPixelCount, doorOpen } = box;
        box = { ...freshBox(), people, items, events, savedPixelCount, pixelCount: savedPixelCount,
            disconnectedUntil: now() + 4000 };
        if (doorOpen) simulate("open");
        break;
    }
    case "reset": box = freshBox(); break;
    }
    update();
}

const validText = value => value && Buffer.byteLength(value) <= 48 && !/[\x00-\x1f]/.test(value);
const inRange = (value, max, min = 1) => /^\d+$/.test(value) && Number(value) >= min && Number(value) <= max;

function editCard(fields) {
    const uid = fields.get("uid");
    const { people, items } = box;
    const person = people.find(entry => entry.uid === uid);
    const item = items.find(entry => entry.uid === uid);
    const existing = person || item;
    const action = fields.get("action");
    if (action === "delete") {
        if (!existing) return [404, "找不到這張卡。"];
        if (item?.borrower || items.some(entry => entry.borrower === uid)) return [409, "有借用中的物品，請先歸還。"];
        const list = item ? items : people;
        list.splice(list.indexOf(existing), 1);
        if (box.active === uid) endRound("DELETED");
        if (box.capturedUid === uid) box.capturedUid = "";
        return [200, "卡片已刪除。"];
    }
    if (action === "add" ? existing || uid !== box.capturedUid : action !== "edit" || !existing) {
        return [409, "請重新刷卡或選擇卡片。"];
    }
    const name = fields.get("name")?.trim();
    if (!validText(name)) return [400, "名稱需為 1～48 個 UTF-8 位元組。"];
    if (item || (!existing && fields.get("kind") === "item")) {
        const category = fields.get("category")?.trim();
        if (!validText(category)) return [400, "請輸入物品分類。"];
        if (!item && items.length >= 50) return [409, "物品卡已達 50 張上限。"];
        if (fields.has("due")) {
            const due = fields.get("due");
            if (!item?.borrower || item.borrower !== fields.get("borrower") || String(item.due) !== fields.get("previousDue")) {
                return [409, "借用狀態已變更。"];
            }
            if (!inRange(due, 4102444800, 1704067200)) return [400, "應還時間無效。"];
            item.due = Number(due);
        }
        if (item) Object.assign(item, { name, category });
        else items.push({ uid, name, category, borrower: "", due: 0 });
    } else {
        const quota = fields.get("quota");
        const loanMinutes = fields.get("loanMinutes") ?? String(person?.loanMinutes ?? 10080);
        if (!inRange(quota, 20) || !inRange(loanMinutes, 525600)) return [400, "借用額度或期限無效。"];
        if (!person && people.length >= 20) return [409, "使用者卡已達 20 張上限。"];
        const values = { name, quota: Number(quota), loanMinutes: Number(loanMinutes) };
        if (person) Object.assign(person, values);
        else people.push({ uid, ...values });
    }
    if (action === "add") box.capturedUid = "";
    return [200, action === "add" ? "卡片已新增。" : "已儲存。"];
}

const simulator = `<!doctype html><html lang="zh-Hant"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>借物所本機測試箱</title><style>
*{box-sizing:border-box}body{margin:0;background:#edf4f1;color:#18352c;font:16px/1.5 system-ui,sans-serif}
header{padding:12px 18px}h1{margin:0 0 6px;font-size:1.2rem}p{margin:5px 0}
.controls{display:flex;flex-wrap:wrap;gap:6px;margin-block:10px}
button,input{font:inherit;min-height:44px;padding:6px 12px;border:1px solid #719587;border-radius:8px;background:white;color:inherit}
button{cursor:pointer}button:focus-visible,input:focus-visible{outline:3px solid #2968ad} input{width:12ch}
iframe{display:block;width:100%;height:calc(100vh - 225px);min-height:470px;border:0;border-top:1px solid #719587;background:white}
</style><header><h1>借物所本機測試箱</h1>
<p>用上方按鈕模擬硬體，下方是箱上的正式網頁。測試資料只存在這台電腦，重啟工具會清除。</p>
<div class="controls" id="controls">
<button data-scan="11111111">刷使用者 A</button><button data-scan="22222222">刷使用者 B</button>
<button data-scan="AAAA0001">刷耳機</button><button data-scan="AAAA0002">刷轉接器</button>
<input id="uid" aria-label="測試卡 UID" value="BBBB0001" maxlength="20"><button data-command="custom">刷自訂卡</button>
<button data-command="open">開門</button><button data-command="close">關門</button>
<button data-command="advance">快轉 5 秒</button><button data-command="disconnect">斷線 8 秒</button>
<button data-command="restart">模擬重啟</button><button data-command="reset">重置測試資料</button>
</div><p id="state" role="status"></p></header><iframe src="/panel" title="借物所箱上操作面板"></iframe>
<script>
const output = document.getElementById('state');
async function inspect(){
  const state = await fetch('/sim/state').then(result=>result.json());
  const line = [state.doorOpen ? '門開著' : '門已關',state.unlockOutput ? '解鎖輸出開啟' : '解鎖輸出關閉',
    state.signal, state.disconnected ? '模擬斷線中' : '本機已連線'].join(' ｜ ');
  if(output.textContent !== line) output.textContent = line;
}
document.getElementById('controls').addEventListener('click',async event=>{
  const button=event.target.closest('button');if(!button)return;
  const command=button.dataset.command;
  const value=button.dataset.scan || document.getElementById('uid').value.trim().toUpperCase();
  if(command==='reset'&&!confirm('清除本機測試紀錄並恢復範例？'))return;
  if(command==='custom'&&!/^(?:[0-9A-F]{8}|[0-9A-F]{14}|[0-9A-F]{20})$/.test(value)){
    alert('請輸入 8、14 或 20 碼十六進位 UID。');return;
  }
  await fetch('/sim/control',{method:'POST',body:new URLSearchParams({
    command:command&&command!=='custom'?command:'scan',value
  })});
  await inspect();
});
inspect();setInterval(inspect,500);
</script></html>`;

function send(res, status, body, type = "text/plain; charset=utf-8") {
    res.writeHead(status, { "Content-Type": type, "Cache-Control": "no-store" });
    res.end(body);
}
const json = (res, value) => send(res, 200, JSON.stringify(value), "application/json");
const html = (res, value) => send(res, 200, value, "text/html; charset=utf-8");

createServer(async (req, res) => {
    update();
    const path = req.url;
    const t = now();
    if (req.method === "GET") {
        if (path === "/") return html(res, simulator);
        if (path === "/panel") return html(res, panel);
        if (path === "/sim/state") {
            const status = doorStatus();
            const signal = box.alarm ? "紅燈閃爍＋警報" : status === "DOOR_CLOSE_WARNING" ? "黃燈閃爍＋關門提示" :
                box.active ? "白燈等物品卡" : "待機";
            return json(res, { doorOpen: box.doorOpen, unlockOutput: box.unlockUntil > t, signal,
                disconnected: box.disconnectedUntil > t });
        }
        if (box.disconnectedUntil > t) return send(res, 503, "模擬連線中斷");
        if (path === "/api/state") return json(res, {
            ...box, status: doorStatus(), unlockOutput: box.unlockUntil > t,
            activeName: box.people.find(entry => entry.uid === box.active)?.name ?? "",
            captureRemainingMs: Math.max(0, box.captureUntil - t),
            sessionRemainingMs: Math.max(0, box.sessionUntil - t),
            doorRemainingMs: box.openedAt === null ? 0 : Math.max(0, box.openedAt + times.door - t)
        });
        if (path === "/api/wifi") return json(res, {
            message: "本機模擬不會變更 Wi-Fi。", connected: true, connecting: false,
            scanning: false, scanReady: true, ssid: "本機測試", networks: ["本機測試"]
        });
    }
    if (req.method === "POST" && req.headers.origin === `http://${req.headers.host}`) {
        let body = "";
        for await (const chunk of req) {
            body += chunk;
            if (body.length > 4096) return send(res, 413, "資料過長。");
        }
        const fields = new URLSearchParams(body);
        if (path === "/sim/control") {
            simulate(fields.get("command"), fields.get("value") ?? "");
            return send(res, 204);
        }
        if (box.disconnectedUntil > now()) return send(res, 503, "模擬連線中斷");
        if (path === "/mode") {
            if (box.doorOpen || box.alarm) return send(res, 409, "請先關門並解除警報。");
            const mode = fields.get("value");
            if (mode !== "borrow" && mode !== "return") return send(res, 400, "模式無效。");
            if (box.returning !== (mode === "return")) {
                box.returning = mode === "return";
                endRound("MODE_CHANGED");
            }
            return send(res, 200, "OK");
        }
        if (path === "/cancel") { endRound("CANCELLED"); return send(res, 200, "OK"); }
        if (path === "/clock") return send(res, 200, "已模擬校時。");
        if (path === "/api/admin/capture") {
            if (fields.get("action") === "cancel") {
                box.captureUntil = 0;
                box.capturedUid = "";
                return send(res, 200, "已取消讀取。");
            }
            if (box.active || box.doorOpen || box.alarm || now() < box.unlockUntil) return send(res, 409, "請先結束借還。");
            box.captureUntil = now() + 20000;
            box.capturedUid = "";
            return send(res, 200, "請在 20 秒內刷卡。");
        }
        if (path === "/api/admin/card") return send(res, ...editCard(fields));
        if (path === "/api/admin/strip") {
            if (!inRange(fields.get("count"), 1000)) return send(res, 400, "請輸入 1～1000。");
            box.savedPixelCount = Number(fields.get("count"));
            return send(res, 200, "已儲存，模擬重啟後生效。");
        }
        if (path?.startsWith("/api/wifi/")) return send(res, 200, "已模擬操作。");
    }
    return send(res, 404, "找不到頁面");
}).listen(Number(process.argv[2] ?? 8789), "127.0.0.1", function () {
    console.log(`借物所本機測試箱 http://127.0.0.1:${this.address().port}/`);
});
