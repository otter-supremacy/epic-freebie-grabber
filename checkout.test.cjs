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
