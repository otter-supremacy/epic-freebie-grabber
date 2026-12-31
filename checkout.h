#pragma once
// WebView2 evaluates these only inside the store page and its checkout frames.
const char* productScript=R"JS(
(g,allowGet,dob,allowRemembered,storeSignIn=false)=>{
 if(['https://store.epicgames.com','https://www.epicgames.com'].includes(location.origin)){
   const prompt=(document.body?.innerText||'').slice(0,1000).replace(/\s+/g,' ');
   if(/verify (?:that )?you(?: are|'re) human|checking your browser|security verification|please complete (?:a security check|the security check|the captcha)|i['’]m not a robot/i.test(prompt)
      ||/^just a moment/i.test(document.title||''))return 'security';
   if(/^(access denied|request blocked|you have been blocked|sorry, you have been blocked)/i.test(prompt.trim()))return 'denied';
 }
 if(allowRemembered&&location.origin==='https://www.epicgames.com'&&location.pathname==='/id/login/switch-account'){
   const choices=[...document.querySelectorAll('[id^="account-"]')].filter(n=>/^account-[0-9a-f]{32}$/i.test(n.id)&&n.getClientRects().length);
   if(choices.length===1&&!choices[0].disabled&&/^account-[0-9a-f]{32}$/i.test(choices[0].id)&&document.getElementById('use-different-account')){
     const id=choices[0].id.slice(8).toLowerCase();
     if(g.checkIdentity&&g.identity&&g.identity!==id)return {identity:id};
     choices[0].click();
     return g.checkIdentity?{remembered:id}:'remembered';
   }
 }
 if(location.origin==='https://www.epicgames.com' && location.pathname.startsWith('/id/'))return 'login';
 if(location.origin!=='https://store.epicgames.com')return 'wait';
 const nav=document.querySelector('egs-navigation');
 const signed=nav?.getAttribute('isloggedin')==='true'||nav?.shadowRoot?.querySelector('[aria-label="Account menu"]')||document.querySelector('[aria-label="Account menu"]');
 const guest=!signed&&(nav?.getAttribute('isloggedin')==='false'||nav?.shadowRoot?.querySelector('a[href*="/id/login"]')||/\bsign in\b/i.test(nav?.shadowRoot?.textContent?.replace(/<[^>]+>/g,'')||''));
 const path=location.pathname.replace(/^\/[a-z]{2}(-[a-z]{2})?(?=\/)/i,'').replace(/\/$/,'');
 if(signed&&g.checkIdentity){
   const account=nav?.shadowRoot?.querySelector('[data-account-id]')||document.querySelector('egs-navigation [data-account-id]');
   const id=nav?.getAttribute('data-account-id')||account?.getAttribute('data-account-id')||'';
   // A signed-in storefront can omit its account ID. Use this profile's
   // isolated session unless Epic supplies conflicting identity evidence.
   const current=/^[a-f0-9]{32}$/i.test(id)?id.toLowerCase():'';
   const remembered=g.rememberedId||'';
   if(current&&remembered&&current!==remembered)return 'account-mismatch';
   const observed=current||remembered;
   if(observed&&observed!==g.identity)return {identity:observed};
 }
 if(!g.slug||path!==g.path)return signed?'signed':guest?'guest':'wait';
 if(g.catalogGame&&g.path==='/browse'){
   if(!signed)return guest?'guest':'wait';
   const params=new URLSearchParams(location.search);
   if(params.get('category')!=='Game'||params.get('sortBy')!=='currentPrice'||
      params.get('sortDir')!=='ASC'||Number(params.get('start')||0)!==g.offset)return 'wait';
   if(document.readyState!=='complete')return 'wait';
   const cards=document.querySelectorAll('main a[href*="/p/"],#main-focus a[href*="/p/"]');
   const items=[],seen=new Set();
   let free=0,priced=0,owned=0;
   for(const a of cards){
     const card=a.closest('[data-testid="card"]')||a.closest('li');
     if(!card||!card.getClientRects().length)continue;
     const url=new URL(a.href,location.origin);
     const match=url.pathname.match(/^\/(?:[a-z]{2}(?:-[a-z]{2})?\/)?p\/([a-z0-9][a-z0-9_-]*)\/?$/i);
     if(!match||url.origin!==location.origin||seen.has(match[1]))continue;
     const title=(a.innerText||'').replace(/\s+/g,' ').trim();
     const lines=card.innerText.split(/\n/).map(s=>s.trim()).filter(Boolean);
     if(!title||!lines.some(s=>/^base game$/i.test(s)))continue;
     seen.add(match[1]);
     const price=lines.at(-1);
     if(/^in library$/i.test(price)){++owned;continue;}
     if(!/^(free|free to play)\*?$/i.test(price)){
       if(/\d/.test(price)&&price!==title)++priced;
       continue;
     }
     ++free;
     const labels=lines.join(' ');
     if(/\b(playtest|dlc|add-on|early test|beta test|free weekend|prologue)\b/i.test(labels))continue;
     const sample=/\b(demo|trial)\b/i.test(labels);
     if(sample&&!g.includeSamples)continue;
     const item={slug:match[1],title};
     if(sample)item.sample=true;
     const genres=[...(card.querySelectorAll?.('a[href*="genre="]')||[])].map(n=>n.innerText.trim()).filter(Boolean);
     if(genres.length)item.genres=genres;
     items.push(item);
   }
   if(!free&&!priced&&!owned)return 'wait';
   const next=[...document.querySelectorAll('a[href*="start="]')].some(a=>{
     const url=new URL(a.href,location.origin);
     return url.origin===location.origin&&url.pathname===location.pathname&&
       Number(url.searchParams.get('start'))===g.offset+40;
   });
   // Some store locales drop the free filter. The price sort and each card's
   // explicit Free label still apply. Stop once the prices become positive.
   return {offset:g.offset,items,more:next&&(free>0||(!priced&&owned>0))};
 }
 if(/enter your date of birth|verify your age/i.test(document.body?.innerText||'')){
   if(!dob||Date.now()>=g.end*1000)return 'age';
   const visible=n=>n.getClientRects().length&&getComputedStyle(n).visibility==='visible';
   const dialogs=[...document.querySelectorAll('dialog,[role="dialog"]')].filter(n=>visible(n)&&/enter your date of birth to continue/i.test(n.innerText));
   if(dialogs.length!==1)return 'age-dialog';
   const dialog=dialogs[0];
   if(dialog.dataset.verifiedOnce||Number(dialog.dataset.ageSteps||0)>=14)return 'age-manual';
   dialog.dataset.ageSteps=String(Number(dialog.dataset.ageSteps||0)+1);
   const fields=[...dialog.querySelectorAll('[role="combobox"],select')].filter(visible);
   if(fields.length!==3)return 'age-fields';
   const [year,month,day]=dob.split('-');
   const press=n=>{
     n.scrollIntoView({block:'nearest'});
     const r=n.getBoundingClientRect();
     const init={bubbles:true,cancelable:true,view:window,clientX:r.left+r.width/2,clientY:r.top+r.height/2,pointerType:'mouse',pointerId:1,isPrimary:true};
     for(const type of ['pointerdown','mousedown','pointerup','mouseup','click']){
       if(!n.isConnected)break;
       const EventType=type.startsWith('pointer')?PointerEvent:MouseEvent;
       n.dispatchEvent(new EventType(type,{...init,buttons:type.endsWith('down')?1:0}));
     }
   };
   for(const [i,target] of [month,day,year].entries()){
     const field=fields[i], name=['Month','Day','Year'][i];
     const label=field.getAttribute('aria-label');
     if(label&&!label.toLowerCase().includes(name.toLowerCase()))return 'age-manual';
     const current=(field.value||field.innerText||'').trim();
     if(Number(current)===Number(target))continue;
     if(current&&!/^(mm|dd|yyyy|month|day|year)$/i.test(current))return 'age-manual';
     const options=[...document.querySelectorAll('[role="option"]')].filter(visible);
     if(options.length){
       if(field.getAttribute('aria-expanded')==='false')return 'age-manual';
       const match=options.filter(n=>Number(n.innerText.trim())===Number(target));
       if(match.length!==1)return 'age-option';
       press(match[0]);return 'age-selected';
     }
     field.focus();
     if(Number(dialog.dataset.ageSteps)%2)press(field);
     else for(const type of ['keydown','keyup'])field.dispatchEvent(new KeyboardEvent(type,{key:'ArrowDown',code:'ArrowDown',bubbles:true,cancelable:true}));
     return 'age-open';
   }
   const submit=[...dialog.querySelectorAll('button')].filter(b=>visible(b)&&/^continue$/i.test(b.innerText.trim())&&!b.disabled&&b.getAttribute('aria-disabled')!=='true');
   if(submit.length!==1)return 'age-button';
   dialog.dataset.verifiedOnce='1';
   submit[0].click();return 'age-sent';
 }
 if(/confirm your account/i.test(document.body?.innerText||''))return 'confirm';
 const clean=s=>s.replace(/\s+/g,' ').trim().toLowerCase();
 const main=document.querySelector('#main-focus,main');
 const matchesTitle=main&&[...main.querySelectorAll('h1,h2')].some(h=>clean(h.innerText)===clean(g.title));
 const caption=b=>clean(b.innerText||b.getAttribute('aria-label')||'');
 // Some pages repeat the same offer in a sticky sidebar and an edition card.
 // Prefer the explicit product action. Without it, require an exact title and
 // agreement between all visible purchase actions. Click at most one Get.
 const primarySelector='[data-testid="purchase-cta-button"]';
 const visible=n=>n.getClientRects().length&&n.getAttribute('aria-hidden')!=='true';
 const primary=[...document.querySelectorAll('button[data-testid="purchase-cta-button"],a[data-testid="purchase-cta-button"],[role="button"][data-testid="purchase-cta-button"]')]
   .filter(n=>n.matches(primarySelector)&&visible(n));
 const actions=primary.length?primary:matchesTitle?[...main.querySelectorAll('button,a,[role="button"]')]
   .filter(n=>visible(n)&&['get','in library','buy now','pre-purchase','pre-order'].includes(caption(n))):[];
 if(signed&&(!g.catalogGame||matchesTitle)&&actions.length&&actions.every(n=>caption(n)==='in library'))return 'owned';
 if(!allowGet&&/thanks for your order/i.test(document.body?.innerText||''))return 'receipt';
 if(document.querySelector('#webPurchaseContainer iframe,iframe[src*="/purchase"],iframe[src*="/checkout"],iframe[title="Checkout"]'))return 'checkout';
 if(g.catalogGame){
   if(guest)return 'guest';
   if(!signed)return 'wait';
   if(!matchesTitle)return 'unavailable';
   const lines=main.innerText.split(/\n/).map(clean);
   if(!lines.some(s=>/^(free|free to play)\*?$/.test(s))||
      actions.some(n=>/^(buy now|pre-order|pre-purchase)$/.test(caption(n))))return 'unavailable';
 }
 // After a confirmed session and one reload, let Epic's own Get flow restore
 // sign-in if the product header still says Guest. This never submits an order.
 const get=actions.length&&actions.every(n=>caption(n)==='get')&&
   actions.find(n=>!n.disabled&&n.getAttribute('aria-disabled')!=='true');
 const available=get&&Date.now()<g.end*1000;
 if(storeSignIn&&guest&&available&&matchesTitle){
   get.click();return 'store-login';
 }
 if(guest)return 'guest';
 if(!signed)return 'wait';
 if(allowGet&&available){
   get.click();return 'opened';
 }
 return 'product';
}
)JS";
const char* paymentScript=R"JS(
(g,submit,consent)=>{
 const store=location.origin==='https://store.epicgames.com'&&/^\/checkout\/?$/.test(location.pathname);
 if(!store&&(!/^https:\/\/payment-website(?:-pci)?\.(?:ol\.)?epicgames\.com$/.test(location.origin)||
    !/^\/purchase(?:\/|$)/.test(location.pathname)))return 'wait';
 const visible=n=>n.getClientRects().length&&getComputedStyle(n).visibility==='visible';
 const clean=s=>s.replace(/\s+/g,' ').trim().toLowerCase();
 const nodes=[...document.querySelectorAll('h1,h2,h3,h4,h5,div,p,span,td,th,strong')].filter(visible);
 const text=n=>clean(n.innerText);
 if(/verify (?:that )?you(?: are|'re) human|checking your browser|security verification|please complete (?:a security check|the security check|the captcha)|i['’]m not a robot/i.test((document.body?.innerText||'').replace(/\s+/g,' ')))return 'security';
 if(/confirm your account/i.test(document.body?.innerText||''))return 'confirm';
 if(nodes.some(n=>/^thanks for your order!?$/.test(text(n))))return 'receipt';
 const zero=/^(?:free|(?:[a-z]{3}\s*)?(?:us\$|ca\$|au\$|r\$|[$₹€£¥₩₽₺₴₫₱₪]|rp|rs\.?|zł)?\s*0(?:[.,]0{1,2})?\s*(?:[a-z]{3}|[$₹€£¥₩₽₺₴₫₱₪]|zł)?)$/i;
 if(store){
   if(!/^#\/free-checkout\/?$/.test(location.hash))return 'review';
   const lines=document.body.innerText.split(/\n/).map(clean).filter(Boolean);
   const title=clean(g.title), index=lines.indexOf(title);
   if(index<0||index!==lines.lastIndexOf(title))return 'check-title';
   const price=lines[index+1]||'';
   if(!zero.test(price)||!lines[index+2]?.startsWith('this is free. add it to your library to get started.'))return 'check-price';
   if(lines.some((s,i)=>i!==index+1&&i!==index&&/(?:[₹$€£¥₩₽₺₴₫₱₪]|\d[.,]\d\d\b|^total\b|^you pay\b|subscription|recurring)/i.test(s)))return 'check-total';
   const terms=lines.join(' ').replace(/[‘’“”"]/g,"'").replace(/\s+\./g,'.');
   if(!consent||!terms.endsWith("by selecting 'add to library', you certify that you are over 18, are authorized to use this payment method, and agree to the end user license agreement.")||
      ![...document.querySelectorAll('a')].some(a=>visible(a)&&/^https:\/\/www\.epicgames\.com\/store\/eula(?:\?lang=en-US)?$/.test(a.href)))return 'check-terms';
   const add=[...document.querySelectorAll('button')].filter(b=>visible(b)&&text(b)==='add to library'&&!b.disabled&&b.getAttribute('aria-disabled')!=='true');
   if(add.length!==1||Date.now()>=g.end*1000)return 'review';
   if(!submit)return 'ready';
   add[0].click();return 'sent';
 }
 const summary=(document.body?.innerText||'').split(/\n/).map(clean);
 if(summary.some(s=>/subscription|recurring|auto.renew|payment method required|terms of sale|license agreement|additional terms/i.test(s)))return 'check-terms';
 if(summary.some(s=>/[$₹€£¥₩₽₺₴₫₱₪]|\d[.,]\d\d\b/.test(s)&&s!==clean(g.title)&&!zero.test(s.replace(/^(total|you pay)\s*:?\s*/,''))))return 'check-total';
 if(summary.filter(s=>s===clean(g.title)).length>1)return 'check-title';
 if(!nodes.some(n=>text(n)==='order summary')||!nodes.some(n=>text(n)===clean(g.title)))return 'review';
 for(const label of ['total','you pay']){
   const prefix=new RegExp('^'+label+'(?=[:\\s0-9₹$€£¥]|$)\\s*:?\\s*');
   const matches=nodes.filter(n=>prefix.test(text(n)));
   if(!matches.length&&label==='you pay')continue;
   const inner=matches.filter(n=>!matches.some(m=>m!==n&&n.contains(m)));
   if(inner.length!==1)return 'review';
   let amount='',row=inner[0];
   for(let i=0;i<4&&row;i++,row=row.parentElement){
     if(!prefix.test(text(row)))break;
     amount=text(row).replace(prefix,'');
     if(amount)break;
   }
   if(!zero.test(amount))return 'review';
 }
 const buttons=[...document.querySelectorAll('button')].filter(n=>visible(n)&&text(n)==='place order'&&!n.disabled&&n.getAttribute('aria-disabled')!=='true'&&!n.querySelector('.payment-loading--loading'));
 if(buttons.length!==1||Date.now()>=g.end*1000)return 'review';
 if(!submit)return 'ready';
 buttons[0].click();return 'sent';
}
)JS";
