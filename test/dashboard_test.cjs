const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const elements=new Map;
function el(id){if(!elements.has(id))elements.set(id,{value:id==='address'?'http://192.168.4.1':'',textContent:'',innerHTML:'',disabled:false,events:{},addEventListener(type,fn){this.events[type]=fn;}});return elements.get(id);}
const buttons=['borrow','return','clock','cancel'].map(cmd=>({...el(cmd),dataset:{command:cmd}}));
const sample={version:1,status:'READY',readerOk:true,clockOk:false,relayEnabled:false,unlockOutput:false,people:[{uid:'AABBCCDD',name:'<img onerror=evil()>',quota:3}],items:[{uid:'01020304',name:'<script>evil()</script>',category:'__proto__',borrower:'AABBCCDD',due:0}],events:[{action:'BORROWED',user:'<img>',item:'<script>',at:0,uptime:1}]};
const requests=[];let unavailable=false;const context={document:{getElementById:el,querySelectorAll:()=>buttons},navigator:{},URL,Blob,AbortController,console,setTimeout:()=>1,clearTimeout:()=>{},setInterval:()=>1,clearInterval:()=>{},fetch:async(url,options)=>{requests.push({url,options});if(unavailable)throw Error('Disconnected');return {ok:true,json:async()=>({...sample,summary:true,people:undefined,events:undefined,items:[{name:sample.items[0].name,category:sample.items[0].category,borrowed:true,overdue:true}]})};}};
vm.createContext(context);vm.runInContext(fs.readFileSync('site/app.js','utf8'),context);
const run=code=>vm.runInContext(code,context);
assert.equal(run("privateBase('http://192.168.4.1')"),'http://192.168.4.1');
for(const value of ['https://192.168.4.1','http://8.8.8.8','http://example.com','http://user:pass@192.168.4.1','http://192.168.4.1/other'])assert.throws(()=>run('privateBase('+JSON.stringify(value)+')'));
context.sample=sample;assert.equal(run('validate(sample).items.length'),1);
assert.throws(()=>run('validate({...sample,items:[{...sample.items[0],borrower:"missing"}]})'));
assert.throws(()=>run('validate({...sample,people:new Array(21).fill(sample.people[0])})'));
(async()=>{
 await run("base=privateBase('http://192.168.4.1');timer=1;poll(++generation)");
 assert.equal(el('badge').textContent,'裝置已連線');assert.equal(buttons[0].disabled,false);
 assert.match(el('items').innerHTML,/&lt;script&gt;/);assert(!el('items').innerHTML.includes('<script>'));assert(!el('items').innerHTML.includes('<img'));
 assert.match(el('stock').innerHTML,/__proto__/);
 assert.equal(requests[0].url,'http://192.168.4.1/api/summary');assert.equal(requests[0].options.targetAddressSpace,'local');assert.equal(requests[0].options.credentials,'omit');
 await buttons[0].events.click();const post=requests.find(r=>r.url.endsWith('/mode'));assert(post);assert.equal(post.options.method,'POST');assert.equal(post.options.headers['X-Requested-With'],'RFID');assert.equal(post.options.body,'value=borrow');
 assert(!el('items').innerHTML.includes('01020304'));assert.equal(el('export').disabled,true);
 unavailable=true;await run('poll(generation)');assert.equal(el('badge').textContent,'正在重連');assert(buttons.every(b=>b.disabled));
 unavailable=false;await run('poll(generation)');assert.equal(el('badge').textContent,'裝置已連線');
 await el('import').events.change({target:{files:[{size:100,text:async()=>JSON.stringify(sample)}],value:'test.json'}});
 assert.equal(el('badge').textContent,'資料快照');assert(buttons.every(b=>b.disabled));assert.equal(el('export').disabled,false);
 console.log('Dashboard connection, controls, snapshot validation, private address restriction and escaping passed');
})().catch(e=>{console.error(e);process.exitCode=1;});
