'use strict';
const $=id=>document.getElementById(id);
const labels={READY:'請刷使用者卡',LOCK_ERROR:'門鎖計時器異常，未解鎖',IDENTIFIED:'身分已確認，請開門並刷物品卡',BORROWED:'借出成功',RETURNED:'歸還成功',UNKNOWN_CARD:'尚未登錄的卡片',UNKNOWN_ITEM:'找不到物品',NO_USER:'請先刷使用者卡',NOT_BORROWED:'物品目前未借出',WRONG_OWNER:'僅原借用人可歸還',UNAVAILABLE:'物品已借出',QUOTA_REACHED:'借用額度已滿',SAVE_FAILED:'儲存失敗，操作未生效',STORAGE_ERROR:'裝置儲存異常，已停止借還',TIMEOUT:'操作逾時，請重新刷卡',REGISTERED:'登錄成功',MODE_CHANGED:'模式已切換，請刷使用者卡',CANCELLED:'已結束操作',CLOCK_SET:'時間已同步'};
const esc=x=>String(x??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
let state=null,base='',live=false,timer=null,generation=0,busy=false,polling=false;
const time=n=>n?new Date(n*1000).toLocaleString('zh-TW',{timeZone:'Asia/Taipei'}):'未設定';
function privateBase(value){const u=new URL(value);const p=u.hostname.split('.').map(Number);const ok=p.length===4&&p.every((v,i)=>Number.isInteger(v)&&v>=0&&v<=255&&String(v)===u.hostname.split('.')[i])&&(p[0]===10||(p[0]===192&&p[1]===168)||(p[0]===172&&p[1]>=16&&p[1]<=31));if(u.protocol!=='http:'||!ok||u.username||u.password||u.search||u.hash||u.pathname!=='/')throw Error('請填入區域網路 HTTP 位址，例如 http://192.168.4.1');return u.origin;}
function validate(d){if(!d||d.version!==1||!Array.isArray(d.people)||!Array.isArray(d.items)||!Array.isArray(d.events)||d.people.length>20||d.items.length>50||d.events.length>20)throw Error('資料格式不符，請使用裝置 status 指令的 JSON 輸出');const text=v=>typeof v==='string'&&v.length<=150;const ids=new Set;for(const p of d.people){if(!text(p.uid)||!text(p.name)||!Number.isInteger(p.quota)||p.quota<1||p.quota>20||ids.has(p.uid))throw Error('使用者資料不符');ids.add(p.uid);}const owners=new Set(ids);for(const i of d.items){if(!text(i.uid)||!text(i.name)||!text(i.category)||!text(i.borrower)||(!owners.has(i.borrower)&&i.borrower!=='')||!Number.isSafeInteger(i.due)||i.due<0||i.due>4102444800||ids.has(i.uid))throw Error('物品資料不符');ids.add(i.uid);}for(const e of d.events)if(!text(e.action)||!text(e.user)||!text(e.item)||!Number.isSafeInteger(e.at)||e.at<0||e.at>4102444800||!Number.isSafeInteger(e.uptime)||e.uptime<0)throw Error('紀錄格式不符');return d;}
function controls(){document.querySelectorAll('[data-command]').forEach(b=>b.disabled=!live||busy);$('export').disabled=!state||state.summary||Boolean(timer);$('connect').textContent=live||timer?'中斷':'連線';$('badge').textContent=live?'裝置已連線':timer?'正在重連':state?'資料快照':'尚未連線';$('badge').className=live?'badge live':'badge';}
function disconnect(){generation++;live=false;clearInterval(timer);timer=null;controls();}
function render(){if(!state)return;const d=state;const isBorrowed=i=>i.borrowed??Boolean(i.borrower), isOverdue=i=>i.overdue??Boolean(i.borrower&&i.due&&i.due*1000<Date.now());const out=d.items.filter(isBorrowed);$('total').textContent=d.items.length;$('available').textContent=d.items.length-out.length;$('borrowed').textContent=out.length;$('overdue').textContent=out.filter(isOverdue).length;
$('status').textContent=live?(labels[d.status]||d.status||'已連線'):'離線資料快照';$('session').textContent=live?`模式：${d.returning?'歸還':'借出'}`:'目前顯示已讀取的快照；不會自動同步裝置。';$('hardware').textContent=live?`RC522：${d.readerOk?'已偵測':'未偵測'}　門鎖輸出：${d.relayEnabled?(d.unlockOutput?'開啟':'關閉'):'尚未啟用'}　時間：${d.clockOk?'已同步':'未同步'}${typeof d.doorOpen==='boolean'?'　箱門：'+(d.doorOpen?'開啟':'關閉'):''}`:'快照模式不顯示裝置即時狀態，也不能操作借還模式。';
const q=$('search').value.trim().toLowerCase();const filtered=d.items.filter(i=>[i.name,i.category].some(x=>x.toLowerCase().includes(q)));
$('items').innerHTML=filtered.map(i=>`<tr><td><strong>${esc(i.name)}</strong></td><td>${esc(i.category)}</td><td><span class="pill ${isBorrowed(i)?'out':''}">${isBorrowed(i)?'借用中':'可借用'}</span></td><td class="${isOverdue(i)?'due':''}">${isOverdue(i)?'已逾期':'—'}</td></tr>`).join('')||'<tr><td colspan="4" class="empty">沒有符合的物品</td></tr>';
const groups=new Map;d.items.forEach(i=>{if(!groups.has(i.category))groups.set(i.category,[0,0]);const n=groups.get(i.category);n[1]++;if(!isBorrowed(i))n[0]++;});$('stock').innerHTML=[...groups].map(([k,n])=>`<span class="chip">${esc(k)} ${n[0]} / ${n[1]}</span>`).join('');
$('people').innerHTML=d.people.map(p=>`<div class="member"><strong>${esc(p.name)}</strong><span>${d.items.filter(i=>i.borrower===p.uid).length} / ${p.quota} 件</span></div>`).join('')||'<p class="empty">尚未登錄使用者</p>';
$('events').innerHTML=d.events.slice().reverse().map(e=>`<div class="event"><p><span class="pill ${e.action==='BORROWED'?'out':''}">${esc(labels[e.action]||e.action)}</span> ${esc(e.user)} · ${esc(e.item)}</p><small>${esc(e.at?time(e.at):'開機後 '+e.uptime+' 秒（未校時）')}</small></div>`).join('')||'<p class="empty">尚無成功借還紀錄</p>';controls();}
async function request(path,options={}){const controller=new AbortController,timeout=setTimeout(()=>controller.abort(),7000);try{const r=await fetch(base+path,{...options,cache:'no-store',credentials:'omit',mode:'cors',targetAddressSpace:'local',signal:controller.signal});if(!r.ok)throw Error('裝置回應 HTTP '+r.status);return r;}finally{clearTimeout(timeout);}}
async function poll(token){
  if(polling)return;
  polling=true;
  try{
    const response=await request('/api/summary');
    const d=await response.json();
    if(!d.summary||!Array.isArray(d.items)||d.items.length>50||d.items.some(i=>typeof i.name!=='string'||typeof i.category!=='string'||typeof i.borrowed!=='boolean'))throw Error('裝置資料格式不符');
    if(token!==generation)return;
    state={...d,people:[],events:[]};live=true;
    $('connection').textContent='已連線，每 2 秒更新一次。';
    $('updated').textContent='最後讀取：'+new Date().toLocaleTimeString('zh-TW');
    $('error').textContent='';render();
  }catch(e){
    if(token!==generation)return;
    live=false;
    $('connection').textContent='裝置斷線，正在自動重連。';
    $('error').textContent='請確認 Wi-Fi 和 ESP32 韌體。也可以開啟 ESP32 本機介面。';
    render();controls();
  }finally{polling=false;}
}
$('connect').addEventListener('click',async()=>{if(live||timer){disconnect();$('connection').textContent='已中斷連線，保留最後讀取的快照。';render();return;}if(polling)return;try{base=privateBase($('address').value);$('local').href=base+'/';$('connection').textContent='正在連線，請留意瀏覽器的區域網路存取提示…';const token=++generation;timer=setInterval(()=>poll(token),2000);await poll(token);}catch(e){$('error').textContent=e.message;}});
$('address').addEventListener('change',()=>{disconnect();render();try{$('local').href=privateBase($('address').value)+'/';}catch(e){$('error').textContent=e.message;}});
document.querySelectorAll('[data-command]').forEach(b=>b.addEventListener('click',async()=>{if(!live||busy)return;const cmd=b.dataset.command;const path=cmd==='clock'?'/clock':cmd==='cancel'?'/cancel':'/mode';const body=cmd==='clock'?'epoch='+Math.floor(Date.now()/1000):cmd==='cancel'?'':'value='+cmd;const token=generation;busy=true;controls();try{await request(path,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded','X-Requested-With':'RFID'},body});await poll(token);}catch(e){$('error').textContent='操作未確認：'+e.message+'。請重新查看裝置狀態後再操作。';}finally{busy=false;controls();}}));
$('search').addEventListener('input',render);
$('import').addEventListener('change',async e=>{const f=e.target.files[0];if(!f)return;try{if(f.size>100000)throw Error('檔案超過 100KB');const d=validate(JSON.parse(await f.text()));disconnect();state=d;$('connection').textContent='已匯入離線快照；控制功能已停用。';$('updated').textContent='匯入時間：'+new Date().toLocaleString('zh-TW');$('error').textContent='';render();}catch(e){$('error').textContent='匯入失敗：'+e.message;}finally{e.target.value='';}});
$('export').addEventListener('click',()=>{if(!state||state.summary||timer)return;const data={version:state.version,people:state.people,items:state.items,events:state.events};const url=URL.createObjectURL(new Blob([JSON.stringify(data,null,2)],{type:'application/json'}));const a=document.createElement('a');a.href=url;a.download='rfid-records-'+new Date().toISOString().slice(0,10)+'.json';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);});
if('serviceWorker' in navigator){navigator.serviceWorker.register('sw.js').then(async()=>{await navigator.serviceWorker.ready;$('offline').textContent='已可離線開啟此頁';}).catch(()=>{$('offline').textContent='離線快取未啟用，請保持此頁開啟';});}else $('offline').textContent='此瀏覽器未啟用離線頁面';
