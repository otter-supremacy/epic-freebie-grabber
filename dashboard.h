#pragma once
#include <wincrypt.h>

constexpr auto steamProfile=L"https://steamcommunity.com/profiles/76561198801078511";
const wchar_t* dashboard=LR"HTML(<!doctype html><meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; img-src data: https://cdn1.epicgames.com https://cdn2.unrealengine.com; style-src 'unsafe-inline'; script-src 'unsafe-inline'">
<style>
*{box-sizing:border-box}body{margin:0;background:#10141d;color:#edf3ff;font:14px/1.5 "Segoe UI",sans-serif;color-scheme:dark;--mint:#7ce6ce;--line:#2a3444}
body{display:grid;grid-template-columns:202px minmax(0,1fr)}aside{position:sticky;top:0;height:100vh;background:#151c28;border-right:1px solid var(--line);display:flex;flex-direction:column;padding:24px 13px;overflow:auto}
.brand,header,.line,.item,.tools{display:flex;align-items:center;gap:12px}.brand{padding:0 4px 26px;font-weight:700;font-size:16px;line-height:1.23}.brand img{width:52px}.brand span{color:var(--mint)}
main{padding:25px 30px;max-width:1460px;width:100%;margin:auto;margin-top:0}header,.line,.item{justify-content:space-between}.tools{flex-wrap:wrap}
button,select,input,textarea{font:inherit;border-radius:8px;border:1px solid #364458;background:#202c3e;color:inherit;padding:9px 13px;max-width:100%;accent-color:var(--mint)}button,select{cursor:pointer}button:hover{background:#314257}button:disabled{opacity:.58;cursor:default}
.primary{background:var(--mint);color:#082821;font-weight:650;border:0}.primary:hover{background:#aef4df}nav button{display:flex;align-items:center;gap:13px;border:0;background:transparent;width:100%;text-align:left;margin:3px 0;color:#bcc9de;padding:12px}
nav svg{width:18px;height:18px;fill:none;stroke:currentColor;stroke-width:1.65;stroke-linecap:round;stroke-linejoin:round}nav .on{background:#1c393d;color:var(--mint);font-weight:600}
aside footer{margin-top:auto;padding:22px 9px 0}a,.ok{color:var(--mint)}a{text-decoration:none}a:hover{text-decoration:underline}small,.muted{color:#a6b6cb;font-size:13px}h1,h2,h3,p{margin:0}h1{font-size:27px;letter-spacing:-.8px}h2{font-size:18px;margin:24px 0 10px}h3{font-size:16px}p{margin:6px 0;overflow-wrap:anywhere}
section,article,dialog,.stat{border:1px solid var(--line);border-radius:14px;background:#18202e;padding:16px 19px}section,article{margin:12px 0}.stat strong{display:block;font-size:24px;letter-spacing:-.6px;margin-top:4px;overflow-wrap:anywhere}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(165px,100%),1fr));gap:12px;margin-top:18px}
.item{padding:13px 0;border-bottom:1px solid var(--line);flex-wrap:wrap}.item:last-child{border:0}.item>div:first-child{flex:1;min-width:130px;overflow-wrap:anywhere}
.hero{position:relative;isolation:isolate;overflow:hidden;min-height:188px;display:flex;flex-direction:column;justify-content:flex-end;padding:24px;background:radial-gradient(ellipse at 95% 5%,#3c5c7e,transparent 65%),linear-gradient(120deg,#172635,#234b50)}
.hero img{position:absolute;inset:0 0 0 auto;width:70%;height:100%;object-fit:cover;z-index:-2}.hero:after{content:"";position:absolute;inset:0;background:linear-gradient(90deg,#101925 10%,#101925d9 33%,#10192511 93%),linear-gradient(0deg,#10192588,transparent);z-index:-1}
.hero h2{margin:6px 0;font-size:27px;max-width:75%;line-height:1.15}.tag{font-size:11px;color:var(--mint);letter-spacing:1.6px;font-weight:700;text-transform:uppercase}.warn{color:#ffd18c}.issue{border-color:#82633e;background:#2a2626}.count{font-variant-numeric:tabular-nums;color:var(--mint);font-size:20px}
label{display:block;margin:13px 0}label>input:not([type=checkbox]),label>textarea{display:block;width:100%;margin-top:5px}input[type=checkbox]{vertical-align:middle;width:16px;height:16px;margin-right:9px}dialog{width:410px}dialog::backdrop{background:#060912c4}
.bar{background:#2b374b;height:9px;border-radius:12px;overflow:hidden;flex:2}.bar i{display:block;background:var(--mint);height:100%}
#hint{color:var(--mint);font-size:13px}#hint:empty{display:none}#profile{max-width:180px}#content{padding-bottom:24px}#poll{display:block}header{flex-wrap:wrap}
@media(max-width:820px){body{grid-template-columns:154px minmax(0,1fr)}aside{padding:14px 6px}.brand img{width:33px}.brand{font-size:13px}main{padding:16px}nav button{padding:10px 6px}.hero h2{font-size:23px}}
@media(max-width:600px){body{display:block}aside{height:auto;position:static;padding:10px}.brand{padding:0}nav{display:flex;overflow:auto}nav button{width:auto}aside footer{display:none}}
</style>
<aside><div class="brand"><img src="data:image/png;base64,OTTER_PNG" alt=""><div>Epic Freebie<br><span>Grabber</span></div></div>
<nav></nav><footer><small id="tray"></small><p><a href="OTTER_STEAM">Made by Otter ↗</a></p><small>Version 2.0.0</small></footer></aside>
<main><header><div><h1 id="title"></h1><small id="poll"></small></div><div class="tools"><select id="profile" aria-label="Active profile"></select><button id="refresh" class="primary">Check now</button></div></header>
<p id="hint" role="status"></p><div id="content"></div></main>
<dialog id="addDialog"><form id="form"><h2>Add a separate profile</h2><label>Profile name<input id="name" required maxlength="48" pattern=".*\S.*"></label>
<label>Epic Store country<input id="country" required value="IN" pattern="[A-Za-z]{2}" maxlength="2"></label>
<div class="tools"><button id="cancel" type="button">Cancel</button><button class="primary">Save and sign in</button></div></form></dialog>
<script>
const $=id=>document.getElementById(id), root=$('content');
let state={accounts:[],catalog:{}}, selected='', tab='Overview', dirty=false, query='', libraryAll=false;
const send=(action,data={})=>chrome.webview.postMessage({action,account:selected,...data});
const node=(p,tag,text='',cls='')=>{
 const n=document.createElement(tag); n.className=cls;n.textContent=text;p.append(n);return n;
};
const box=(p,c)=>node(p,'div','',c);
function button(p,t,fn,cls=''){const b=node(p,'button',t,cls);b.onclick=fn;return b}
function stat(p,t,v){const s=box(p,'stat');node(s,'small',t);node(s,'strong',v)}
function item(p,t,detail=''){
 const row=box(p,'item'),info=box(row,'');node(info,'b',t);if(detail)node(info,'p',detail,'muted');return row
}
const when=t=>Number(t)?new Date(t*1000).toLocaleString([], {month:'short',day:'numeric',hour:'2-digit',minute:'2-digit'}):'—';
const now=()=>Math.floor(Date.now()/1000);
const current=a=>state.catalog[a?.country||'IN']||{};
function clocks(){
 for(const n of document.querySelectorAll('[data-unlock]')){
  const s=Math.max(0,n.dataset.unlock-now());
  const days=Math.floor(s/86400);
  n.textContent=s?(days?days+'d ':'')+[Math.floor(s/3600)%24,Math.floor(s/60)%60,s%60].map(x=>String(x).padStart(2,'0')).join(':'):'Checking reveal…';
 }
}
setInterval(clocks,1000);
const icons={
)HTML"
LR"HTML( Overview:'M3 3h7v7H3z M14 3h7v7h-7z M3 14h7v7H3z M14 14h7v7h-7z',
 Games:'M3 11Q4 6 7 6H17Q20 6 21 11L22 17Q22 22 16 16H8Q2 22 2 17Z M6 11h4M8 9v4M16 11h.3M18 13h.3',
 Profiles:'M15 21v-2a6 6 0 0 0-12 0v2M13 7a4 4 0 1 1-8 0a4 4 0 0 1 8 0M17 4q6 3 0 6M17 14q5 1 5 7',
 Library:'M4 4v16M9 4v16M14 5l6 15',
 Analytics:'M4 20V11M11 20V4M18 20V8',
 Activity:'M2 12h5l3-9 4 18 3-9h5',
 Settings:'M3 7h4m4 0h10M3 17h10m4 0h4M11 7a2 2 0 1 1-4 0a2 2 0 1 1 4 0M17 17a2 2 0 1 1-4 0a2 2 0 1 1 4 0'
};
function go(t,profile=selected){tab=t;selected=profile;dirty=false;$('hint').textContent='';render();window.scrollTo(0,0)}
for(const [t,path] of Object.entries(icons)){
 const b=button(document.querySelector('nav'),t,()=>go(t));
 b.insertAdjacentHTML('afterbegin','<svg viewBox="0 0 24 24"><path d="'+path+'"/></svg>');
}
function add(){ $('addDialog').showModal() }
$('cancel').onclick=()=>$('addDialog').close();
$('form').onsubmit=e=>{
 e.preventDefault();const name=$('name').value.trim();
 if(!name||state.accounts.some(a=>a.name.toLowerCase()===name.toLowerCase()))return;
 selected=name;send('add',{country:$('country').value.toUpperCase()});$('addDialog').close();e.target.reset();tab='Profiles';
};
$('profile').onchange=e=>go(tab,e.target.value);
$('refresh').onclick=()=>send('refresh');
function status(a){return a.attention?'Needs attention':a.busy?'Checking':!a.auto?'Paused':a.retryAt?'Retry scheduled':'Watching'}
function attention(a){
 if(!a.attention&&!a.identityWarning)return;
 const p=node(root,'section','','issue');node(p,'h3',a.name+' · '+(a.identityWarning||'Needs attention'),'warn');
 node(p,'p',a.status);const tools=box(p,'tools');
 button(tools,'Open Epic',()=>send('show',{account:a.name}));
 if(a.identityWarning){
  if(a.identityWarning.startsWith('Confirm'))button(tools,'This is '+a.name,()=>send('confirmProfile',{account:a.name}));
  button(tools,'Separate profile',()=>{send('separate',{account:a.name});add()});
  button(tools,'Pause profile',()=>send('separate',{account:a.name}));
 }
}
function offers(a,overview){
 const c=current(a),accounts=overview?state.accounts.filter(x=>x.country===a?.country):[a];
 const timer=box(root,'line');node(timer,'h2','Free now'+(a?' · '+a.country:''));
 const t=box(timer,'tools');node(t,'small','Mystery game');
 const clock=node(t,'strong',c.awaiting?'Waiting for reveal':'No unlock announced','count');
 if(c.next)clock.dataset.unlock=c.next;
 if(!c.games?.length)node(root,'section',c.error||'Waiting for an active giveaway.');
 for(const g of c.games||[]){
  const card=node(root,'article','','hero');
  if(g.art){const img=node(card,'img');img.alt='';img.referrerPolicy='no-referrer';img.src=g.art;img.onerror=()=>img.remove()}
  node(card,'span',g.addon?'Add-on':g.mystery?'Mystery revealed':'Limited giveaway','tag');
  node(card,'h2',g.title);node(card,'p','Ends '+when(g.end));
  for(const x of accounts.filter(Boolean)){
   const own=x.claims.find(y=>y.slug===g.slug),job=x.queue.find(y=>y.game.slug===g.slug);
   const reason=x.filters?.[g.slug],text=own?(own.source==='claimed'?'Claimed':'In library'):reason||x.issues?.[g.slug]||job?.state||'Available';
   const line=box(card,'tools');node(line,'b',x.name);node(line,'span',text,own?'ok':'warn');
   if(!own&&!reason&&!x.busy)button(line,'Claim in Epic',()=>send('claim',{account:x.name,slug:g.slug}));
  }
 }
}
function overview(a){
 const grid=box(root,'grid'),all=state.accounts.flatMap(x=>x.claims);
 stat(grid,'Profiles watching',state.accounts.filter(x=>x.auto).length+' / '+state.accounts.length);
 stat(grid,'Unique games',new Set(all.map(x=>x.slug)).size);
 stat(grid,'Pending orders',state.accounts.reduce((n,x)=>n+x.pending.length,0));
 stat(grid,'Last claim',when(Math.max(0,...all.filter(c=>c.source==='claimed').map(c=>c.stamp))));
 const regions=new Map(state.accounts.map(x=>[x.country,x]));
 if(!a)offers(a,true);
 for(const x of regions.values())offers(x,true);
 node(root,'h2','Profile activity');
 const p=node(root,'section');
 for(const x of state.accounts){
  const r=item(p,x.name+' · '+status(x),x.status+(x.retryAt?' · Next try '+when(x.retryAt):''));
  button(r,'View queue',()=>go('Activity',x.name));
 }
 if(!a)button(p,'Add your first profile',add,'primary');
}
function input(p,label,id,v,type='text'){
 const l=node(p,'label',label),i=node(l,'input');i.type=type;i.id=id;
 if(type==='checkbox'){i.checked=!!v;l.prepend(i)}else i.value=v??'';
 return i
}
function toggle(p,label,id,v,action){
 const i=input(p,label,id,v,'checkbox');i.onchange=()=>send(action,{enabled:i.checked});return i
}
function profiles(a){
 const head=box(root,'line');node(head,'h2','Connected profiles');button(head,'Add profile',add,'primary');
 for(const x of state.accounts){
  const p=node(root,'section'),r=item(p,x.name+' · '+x.country,x.status);
  button(r,x.busy?'Open Epic':'Sign in to Epic',()=>send(x.busy?'show':'login',{account:x.name}));
  const i=input(p,'Auto-claim free games','auto'+x.name,x.auto,'checkbox');
  i.onchange=()=>send('toggle',{account:x.name,enabled:i.checked});
  button(p,'Claim rules',()=>go('Games',x.name));
 }
}
function games(a){
 offers(a,false);
 const p=node(root,'section'),o=a.options;
 node(p,'h3','Free-to-play catalog');
 node(p,'p','This can add hundreds of games. Timed giveaways take priority.','muted');
 toggle(p,'Claim all free games','allFree',a.allFree,'allFree').disabled=!a.auto&&!a.allFree;
 node(p,'p',a.limited?'Daily limit reached':a.freeStatus||'');
 if(!a.allFree)button(p,a.previewing?'Scanning…':'Preview next catalog page',()=>send('preview')).disabled=a.busy||!a.auto||a.previewing;
 if(a.allFree)toggle(p,'Pause catalog and keep position','paused',o.paused,'pauseScan');
 if(a.preview.length){
  const details=node(p,'details');node(details,'summary',a.preview.length+' catalog titles · check eligibility');
  for(const g of a.preview) item(details,g.title,g.reason||'Eligible for product and price check');
 }
 const rules=node(root,'section');node(rules,'h3','Claim rules · '+a.name);
 node(rules,'p','Separate entries with commas. Explicit exclusions apply to every game. Genres apply when Epic supplies them.','muted');
 input(rules,'Excluded titles or store slugs','exclude',o.exclude);
 input(rules,'Include genres','include',o.include);
 input(rules,'Exclude genres','excludeGenres',o.excludeGenres);
 const cap=input(rules,'Permanent games per day (0 for unlimited)','limit',o.limit||0,'number');cap.min=0;cap.max=10000;
 input(rules,'Include free add-ons when base ownership is verified','dlc',o.dlc,'checkbox');
 input(rules,'Allow demos and trials in catalog scans','samples',o.samples,'checkbox');
)HTML"
LR"HTML( node(rules,'p','Add to library certifies you are over 18, authorized to use the payment method and agree to the Epic Games Store end user license agreement.','muted');
 node(rules,'a','Read the Epic agreement ↗').href='https://www.epicgames.com/store/eula?lang=en-US';
 input(rules,'Allow Add to library under these terms for this profile','consent',a.consent,'checkbox');
 rules.oninput=()=>dirty=true;
 button(rules,'Save rules',()=>{
  if(!cap.reportValidity())return;
  dirty=false;
  send('rules',{limit:+cap.value,include:$('include').value,exclude:$('exclude').value,excludeGenres:$('excludeGenres').value,dlc:$('dlc').checked,samples:$('samples').checked,consent:$('consent').checked});
  $('hint').textContent='Saving rules for '+a.name+'…';
 },'primary');
}
function library(a){
 const tools=box(root,'tools');tools.style.marginTop='18px';
 const search=node(tools,'input');search.type='search';search.placeholder='Search your library';search.value=query;
 const scope=input(tools,'All profiles','all',libraryAll,'checkbox');
 const list=node(root,'section');
 function draw(){
  list.replaceChildren();
  for(const x of libraryAll?state.accounts:[a])for(const c of x.claims){
   if(!c.title.toLowerCase().includes(query.toLowerCase()))continue;
   const row=item(list,c.title+(c.mystery?' (mystery game)':''),x.name+(c.stamp?' · '+when(c.stamp):''));
   node(row,'span',c.source==='claimed'?'Claimed':'In library','ok');
  }
  if(!list.childElementCount)node(list,'p','No matching games.');
 }
 search.oninput=()=>{query=search.value;draw()};
 scope.onchange=()=>{libraryAll=scope.checked;draw()};draw();
}
function activity(a){
 node(root,'h2','Orders awaiting confirmation');
 node(root,'p',a.name+' · '+a.status,'muted');
 const p=node(root,'section');
 for(const x of a.pending)item(p,x.slug,'Ownership check only · '+when(x.stamp));
 if(!a.pending.length)node(p,'p','No pending orders.');
 node(root,'h2','Queue and outcomes');
 const q=node(root,'section');
 for(const x of a.queue)item(q,x.game.title+' · '+x.state,[x.reason,x.due?'Next attempt '+when(x.due):''].filter(Boolean).join(' · '));
 if(!a.queue.length)node(q,'p','Queue clear.');
 node(root,'h2','Recent activity');
 const log=node(root,'section');
 for(const e of a.events)item(log,e.event,when(e.stamp)+' · '+e.slug);
 if(!a.events.length)node(log,'p','No recent activity.');
}
function totals(list){
 const sums=new Map();
 for(const c of list){
  if(!(c.amount>0)||!Number.isInteger(c.digits)||c.digits<0||c.digits>6||!/^[A-Z]{3}$/.test(c.currency))continue;
  sums.set(c.currency,(sums.get(c.currency)||0)+c.amount/10**c.digits);
 }
 return Array.from(sums,([currency,n])=>n.toLocaleString(undefined,{style:'currency',currency})).join(' · ')||'—';
}
function analytics(){
 const accounts=state.accounts;
 const claims=accounts.flatMap(x=>x.claims.filter(c=>c.source==='claimed').map(c=>({...c,profile:x.name}))).sort((a,b)=>a.stamp-b.stamp);
 const unique=new Map(),months=new Map();
 for(const c of claims){
  const k=c.slug+'|'+c.currency;
  if(!unique.has(k)&&totals([c])!=='—')unique.set(k,c);
  const d=new Date(c.stamp*1000),m=d.getFullYear()+'-'+String(d.getMonth()+1).padStart(2,'0');
  months.set(m,(months.get(m)||0)+1);
 }
 const grid=box(root,'grid');
 stat(grid,'Watcher claims',claims.length);stat(grid,'Unique titles',new Set(claims.map(c=>c.slug)).size);
 stat(grid,'Unique retail value',totals(unique.values()));stat(grid,'Combined retail value',totals(claims));
 node(root,'p','Prices recorded for '+claims.filter(c=>totals([c])!=='—').length+' of '+claims.length+' claims. Estimates use local list prices. Older ownership records appear in Library.','muted');
 node(root,'h2','Profile comparison');
 const p=node(root,'section');
 for(const a of accounts){
  const mine=claims.filter(c=>c.profile===a.name),failed=a.queue.filter(j=>j.state==='failed').length;
  const missed=a.queue.filter(j=>j.state==='missed').length;
  const pct=mine.length+failed?(100*mine.length/(mine.length+failed)).toFixed(1)+'%':'—';
  const row=item(p,a.name,mine.length+' claimed · '+mine.filter(c=>c.mystery).length+' mystery · '+failed+' failed · '+missed+' missed · '+pct+' success');
  node(row,'b',totals(mine),'ok');
 }
 node(root,'h2','Monthly claims');
 const chart=node(root,'section');
 if(!claims.length)node(chart,'p','New confirmed claims will appear here.');
 for(const [m,n] of months){
  const row=box(chart,'tools');node(row,'span',m);
  node(box(row,'bar'),'i').style.width=n/Math.max(...months.values())*100+'%';node(row,'b',n);
 }
 button(root,'Export CSV',()=>send('export'),'primary');
}
function settings(){
 const p=node(root,'section'),o=state.alerts||{};
 toggle(p,'Start with Windows','startup',state.startup,'startup');
 node(p,'h2','Adaptive alerts');
 const rem=input(p,'Reminder interval in minutes','minutes',o.minutes||5,'number');rem.min=1;rem.max=1440;
 const asTime=m=>m>=0?[Math.floor(m/60),m%60].map(x=>String(x).padStart(2,'0')).join(':'):'';
 const start=input(p,'Quiet hours start','start',asTime(o.quietStart),'time');
 const end=input(p,'Quiet hours end','end',asTime(o.quietEnd),'time');
 node(p,'p','During quiet hours, only a giveaway needing your help in its final hour can sound. Clear both times to disable quiet hours.','muted');
 const time=i=>i.value?i.valueAsNumber/60000:-1;
 p.oninput=e=>{if(e.target.id!=='startup')dirty=true};
 button(p,'Save alerts',()=>{
  if(!rem.reportValidity())return;
  if(!!start.value!==!!end.value){$('hint').textContent='Set both times or clear both.';return}
  dirty=false;send('alerts',{minutes:+rem.value,quietStart:time(start),quietEnd:time(end)});
  $('hint').textContent='Alert settings saved.';
 },'primary');
 const u=node(root,'section');node(u,'h3','Stable updates');
 node(u,'p',state.update||'Verified releases install when the watcher is idle.');
 const line=box(u,'tools');button(line,'Check for updates',()=>send('update'));button(line,'Release notes',()=>send('notes'));button(line,'Roll back',()=>send('rollback')).disabled=!state.rollback;
 button(root,'Exit and stop watching',()=>send('exit'));
}
function render(){
 if((dirty||document.activeElement?.type==='search')&&!state.accounts.some(x=>x.identityWarning))return;
 const a=state.accounts.find(x=>x.name===selected)||state.accounts[0];selected=a?.name||'';
 $('profile').replaceChildren();
 for(const x of state.accounts){const o=node($('profile'),'option',x.name+' · '+x.country);o.value=x.name}
 $('profile').value=selected;$('profile').hidden=!a;
 $('title').textContent=tab;$('poll').textContent=current(a).status||state.message||'Checking Epic…';
 $('tray').textContent=state.tray?'Monitoring in tray':'Keep this window open';
)HTML"
LR"HTML( for(const b of document.querySelectorAll('nav button'))b.classList.toggle('on',b.textContent===tab);
 root.replaceChildren();
 if(state.accounts.some(x=>x.identityWarning)){dirty=false;window.scrollTo(0,0)}
 for(const x of state.accounts)attention(x);
 if(!a&&!['Profiles','Settings','Overview'].includes(tab)){button(root,'Add profile',add);return}
 const pages={Overview:overview,Games:games,Profiles:profiles,Library:library,Analytics:analytics,Activity:activity,Settings:settings};
 pages[tab](a);clocks();
}
chrome.webview.addEventListener('message',e=>{state=e.data;if(state.notice)$('hint').textContent=state.notice;render()});
send('ready');
</script>)HTML";

// Embed the image so a single installed executable works offline.
wstring dashboardHtml(){
    auto module=GetModuleHandleW(nullptr);
    auto resource=FindResourceW(module,MAKEINTRESOURCEW(101),RT_RCDATA);
    if(!resource)throw runtime_error("Missing dashboard logo");
    auto data=static_cast<const BYTE*>(LockResource(LoadResource(module,resource)));
    auto size=SizeofResource(module,resource);
    constexpr DWORD flags=CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF;
    DWORD length=0;
    if(!data||!size||!CryptBinaryToStringW(data,size,flags,nullptr,&length))
        throw runtime_error("Could not read dashboard logo");
    wstring encoded(length,L'\0');
    if(!CryptBinaryToStringW(data,size,flags,encoded.data(),&length))
        throw runtime_error("Could not encode dashboard logo");
    encoded.resize(length);
    wstring html=dashboard;
    html.replace(html.find(L"OTTER_STEAM"),wcslen(L"OTTER_STEAM"),steamProfile);
    html.replace(html.find(L"OTTER_PNG"),wcslen(L"OTTER_PNG"),encoded);
    return html;
}
