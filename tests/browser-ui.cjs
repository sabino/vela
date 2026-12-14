// Exercise the touch chrome's own handlers without accessing a real profile,
// starting a browser, or sending any content to the network.
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const assert = require("node:assert/strict");
const root = path.join(__dirname, "../devices/a5/tools/desktop/mini/integration/browser/touch/content");
const read = file => fs.readFileSync(path.join(root, file), "utf8");
class Element {
  constructor(tag) {
    this.tag = tag;
    this.attrs = {};
    this.listeners = {};
    this.children = [];
    this.textContent = "";
    this.style = {};
    this.classList = {toggle() {}};
    this.value = "";
  }
  append(...children) { this.children.push(...children); }
  replaceChildren(...children) { this.children = children; }
  setAttribute(k, v) { this.attrs[k] = v; }
  removeAttribute(k) { delete this.attrs[k]; }
  addEventListener(k, callback) { this.listeners[k] = callback; }
  fire(key = "click", trusted = true) {
    return this.listeners[key]({ isTrusted: trusted, target: this, preventDefault() {} });
  }
  focus() { doc.activeElement = this; this.fire("focus"); }
  blur() { doc.activeElement = null; if (this.listeners.blur) this.fire("blur"); }
  select() {}
  stop() {}
  remove() { this.removed = true; }
  text() { return [this.textContent, ...this.children.map(x=>x.text())].join(" "); }
  button(name) {
    if (this.tag === "button" && this.text().includes(name)) return this;
    for(const n of this.children) { const found=n.button(name); if(found)return found; }
  }
}
const dom = {};
for(const m of read("main.xhtml").matchAll(/<([\w:]+)[^>]*? id="([^"]+)"/g)) {
  assert(!dom[m[2]], "duplicate id");
  dom[m[2]] = new Element(m[1]);
}
const win = new Element("window");
const docs = [], requests = [], writes = [];
let allowRemote = true;
const principal = {};
const doc = {
  getElementById: id=>dom[id],
  createElementNS: (_, tag)=>new Element(tag),
  createXULElement(tag) {
    assert.equal(tag, "browser");
    const b=new Element(tag);
    docs.push(b);
    b.isRemoteBrowser=allowRemote;
    b.browsingContext={ fullZoom:1 };
    b.addProgressListener=p=>{ b.progress=p; };
    b.removeProgressListener=()=>{};
    b.loadURI=(url,opts)=>{
      assert.equal(opts.triggeringPrincipal,principal);
      assert.equal(b.attrs.type,"content");
      assert.equal(b.attrs.remote,"true");
      assert.equal(b.isRemoteBrowser,true);
      assert.equal(new URL(url.spec).protocol,"https:");
      requests.push(url.spec); b.currentURI=url;
      b.contentTitle="<i>Untrusted page title</i>";
      const scope={isTopLevel:true};
      b.progress.onLocationChange(scope,null,url,0);
      b.progress.onSecurityChange(scope,null,4);
      b.progress.onStateChange(scope,null,10,0);
    };
    b.reload=()=>{ b.reloaded=true; };
    return b;
  }
};
dom.finding.hidden=true;
const state={STATE_IS_NETWORK:8,STATE_START:1,STATE_STOP:2,STATE_IS_SECURE:4,STATE_IS_BROKEN:16,LOCATION_CHANGE_ERROR_PAGE:32};
const test={
  document:doc, window:win, URL,
  setTimeout(fn,ms) { if(!ms)fn(); return 1; }, clearTimeout(){},
  Services:{
    obs:{
      addObserver(o){this.listener=o;},
      removeObserver(){this.listener=null;},
      notifyObservers(host,topic,mode){this.listener.observe(host,topic,mode);}
    },
    prefs:{getIntPref:()=>0},
    io:{newURI:spec=>({spec,asciiHostPort:new URL(spec).host})},
    scriptSecurityManager:{createNullPrincipal:()=>principal}
  },
  ChromeUtils:{generateQI(){},importESModule(){},registerWindowActor(name, options){
    assert.equal(name, "VelaField");
    assert(options.safeForUntrustedWebProcess);
    assert.deepEqual([...options.remoteTypes], ["web"]);
    assert.deepEqual([...options.matches],["https://*/*"]);
    assert(!options.includeChrome && options.child.events.focusin.capture);
  }},
  Ci:{nsIWebProgressListener:state,nsIWebProgress:{NOTIFY_ALL:1}},
  Components:{isSuccessCode:s=>s===0},Cr:{NS_BINDING_ABORTED:6},
  IOUtils:{readUTF8:()=>Promise.reject(),writeUTF8:async (file,text)=>{writes.push([file,text])}},
  PathUtils:{profileDir:"/mock",join:(a,b)=>a+"/"+b}
};
vm.runInNewContext(read("main.js"),test,{filename:"Browser/main.js"});
function navigate(text) {
  dom.url.focus();
  dom.url.value=text;
  dom.address.fire("submit");
}
function fieldTest() {
  const messages = [];
  const actor = (which, base)=>{
    const name="VelaField"+which;
    const code=read(name+".sys.mjs").replace("export class","class");
    return vm.runInNewContext(code+"\nnew "+name+"()",{["JSWindowActor"+which]:base, Services:test.Services});
  };
  const child = actor("Child",class {
    sendAsyncMessage(name, data){messages.push({name,data});}
  });
  const target = {localName:"input",type:"search",
    get value(){throw Error("Keyboard inspected a page field");}};
  const fire=(type,isTrusted=true)=>child.handleEvent({type,target,isTrusted});
  fire("focusin");fire("click",false);
  assert(!messages.length);
  fire("pointerdown");fire("focusin");fire("focusout");
  target.type="password";fire("click");fire("pagehide");
  target.type="checkbox";fire("click");
  target.type="text";target.autocomplete="one-time-code";fire("click");
  target.readOnly=true;fire("click");
  assert.deepEqual(messages.map(m=>m.data),["text","off","protected","off","protected"]);
  const parent = actor("Parent", class {});
  const embedderElement=docs.at(-1);
  parent.manager={documentURI:{scheme:"https"}};
  parent.browsingContext={currentWindowGlobal:parent.manager,top:{embedderElement}};
  parent.receiveMessage(messages[0]);
  parent.receiveMessage({name:"VelaField:Mode",data:"arbitrary"});
  parent.receiveMessage({name:"unrelated",data:"off"});
  assert.equal(doc.title,"Vela Browser · Typing");
  test.Services.obs.notifyObservers({}, "vela-browser-field", "protected");
  assert.equal(doc.title,"Vela Browser · Typing");
  parent.receiveMessage(messages[2]);
  assert.equal(doc.title,"Vela Browser · Private");
  parent.receiveMessage(messages[3]);
  assert.equal(doc.title,"Browser");
}
async function run(){
  win.fire("load");
  assert.equal(dom.count.textContent,"1");
  assert.equal(requests.length,0);
  for(const s of ["file:///etc/passwd","chrome://global/","javascript:void(0)","data:text/plain,value","https://me:secret@example.invalid/","about:config"])navigate(s);
  assert.equal(requests.length,0);
  dom.plus.fire("click",false);
  assert.equal(dom.count.textContent,"1");
  navigate("example.invalid/page");
  assert.equal(requests.at(-1),"https://example.invalid/page");
  assert.equal(dom.url.value,"example.invalid");
  fieldTest();
  assert(!dom.back.disabled);
  dom.more.fire();dom.sheet.button("Add to Favorites").fire();dom.sheet.button("Save").fire();
  await new Promise(done=>setImmediate(done));
  assert.equal(writes[0][0],"/mock/favorites.json");
  assert.equal(JSON.parse(writes[0][1]).at(-1).url,requests.at(-1));
  navigate("local search words");
  assert.equal(requests.at(-1),"https://duckduckgo.com/?q=local%20search%20words");
  dom.back.fire();assert.equal(dom.url.value,"example.invalid");
  dom.forward.fire();assert.equal(dom.url.value,"duckduckgo.com");
  dom.reload.fire();assert(docs[0].reloaded);
  dom.plus.fire();assert(docs[0].removed);
  dom.tabs.fire();assert(dom.sheet.text().includes("Untrusted page title"));
  dom.sheet.button("Untrusted page title").fire();
  assert.equal(dom.url.value,"duckduckgo.com");
  assert.equal(docs.filter(b=>!b.removed).length,1);
  dom.home.fire();allowRemote=false;
  const last=requests.length;
  navigate("https://page.invalid/");
  assert.equal(requests.length,last);assert(!dom.problems.hidden);
  for(let i=0;i<20;i++)dom.plus.fire();
  assert.equal(dom.count.textContent,"16");
  console.log("PASS browser controls, favorites, history, tabs, remote-only navigation and address policy");
}
run().catch(error=>{console.error(error);process.exitCode=1;});
