#pragma once
#include <wincrypt.h>

constexpr auto steamProfile=L"https://steamcommunity.com/profiles/76561198801078511";
const wchar_t* dashboard=LR"HTML(<!doctype html>
<meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; img-src data:; style-src 'unsafe-inline'; script-src 'unsafe-inline'">
<style>
*{box-sizing:border-box}body{margin:0;background:#151917;color:#f0f5ef;font:15px 'Segoe UI',sans-serif}
header,section,footer{padding:20px 28px}header,.line,.game{display:flex;align-items:center;justify-content:space-between;gap:12px}
h1,h2,p{margin:0}h1{font-size:25px;letter-spacing:-.7px}h2{font-size:18px;margin-bottom:14px}
header{border-bottom:1px solid #38423b}small,p{color:#bac5bc;font-size:14px;line-height:1.55}
main{display:grid;grid-template-columns:245px minmax(0,1fr);min-height:calc(100vh - 105px)}
.brand,.brandActions,.credit{display:flex;align-items:center;gap:14px}
.brand img{display:block;width:64px;height:64px}
.brandActions{gap:20px}
.credit{gap:5px;color:#bac5bc;text-decoration:none;font-size:14px;padding:8px 0;white-space:nowrap}
.credit strong{font-weight:600;color:#66eadb}.credit svg{color:#66eadb}
.credit:hover strong{text-decoration:underline;text-underline-offset:3px}
.credit:focus-visible{outline:2px solid #66eadb;outline-offset:4px;border-radius:3px}
@media(max-width:760px){header{flex-wrap:wrap;padding:15px 20px}.brandActions{margin-left:auto}.brand img{width:52px;height:52px}}
aside{background:#1e2521;padding:24px 18px}button,input{font:inherit;color:inherit;padding:9px 13px;border:1px solid #526056;border-radius:6px;background:#232d27}
button{cursor:pointer}button:hover{border-color:#c4e9ad}button:disabled{opacity:.55;cursor:default}
.primary{background:#c4e9ad;color:#142313;font-weight:600}aside button{width:100%;margin:4px 0}
#accounts button{text-align:left;overflow-wrap:anywhere;border:0;background:transparent}#accounts .chosen{background:#364d39;color:#e1ffcf}
#accounts{margin-bottom:10px}label{display:block;margin:15px 0}input{max-width:100%;margin-top:6px}
input[type=checkbox]{accent-color:#b7e899;width:16px;height:16px;vertical-align:middle}
#timer{color:#c4e9ad;font-variant-numeric:tabular-nums;font-weight:600}
.line{padding:14px;background:#253129;border-radius:6px;margin-bottom:10px}
.game{padding:15px 0;border-bottom:1px solid #364139}.game strong{display:block;overflow-wrap:anywhere}
.game button{flex-shrink:0}section+section{padding-top:10px}#history div{padding:10px 0;border-bottom:1px solid #364139}
#status{overflow-wrap:anywhere;margin-top:14px;color:#d2e8bc}
dialog{background:#202922;color:#edf6ee;border:1px solid #526056;border-radius:10px;padding:25px;width:340px}dialog::backdrop{background:#0009}
</style>
<header>
 <div class="brand"><img src="data:image/png;base64,OTTER_PNG" alt="Crowned otter holding a gamepad">
 <div><h1>Epic Freebie Grabber</h1><p id="poll">Checking Epic’s catalog…</p></div></div>
 <div class="brandActions">
  <a class="credit" href="OTTER_STEAM" title="View Otter’s Steam profile" aria-label="Made by Otter — open Steam profile">
   Made by <strong>Otter</strong>
   <svg width="14" height="14" viewBox="0 0 16 16" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"><path d="M6.5 3H3a1 1 0 0 0-1 1v9a1 1 0 0 0 1 1h9a1 1 0 0 0 1-1V9.5M9 2h5v5M14 2 7 9"/></svg>
  </a>
  <button id="refresh">Check now</button>
 </div>
</header>
<main><aside><h2>Accounts</h2><div id="accounts"></div><button id="add">Add account</button>
<div id="settings"><button id="login">Sign in to Epic</button><label><input id="auto" type="checkbox"> Auto-claim free games</label><p id="status" role="status"></p><small id="retry"></small></div>
<label><input id="startup" type="checkbox"> Start with Windows</label>
<small id="tray"></small><button id="exit">Exit and stop watching</button></aside>
<div><section><h2>Free now</h2><div class="line">Mystery game<span id="timer"></span></div><div id="games"></div></section>
<section><h2>Claimed games</h2><div id="history"></div></section></div></main>
<dialog id="dialog"><form id="form"><h2>Add account</h2><label>Account label<input id="name" required maxlength="48" pattern=".*\\S.*"></label>
<label>Epic Store country<input id="country" value="IN" required pattern="[A-Za-z]{2}" maxlength="2"></label>
<button type="button" id="cancel">Cancel</button> <button class="primary">Save and sign in</button></form></dialog>
)HTML"
LR"HTML(<script>
const el=id=>document.getElementById(id);
let state={}, selected='', current={};
function send(action,extra={}){chrome.webview.postMessage({action,account:selected,...extra})}
function node(tag,text,parent){const n=document.createElement(tag);n.textContent=text;parent.append(n);return n}
function countdown(){
 const now=Math.floor(Date.now()/1000);
 const due=state.accounts?.find(a=>a.name===selected)?.retryAt;
 el('retry').textContent=due?(due>now?'Automatic retry in '+(due-now)+'s':'Waiting for a fresh catalog check…'):'';
 const seconds=Math.max(0, current.next-now);
 const clock=[Math.floor(seconds/3600)%24,Math.floor(seconds/60)%60,seconds%60].map(v=>String(v).padStart(2,'0')).join(':');
 const days=Math.floor(seconds/86400);
 el('timer').textContent=current.awaiting?'Waiting for the reveal':current.next?(seconds?'Unlocks in '+(days?days+'d ':'')+clock:'Waiting for the reveal'):'No unlock announced';
}
function render(){
 const accounts=state.accounts;
 if(!accounts.some(a=>a.name===selected))selected=accounts[0]?.name||'';
 const a=accounts.find(v=>v.name===selected);
 current=state.catalog[a?.country||'IN']||{};
 el('poll').textContent=current.status||state.message||'Checking Epic’s catalog…';
 el('accounts').replaceChildren();
 for(const item of accounts){
  const suffix=item.attention?'Open Epic':item.busy?'Checking':item.retryAt?'Retry queued':item.auto?'Watching':'Paused';
  const b=node('button',item.name+'   ·   '+item.country+'   ·   '+suffix,el('accounts'));
  b.className=item===a?'chosen':'';
  b.onclick=()=>{selected=item.name;render()};
 }
 el('settings').hidden=!a;
 el('startup').checked=!!state.startup;
 el('tray').textContent=state.tray?'Closing this window keeps the watcher running in the system tray.':'Closing this window stops monitoring.';
 el('login').disabled=!!a?.busy&&!a?.attention;
 el('login').textContent=a?.attention?'Open Epic window':'Sign in to Epic';
 el('auto').checked=!!a?.auto;
 el('status').textContent=!a?.auto&&!a?.busy?'Auto-claim is paused.':a?.status||'';
 countdown();
 const list=el('games'),history=el('history');
 list.replaceChildren();history.replaceChildren();
 for(const game of current.games||[]){
  const row=node('div','',list);row.className='game';
  const info=node('div','',row);node('strong',game.title,info);
  node('small','Ends '+new Date(game.end*1000).toLocaleString([], {day:'numeric',month:'short',hour:'2-digit',minute:'2-digit'}),info);
  const claimed=a?.claims.some(c=>c.slug===game.slug);
  const issue=a?.issues?.[game.slug];
  if(!claimed&&typeof issue==='string')node('small','Needs attention · '+issue,info);
  if(claimed)node('small','Claimed',row);
  else if(a){
   const open=a.job===game.slug&&a.attention;
   const b=node('button',open?'Open Epic':a.job===game.slug?'Checking…':issue?'Review':'Claim in Epic',row);
   b.className='primary';b.disabled=(a.busy&&!open)||Date.now()>=game.end*1000;
   b.onclick=()=>send(open?'show':'claim',{slug:game.slug});
  }
 }
 if(!list.children.length)node('p',current.error||'Waiting for an active giveaway.',list);
 for(const c of a?.claims||[])node('div',c.title+(c.mystery?' (mystery game)':''),history);
 if(!history.children.length)node('p',a?'No claims recorded yet.':'Add an account to track claims.',history);
}
chrome.webview.addEventListener('message',event=>{state=event.data;render()});
el('add').onclick=()=>el('dialog').showModal();
el('cancel').onclick=()=>el('dialog').close();
el('form').onsubmit=e=>{e.preventDefault();selected=el('name').value.trim();send('add',{country:el('country').value.toUpperCase()});el('dialog').close();e.target.reset()};
el('auto').onchange=()=>send('toggle',{enabled:el('auto').checked});
el('login').onclick=()=>send(state.accounts.find(a=>a.name===selected)?.attention?'show':'login');
el('refresh').onclick=()=>send('refresh');
el('startup').onchange=()=>send('startup',{enabled:el('startup').checked});
el('exit').onclick=()=>send('exit');
setInterval(countdown,1000);send('ready');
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
