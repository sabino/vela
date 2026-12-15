// Print the same reviewed instructions and image captures that Pages serves.
// Run with playwright-core and Chromium installed on a workstation.
const { chromium } = require('playwright-core')
const { pathToFileURL } = require('node:url')
const { resolve } = require('node:path')
const fs = require('node:fs')
const root = resolve(__dirname,'../docs')
const publicURL = 'https://sabino.pro/vela/'
const css = `
@page{size:1104px 784px;margin:0}
*{print-color-adjust:exact}
body{font:19px/1.5 VelaInter,sans-serif;background:white;color:#0f1634}
.page{position:relative;width:1104px;height:784px;break-after:page;padding:52px 58px;display:flex;align-items:center}
.page:last-child{break-after:auto}
.mast,.folio{display:flex;align-items:center;justify-content:space-between;position:absolute;left:58px;right:58px;font-size:15px;font-weight:540;letter-spacing:.005em;color:#535f78}
.mast{top:34px}.folio{bottom:30px}
.mast b{display:flex;align-items:center;gap:9px;font-size:23px;color:#0f1634;letter-spacing:-.04em}
.mast img{width:34px}
.page .split{display:grid;width:100%;grid-template-columns: .88fr 1.12fr;gap:37px;align-items:center;border:0;padding:0}
.page .split figure,.page .split:nth-of-type(even) figure{order:0;margin:0;border-radius:18px;border:1px solid #e1e6f4;box-shadow:0 9px 28px rgba(35,49,88,.1)}
.split figure img{max-height:455px;object-fit:contain}
.split figcaption{font-size:14px}
.page .split h2,.page h2{font-size:39px;letter-spacing:-.05em}
.page .split p,.page .steps p{font-size:18px;line-height:1.51}
.page p{color:#344566}
.page .eyebrow{font-size:15px;margin-bottom:17px}
.cover{background:linear-gradient(124deg,#ecf5ff,#dde6fe 58%,#9396f5);gap:48px}
.cover>div{width:405px}.cover h1{font-size:63px}
.cover figure{width:535px;transform:rotate(-4deg);border-radius:23px;border:10px solid #111731;overflow:hidden;box-shadow:0 24px 54px #17205d45}
.cover p{font-size:22px}
.cover .edition{font-size:16px;margin-top:32px}
.page .steps{padding:32px;margin:0;background:#f4f7ff;border:0}
.page .steps p{max-width:90ch}
.catalog{width:100%}
.apps{display:grid;grid-template-columns:repeat(3,1fr);gap:26px;margin-top:33px}
.apps img{width:100%;border:1px solid #d7dfed;border-radius:16px}
.apps h3{font-size:23px;margin:19px 0 9px}
.apps p{font-size:17.5px;line-height:1.45;margin:0}
.page pre{font-size:16px;padding:15px 18px;background:#15295e}
.page a{color:#114ec7}
`
async function printGuide(){
  const browser=await chromium.launch({executablePath:process.env.CHROMIUM||'/usr/bin/chromium',args:['--disable-gpu']})
  try{
    const page=await browser.newPage({viewport:{width:1104,height:784}})
    await page.goto(pathToFileURL(root+'/guide.html').href)
    await page.emulateMedia({media:'print'})
    await page.addStyleTag({content:css})
    const apps=JSON.parse(fs.readFileSync(root+'/apps/index.json','utf8'))
    const {version}=JSON.parse(fs.readFileSync(root+'/version.json','utf8'))
    if (!/^\d+\.\d+\.\d+$/.test(version)) throw Error('Missing guide version')
    const count=await page.evaluate(async ({apps,publicURL,version})=>{
      const chapters=[...document.querySelectorAll('.split')].map(el=>el.outerHTML)
      const pages=[]
      pages.push(`<div><span class="eyebrow">User guide &nbsp; / &nbsp; Hardware preview</span><h1>Vela for<br>iPad mini.</h1>
      <p>A touch desktop for the original mini running Cascadia Linux.</p>
      <p class="edition">Version ${version} &nbsp; · &nbsp; ARMv7 &nbsp; · &nbsp; P105<br>15 December 2026</p></div>
      <figure><img src="images/home.png" alt="Vela Home"></figure>`)
      const chapter=(title,sub,body,img)=>`<section class="split"><div><span class="eyebrow">${sub}</span><h2>${title}</h2>${body}</div><figure><img src="images/${img}.png" alt="${title}"></figure></section>`
      pages.push(chapter("Get started","Installation",`<p>Use an original Wi-Fi iPad mini with Cascadia Alpine ARMv7 and labwc already running. Allow roughly 850 MiB for the installation and backup, plus space for optional browsers.</p><p>Download install.py and run it with Python 3 and OpenSSH. Replace IPAD_ADDRESS with the tablet’s address. Use --compact to save 132 MiB. Use --upgrade only with a matching Codex executable.</p><pre>python3 install.py IPAD_ADDRESS --compact</pre><p>For on-device setup or preflight, see the <a href="install.html">installation page</a>. The installer leaves existing windows open. Start a new labwc session to activate Vela.</p>`,'library'))
      const catalog=(start,title)=>`<div class="catalog"><span class="eyebrow">Vela Store &nbsp; / &nbsp; ARMv7</span><h2>${title}</h2><div class="apps">${apps.slice(start,start+3).map(a=>`<div><img src="images/${a.id}.png" alt="${a.name}"><h3>${a.name}</h3><p>${a.tip}</p></div>`).join('')}</div></div>`
      const afterGames=chapters.findIndex(section=>section.includes('id="codex"'))
      if(afterGames<0) throw new Error('Missing guide chapter for Codex')
      pages.push(...chapters.slice(0,afterGames),catalog(0,'Tools for the day'),catalog(3,'Games for a break'),...chapters.slice(afterGames))
      pages.push(chapter("Make a native app","Developer tools",`<p>Use the <a href="sdk.html">C SDK</a> on a Linux workstation. Clone the <a href="https://github.com/sabino/vela">source repository</a> and follow the SDK page to install dependencies. In the checkout, run</p><pre>sdk/vela new counter<br>sdk/vela test counter 920 920 920</pre><p>The player creates both orientation previews and verifies each control. The counter should show 3. The ARM build requires a hard-float cross compiler. Only reviewed builds can enter the store.</p>`,'sdk'))
      pages.push(chapter("Return to an earlier setup","Recovery",`<p>Keep the recovery command printed during installation. To roll back, use that exact command as root. The suffix below is a placeholder.</p><pre>sh /root/mini-before.XXXXXX/restore</pre><p>Start a new session after restoration. Revert the most recent update first. Accounts, notes, projects, settings and optional Alpine packages remain on disk. Sign out of Codex separately before sharing the tablet.</p><p><a href="install.html">Installer and checksums</a> · <a href="https://github.com/sabino/vela/releases">Releases</a></p>`,'about'))
      pages.push(document.querySelector('#checks').outerHTML)
      document.title='Vela for iPad mini • User guide '+version
      document.body.innerHTML=pages.map((content,i)=>`<div class="page ${i?'':'cover'}"><div class="mast"><b><img src="vela.svg" alt="">Vela</b><span>iPad mini 1 &nbsp; / &nbsp; Cascadia Linux</span></div>${content}<div class="folio"><a href="index.html">sabino.pro/vela</a><span>Vela ${version} &nbsp; · &nbsp; Hardware preview</span><span>${String(i+1).padStart(2,'0')} / ${pages.length}</span></div></div>`).join('')
      for(const a of document.querySelectorAll('a'))a.href=new URL(a.getAttribute('href'),publicURL)
      await Promise.all([...document.images].map(i=>{i.loading='eager';return i.decode()}))
      await document.fonts.ready
      for(const [i,el] of [...document.querySelectorAll('.page')].entries()){
        const box=el.getBoundingClientRect()
        for(const content of el.querySelectorAll(':scope > :not(.mast,.folio)')){
          const rect=content.getBoundingClientRect()
          if(rect.top<box.top+76||rect.bottom>box.bottom-68||rect.right>box.right-36)
            throw Error('Overflow on page '+(i+1)+' height '+rect.height)
        }
      }
      return pages.length
    },{apps,publicURL,version})
    console.log('Verified',count,'page layouts')
    await page.pdf({path:root+'/Vela-Guide.pdf',preferCSSPageSize:true,printBackground:true,tagged:true,outline:true})
  }finally{await browser.close()}
}
printGuide().catch(e=>{console.error(e);process.exitCode=1})
