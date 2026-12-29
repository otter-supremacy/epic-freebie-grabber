from pathlib import Path
from playwright.sync_api import sync_playwright
import re, base64, tempfile

src = Path('dashboard.h').read_text(encoding='utf8')
html = ''.join(re.findall(r'LR"HTML\((.*?)\)HTML"',src,re.S))
html = html.replace('OTTER_PNG',base64.b64encode(Path("assets/otter.png").read_bytes()).decode())
html = html.replace('OTTER_STEAM',re.search(r'steamProfile=L"([^"]+)"',src)[1])
html = html.replace('<script>',"<script>window.chrome=window.chrome||{};window.out=[];window.chrome.webview={postMessage:x=>out.push(x),addEventListener:(_,h)=>window.renderSample=h};</script><script>",1)
with sync_playwright() as pl:
    b=pl.chromium.launch(headless=True,channel='chrome')
    p=b.new_page(viewport={'width':1010,'height':730})
    p.set_default_timeout(3000)
    errors=[]
    p.on('pageerror',lambda e:errors.append(str(e)))
    p.set_content(html)
    game=dict(title='Otter Bay',slug='otter',stamp=1798551123,amount=200000,digits=2,currency='INR',source='claimed',end=1900000000)
    data=dict(accounts=[dict(name=n,auto=True,country='IN',claims=[game],events=[],preview=[],queue=[],pending=[],options={},status='Watching for giveaways') for n in ['Main','Second']],catalog={'IN':dict(games=[game],next=1900000000)},startup=True,tray=True)
    p.evaluate('data=>window.renderSample({data})',data)
    assert not errors,errors
    p.screenshot(path=str(Path(tempfile.gettempdir())/'otter-v2-ui.png'))
    for name in ['Overview','Games','Profiles','Library','Analytics','Activity','Settings']:
        p.locator('nav button',has_text=name).click()
        assert not errors,errors
        assert p.evaluate('document.documentElement.scrollWidth<=innerWidth'),name
        if name=='Games':
            p.locator('#allFree').check()
            assert p.evaluate('out.at(-1)')==dict(action='allFree',account='Main',enabled=True)
        if name=='Analytics':
            text=p.locator('#content').inner_text()
            assert '2,000' in text and '4,000' in text,text
    p.select_option('#profile','Second')
    p.locator('nav button',has_text='Games').click()
    p.fill('#exclude','test')
    p.get_by_text('Save rules').click()
    assert p.evaluate('out.at(-1).account')=='Second'
    assert not errors, errors
    print('Passed seven views, profile rules, analytics, layout, catalog switch')
    b.close()
