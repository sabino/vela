// Test the exact HTML included with the iOS build using only sample status.
const { chromium }=require("playwright-core");
const { pathToFileURL }=require("node:url");
const assert=require("node:assert/strict");
const dir=process.argv[2];
(async()=>{
 const b=await chromium.launch({executablePath:process.env.CHROMIUM||"/usr/bin/chromium",args:["--disable-gpu"]});
 try{
  for (const [width,height] of [[768,1024],[1024,768]]){
   const page=await b.newPage({viewport:{width,height},hasTouch:true,isMobile:true});
   const issues=[];
   page.on("pageerror", e=>issues.push(e.message));
   await page.addInitScript(()=>{
    window.actions=[];
    const append=Element.prototype.appendChild;
    Element.prototype.appendChild=function(n){
     if(n.tagName==="IFRAME"&&n.src.startsWith("cascadia:"))window.actions.push(n.src);
     return append.apply(this,arguments);
    };
   });
   await page.goto(pathToFileURL(dir+"/index.html").href);
   const s={ready:true,available:true,current:4096,blocks:6111659,freeBlocks:1405252,upper:8448,result:"",saved:0};
   await page.evaluate(s=>{
    window.cascadiaStatus({model:'iPad2,5',build:'13G36',volumeMiB:4096,root:1,manifest:1,
      files:['Kernel','RAM disk','Device tree','Loader','Boot'].map(path=>({path,ok:1,have:'test1234',want:'test1234'})),
      release:'1.0',kernel:'vela',switchable:1,repair:0},.92);
    window.cascadiaSpace(s);
   },s);
   const snap=name=>page.screenshot({path:dir+'/'+name+'-'+width+'.png',fullPage:true});
   assert(await page.isEnabled('#boot'));
   await snap('launcher');
   assert((await page.locator('#updated').boundingBox()).y < height-12);
   await page.tap('#theme');
   await snap('night');
   await page.tap('#kernel-open');
   assert(await page.isDisabled('#pick-vela'));
   assert(await page.isEnabled('#pick-original'));
   await snap('kernels');
   await page.tap('#pick-original');
   await snap('confirm');
   await page.tap('#cancel');
   assert(!(await page.evaluate(()=>window.actions.some(a=>a.includes('select-')))));
   await page.tap('#pick-original');
   await page.tap('#accept');
   assert.equal(await page.evaluate(()=>window.actions.at(-1)), 'cascadia:select-original');
   await page.evaluate(()=>{
     window.velaResult(true);
     window.sampleStatus={model:'iPad2,5',build:'13G36',volumeMiB:4096,root:1,manifest:1,
       files:['/kernelcache','/ramdisk','/devicetree','/var/root/cascadia/kloader','/var/root/cascadia/ibec'].map(path=>({path,ok:1})),
       kernel:'original',switchable:1,repair:0};
     window.cascadiaStatus(window.sampleStatus,.92);
   });
   assert(await page.isDisabled('#pick-original'));
   await page.tap('#kernel-back');
   await page.tap('#theme');
   await page.tap('#checks-open');
   assert.equal(await page.locator('#details .fact').count(),8);
   await snap('checks');
   await page.tap('#verify');
   assert.equal(await page.evaluate(()=>window.actions.at(-1)),'cascadia:verify');
   await page.evaluate(()=>{window.velaResult(true);window.cascadiaStatus(window.sampleStatus,.92);});
   assert.match(await page.textContent('#verify-result'),/verified/);
   await page.tap('#checks-back');
   await page.evaluate(()=>window.cascadiaStatus({...window.sampleStatus,repair:1},.92));
   assert(await page.isDisabled('#boot'));
   await page.evaluate(()=>window.cascadiaStatus({...window.sampleStatus,manifest:0},.92));
   assert(await page.isDisabled('#boot'));
   await page.evaluate(()=>window.cascadiaStatus(window.sampleStatus,.92));
   await page.tap('#vol-open');
   assert(await page.isVisible('#capacity'));
   assert(await page.isDisabled('#vol-review'));
   await page.tap('#vol-options button[data-mib="8192"]');
   assert.equal(await page.textContent('#vol-selected'),'8 GiB');
   assert.equal(await page.textContent('#vol-headroom'),'1.36 GiB');
   assert(await page.isVisible('#vol-warning'));
   await page.waitForTimeout(230);
   await snap('storage');
   await page.tap('#vol-review');
   assert.equal(await page.isVisible('#vol-review-box'),true);
   await snap('review');
   await page.tap('#vol-cancel');
   assert(!(await page.evaluate(()=>window.actions.some(x=>x.includes("storage-save")))));
   await page.tap('#vol-review');await page.tap('#vol-confirm');
   assert.equal(await page.evaluate(()=>window.actions.at(-1)),'cascadia:storage-save:8192');
   await page.evaluate(s=>window.cascadiaSpace({...s,result:'saved',saved:8192}),s);
   await page.tap('#vol-reset');
   assert.equal(await page.evaluate(()=>window.actions.at(-1)),'cascadia:storage-clear');
   await page.evaluate(s=>window.cascadiaSpace({...s,saved:0,result:'cleared',upper:4096,freeBlocks:260000}),s);
   assert(await page.isDisabled('#vol-review')&&await page.isDisabled('#vol-plus'));
   await page.evaluate(s=>window.cascadiaSpace({...s,current:8192,blocks:5063083,freeBlocks:356676,upper:8448}),s);
   assert.equal(await page.textContent('#vol-current'),'8 GiB');
   await page.tap('#vol-plus');assert.equal(await page.textContent('#vol-selected'),'8.25 GiB');
   await page.evaluate(s=>window.cascadiaSpace({...s,ready:false,available:false}),s);
   assert(await page.isDisabled('#vol-review')&&await page.isDisabled('#vol-minus'));
   assert.equal(await page.evaluate(()=>document.documentElement.scrollWidth),width);
   await page.tap('#vol-back');assert(await page.isVisible('#boot'));
   assert(!(await page.evaluate(()=>window.actions.includes("cascadia:boot"))));
   await page.tap('#boot');
   await page.waitForTimeout(950);
   let r=await page.locator('#boot').boundingBox();
   await page.mouse.move(r.x+80,r.y+20);
   await page.mouse.down();
   await page.waitForTimeout(250);
   await page.mouse.move(r.x+12,r.y+20);
   await page.waitForTimeout(1080);
   await page.mouse.up();
   assert(!await page.evaluate(()=>window.actions.includes("cascadia:boot")));
   await page.mouse.move(r.x+90,r.y+28);
   await page.mouse.down();await page.waitForTimeout(1360);await page.mouse.up();
   assert.equal(await page.evaluate(()=>window.actions.filter(a=>a==="cascadia:boot").length),1);
   assert.deepEqual(issues,[]);
   console.log('PASS touch, kernel choice, verification, growth, error states, short tap, drag cancel, hold-only start, width',width);
   await page.close();
  }
 }finally{await b.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
