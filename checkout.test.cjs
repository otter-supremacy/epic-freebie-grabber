// Run with node --test EpicWatcher/checkout.test.cjs. No live orders or network calls.
const {test}=require('node:test');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const vm=require('node:vm');
const src=fs.readFileSync(__dirname+'/checkout.h','utf8');
const scripts=src.split('R"JS(').slice(1).map(s=>s.split(')JS"')[0]);
const game={title:'Example',slug:'example',path:'/p/example',end:Date.now()/1000+300};
const node=innerText=>({innerText,getClientRects:()=>[1],contains:()=>false,
  getAttribute:()=>null,querySelector:()=>null});
test('Get waits for the product page to restore sign-in, even when the button loads first',()=>{
  let status=null, clicks=0;
  const nav={getAttribute:()=>status};
  const button={...node('Get'),matches:()=>true,click:()=>clicks++};
  const document={body:node(''),querySelector:s=>s==='egs-navigation'?nav:null,
    querySelectorAll:s=>s.startsWith('button')?[button]:[]};
  const location={origin:'https://store.epicgames.com',pathname:game.path};
  const run=vm.runInNewContext(scripts[0],{document,location});
  assert.equal(run(game,true),'wait');
  status='false';
  assert.equal(run(game,true),'guest');
  assert.equal(clicks,0);
  status='true';
  assert.equal(run(game,false),'product');
  assert.equal(run(game,true),'opened');
  assert.equal(clicks,1);
  assert.equal(run(game,false),'product');
  assert.equal(run({...game,end:0},true),'product');
  assert.equal(clicks,1);
  button.innerText='In Library';
  assert.equal(run(game,false),'owned');
});
test('a single main offer takes precedence over unrelated edition controls',()=>{
  let clicks=0;
  const nav={getAttribute:()=>'true'};
  const cta={...node('Get'),matches:()=>true,click:()=>clicks++};
  const main={querySelectorAll:s=>s==='h1,h2'?[node(game.title)]:[node('Buy Now'),cta]};
  const document={body:node(''),querySelector:s=>s==='egs-navigation'?nav:s==='#main-focus,main'?main:null,
    querySelectorAll:()=>[cta]};
  const location={origin:'https://store.epicgames.com',pathname:game.path};
  const run=vm.runInNewContext(scripts[0],{document,location});
  assert.equal(run(game,true),'opened');
  cta.innerText='In Library';
  assert.equal(run(game,false),'owned');
  assert.equal(clicks,1);
});
test('library links require the signed-in account, matching game and unambiguous action',()=>{
  let clicks=0;
  const action=(label)=>({...node(label),click:()=>clicks++});
  const actions=[action('In Library'),action('In Library')];
  const header=node(game.title);
  const main={querySelectorAll:s=>s==='h1,h2'?[header]:actions};
  let status='true';
  const nav={getAttribute:()=>status};
  const document={body:node(''),querySelector:s=>s==='egs-navigation'?nav:s==='#main-focus,main'?main:null,querySelectorAll:()=>[]};
  const location={origin:'https://store.epicgames.com',pathname:game.path};
  const run=vm.runInNewContext(scripts[0],{document,location});
  assert.equal(run(game,false),'owned');
  assert.equal(run({...game,title:'Other'},false),'product');
  status='false';
  assert.equal(run(game,false),'guest');
  status='true';
  actions.push(action('Get'));
  assert.equal(run(game,false),'product');
  assert.equal(run(game,true),'product');
  actions.splice(0,2,action('Buy Now'));
  assert.equal(run(game,true),'product');
  actions.splice(0,1,action('Get'));
  assert.equal(run(game,false),'product');
  assert.equal(run({...game,title:'Other'},true),'product');
  assert.equal(run({...game,end:0},true),'product');
  assert.equal(clicks,0);
  assert.equal(run(game,true),'opened');
  assert.equal(clicks,1);
});
test('stale sign-in can resume through Get only on the correct live product',()=>{
  let clicks=0;
  const nav={getAttribute:()=>'false'};
  const button={...node('Get'),click:()=>clicks++,matches:()=>true};
  const header=node(game.title);
  const main={querySelectorAll:()=>[header]};
  const document={body:node(''),querySelector:s=>s==='egs-navigation'?nav:s==='#main-focus,main'?main:null,
    querySelectorAll:s=>s.startsWith('button')?[button]:[]};
  const location={origin:'https://store.epicgames.com',pathname:game.path};
  const run=vm.runInNewContext(scripts[0],{document,location});
  assert.equal(run(game,false),'guest');
  assert.equal(run({...game,end:0},false,null,false,true),'guest');
  assert.equal(run({...game,title:'Other'},false,null,false,true),'guest');
  document.body.innerText='Verify you are human';
  assert.equal(run(game,false,null,false,true),'security');
  document.body.innerText='Access denied';
  assert.equal(run(game,false,null,false,true),'denied');
  assert.equal(clicks,0);
  document.body.innerText='';
  assert.equal(run(game,false,null,false,true),'store-login');
  assert.equal(clicks,1);
});
function freeCheckout({price='₹0.00',title=game.title,extra='',consent=true,submit=true,expired=false,hash='#/free-checkout',changed=false}={}){
  const location={origin:'https://store.epicgames.com',pathname:'/checkout',hash};
  let clicks=0;
  const button={...node('Add to library'),click:()=>clicks++};
  const link={...node('End User License Agreement'),href:'https://www.epicgames.com/store/eula?lang=en-US'};
  const lines=['Checkout','Profile',title,price,'This is free. Add it to your library to get started.',extra,button.innerText,
    'By selecting ‘Add to library’, you certify that you are over 18, are authorized to use this payment method, and agree to the End User License Agreement.',changed?'New terms':''];
  const document={body:node(lines.join('\n')),querySelectorAll:s=>s==='button'?[button]:s==='a'?[link]:lines.map(node)};
  const run=vm.runInNewContext(scripts[1],{location,document,getComputedStyle:()=>({visibility:'visible'})});
  return [run(expired?{...game,end:0}:game,submit,consent),clicks];
}
test('Epic security checks stop product actions even when the checkbox is in another frame',()=>{
  const location={origin:'https://store.epicgames.com',pathname:game.path};
  let clicks=0;
  const cta={...node('Get'),matches:()=>true,click:()=>clicks++};
  const nav={getAttribute:()=>'true'};
  const document={body:node(''),querySelector:s=>s==='egs-navigation'?nav:null,querySelectorAll:()=>[cta]};
  const run=vm.runInNewContext(scripts[0],{document,location});
  for(const prompt of ['One more step\nPlease complete a security check to continue',
     'Please complete the security\ncheck to continue','Verify you are human','I’m not a robot']){
    document.body.innerText=prompt;
    assert.equal(run(game,true),'security');
    assert.deepEqual(freeCheckout({extra:prompt}),['security',0]);
  }
  assert.equal(clicks,0);
  document.body.innerText='One more step';
  assert.equal(run(game,false),'product');
  assert.equal(run(game,true),'opened');
  assert.equal(clicks,1);
  location.origin='https://www.epicgames.com';
  location.pathname='/id/login';
  document.body.innerText='Please complete a security check to continue';
  assert.equal(run(game,true),'security');
  document.body.innerText='';
  assert.equal(run(game,true),'login');
});
test('a security challenge pauses both checkout inspection and submission',()=>{
  for(const submit of [true,false])
    assert.deepEqual(freeCheckout({extra:'Verify you are human',submit}),['security',0]);
});
test('free checkout checks the displayed price and terms before Add to library',()=>{
  assert.deepEqual(freeCheckout({submit:false}),['ready',0]);
  assert.deepEqual(freeCheckout(),['sent',1]);
  for(const input of [{price:'₹1.00'},{title:'Other'},{extra:'You pay ₹15'},{expired:true},
    {consent:false},{changed:true},{hash:'#/cart'}])assert.equal(freeCheckout(input)[1],0);
});
function checkout({amount='₹0.00',title=game.title,extra=[],expired=false,submit=true,origin='https://payment-website.epicgames.com'}={}){
  let clicks=0;
  const button={...node('Place Order'),click:()=>clicks++};
  const nodes=['Order Summary',title,'Total '+amount,...extra].map(node);
  const location={origin,pathname:'/purchase'};
  const document={body:node(''),querySelectorAll:s=>s==='button'?[button]:nodes};
  const check=vm.runInNewContext(scripts[1],{location,document,getComputedStyle:()=>({visibility:'visible'})});
  return [check(expired?{...game,end:0}:game,submit),clicks];
}
test('only submits a validated free offer',()=>{
  assert.deepEqual(checkout({submit:false}),['ready',0]);
  for(const amount of ['₹0.00','Free','USD 0.00','0,00 €'])
    assert.deepEqual(checkout({amount}),['sent',1]);
});
test('stops on paid, ambiguous, expired or unrelated orders',()=>{
  for(const options of [{amount:'₹1.00'},{amount:''},{extra:['You Pay ₹25']},{extra:['Total ₹0']},
    {expired:true},{title:'Other'},{origin:'https://example.com'}])
    assert.equal(checkout(options)[1],0);
});
test('a receipt alone cannot establish ownership',()=>{
  assert.deepEqual(checkout({extra:['Thanks for your order!']}),['receipt',0]);
});
test('restricts age check to the selected game and Epic origin',()=>{
  const location={origin:'https://store.epicgames.com',pathname:game.path};
  const document={body:node('Enter your date of birth to continue'),querySelector:()=>null};
  const check=vm.runInNewContext(scripts[0],{location,document});
  assert.equal(check(game,true,null,false),'age');
  location.pathname='/p/other';
  assert.equal(check(game,true,'2000-01-01',false),'wait');
  location.origin='https://example.com';
  location.pathname=game.path;
  assert.equal(check(game,true,'2000-01-01',false),'wait');
});
test('only chooses a single remembered profile, once',()=>{
  const location={origin:'https://www.epicgames.com',pathname:'/id/login/switch-account'};
  let clicks=0;
  const account={...node('Profile'),id:'account-'+'a'.repeat(32),click:()=>clicks++};
  const choices=[account];
  const document={querySelectorAll:()=>choices,getElementById:()=>true};
  const check=vm.runInNewContext(scripts[0],{document,location});
  assert.equal(check(game,false,null,true),'remembered');
  assert.equal(check(game,false,null,false),'login');
  choices.push(account);
  assert.equal(check(game,false,null,true),'login');
  assert.equal(clicks,1);
});
test('requires a matching date before continuing and avoids double submission',()=>{
  const location={origin:'https://store.epicgames.com',pathname:game.path};
  let clicks=0;
  const fields=['01','02','2000'].map(node);
  const button={...node('Continue'),click:()=>clicks++};
  const dialog={...node('Enter your date of birth to continue'),dataset:{},
    querySelectorAll:s=>s==='button'?[button]:fields};
  const document={body:dialog,querySelector:()=>null,querySelectorAll:()=>[dialog]};
  const check=vm.runInNewContext(scripts[0],{location,document,getComputedStyle:()=>({visibility:'visible'})});
  assert.equal(check(game,true,'2000-01-01',false),'age-manual');
  assert.equal(check(game,true,'2000-01-02',false),'age-sent');
  assert.equal(check(game,true,'2000-01-02',false),'age-manual');
  assert.equal(clicks,1);
});
