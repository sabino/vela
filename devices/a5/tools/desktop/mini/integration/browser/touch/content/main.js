"use strict";

// Only packaged resources run in this window. All sites use Gecko's remote
// content browser. Never evaluate page strings or insert markup from a page.
(() => {
  const $ = id => document.getElementById(id);
  const xhtml = "http://www.w3.org/1999/xhtml";
  const svgNS = "http://www.w3.org/2000/svg";
  const paths = {
    back: "M15 4 7 12 15 20",
    forward: "M9 4 17 12 9 20",
    home: "M3 11 12 3 21 11 M5 10v10h5v-6h4v6h5V10",
    search: "M17 10a7 7 0 1 1-14 0 7 7 0 1 1 14 0 M15 15l6 6",
    reload: "M20 10a8 8 0 1 0-1 7 M20 4v6h-6",
    stop: "M5 5 19 19 M5 19 19 5",
    plus: "M12 3v18 M3 12h18",
    more: "M5 12h.1 M12 12h.1 M19 12h.1",
    lock: "M6 10h12v10H6z M8 10V7a4 4 0 0 1 8 0v3 M12 14v2",
    info: "M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18 M12 11v5 M12 7.5v.1",
    star: "M12 2 15.2 8.5 22.4 9.6 17.2 14.7 18.4 22 12 18.6 5.6 22 6.8 14.7 1.6 9.6 8.8 8.5Z",
    book: "M12 6c-3-2-6-2-10-1v14c4-1 7-1 10 1 3-2 6-2 10-1V5c-4-1-7-1-10 1v14",
    share: "M5 10H4v11h16V10h-1 M12 15V2 M7 7l5-5 5 5",
    clock: "M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18 M12 7v6l4 1",
    desktop: "M2 4h20v13H2z M12 17v4 M8 21h8",
    globe: "M12 2a10 10 0 1 0 0 20 10 10 0 0 0 0-20 M2 12h20 M12 2c6 5 6 15 0 20-6-5-6-15 0-20",
    location: "M3 11 21 3 13 21 10 14Z",
    trash: "M4 6h16 M9 3h6 M6 6l1 15h10l1-15 M10 10v7 M14 10v7",
    check: "M4 12l5 5 11-11",
  };
  function node(tag, text, cls) {
    const n = document.createElementNS(xhtml,tag);
    if (text) n.textContent=text;
    if (cls) n.className=cls;
    return n;
  }
  function icon(name, size=23) {
    const glyph=document.createElementNS(svgNS,"svg");
    for(const [k,v] of Object.entries({width:size,height:size,viewBox:"0 0 24 24",fill:"none",stroke:"currentColor","stroke-width":name==="more"?3.8:2,"stroke-linecap":"round","stroke-linejoin":"round","aria-hidden":"true"}))
      glyph.setAttribute(k,v);
    const p=document.createElementNS(svgNS,"path");
    p.setAttribute("d",paths[name]);glyph.append(p);
    return glyph;
  }
  function bind(n, fn) {
    n.addEventListener("click",e=>{if(e.isTrusted)fn(e)});
  }
  function control(text,fn,cls="") {
    const n=node("button",text,cls);
    n.type="button";bind(n,fn);
    return n;
  }
  function title(text) {
    $("root").setAttribute("title",text);
    document.title=text;
  }
  let toast;
  function toastText(text) {
    $("notice").textContent=text;$("notice").hidden=false;
    clearTimeout(toast);
    toast=setTimeout(()=>{$("notice").hidden=true},2100);
  }
  const defaultTiles=[
    {name:"Vela",url:"https://sabino.pro/vela/"},
    {name:"Wikipedia",url:"https://www.wikipedia.org/"},
    {name:"Maps",url:"https://www.openstreetmap.org/"},
    {name:"DuckDuckGo",url:"https://duckduckgo.com/"},
    {name:"Mozilla",url:"https://www.mozilla.org/"},
  ];
  const themes=[
    ["#3793fc","#2546cc"],["#616675","#20222a"],["#43cf96","#0b8d7e"],
    ["#ff905c","#db4344"],["#a788fa","#5836cd"],["#40c3d8","#1778ca"]
  ];
  const clean=s=>String(s??"").replace(/[\u0000-\u001f\u007f\u061c\u200b-\u200f\u202a-\u202e\u2066-\u2069]/gu,"").slice(0,100);
  function publicURL(s) {
    if(typeof s!=="string"||s.length>8192)return null;
    try{
      const u=new URL(s);
      return u.protocol==="https:" && u.hostname && !u.username && !u.password ? u.href:null;
    }catch{return null}
  }
  function address(text) {
    text=text.trim();
    if(!text)return null;
    if(/^http:\/\//i.test(text))text="https://"+text.slice(7);
    if(/^[a-z][a-z\d.+-]*:/i.test(text)&&!/^[^/: ]+:\d+(?:\/|$)/.test(text))
      return publicURL(text);
    if(!/\s/u.test(text)&&(/^localhost(:|\/|$)/.test(text)||/^[^/]+\.[^/]+/.test(text)||text.startsWith("[")))
      return publicURL("https://"+text);
    return "https://duckduckgo.com/?q="+encodeURIComponent(text);
  }
  function host(url) {
    try{return Services.io.newURI(url).asciiHostPort}catch{return ""}
  }
  let bookmarks=defaultTiles.slice(), visits=[], requested=false, editing=false;
  let tabs=[],current=null,engine=null,progress=null,loading=false,problem=false,secure=false;
  let favoritesFile, saveChain=Promise.resolve(), pending="", activeFinder=null;
  const MAX_TABS=16, MAX_MARKS=40;
  function updateBookmarks() {
    const content=JSON.stringify(bookmarks);
    saveChain=saveChain.then(()=>IOUtils.writeUTF8(favoritesFile,content,{tmpPath:favoritesFile+".tmp"}))
      .catch(()=>toastText("Couldn’t save Favorites."));
  }
  function showSheet(label) {
    const menu=$("sheet");menu.replaceChildren();
    const top=node("div",null,"sheethead");
    const x=control("",dismiss);x.append(icon("stop",19));x.setAttribute("aria-label","Close");
    top.append(node("h2",label),x);menu.append(top);
    $("veil").hidden=false;
    menu.scrollTop=0;
    return menu;
  }
  function dismiss() {
    $("veil").hidden=true;
    $("sheet").replaceChildren();
    title("Browser");
  }
  function row(parent,glyph,name,desc,fn,cls=""){
    const b=control("",fn,"row "+cls);
    const lab=node("span",null,"labels");
    lab.append(node("span",clean(name),"label"));
    if (desc)lab.append(node("span",clean(desc),"url"));
    if(glyph)b.append(icon(glyph,21));
    b.append(lab);parent.append(b);return b;
  }
  function updateAddress(){
    const s=current?.url||"";
    const field=$("url");
    if(document.activeElement!==field)field.value=s?host(s):"";
    $("back").disabled=!current||(!problem&&current.at<=0&&!current.url);
    $("forward").disabled=!current||current.at>=current.entries.length-1;
    $("count").textContent=String(tabs.length);
    $("reload").replaceChildren(icon(loading?"stop":"reload",20));
    $("reload").disabled=!(s||problem||loading);
    $("trust").replaceChildren(icon(!s?"search":secure&&!problem&&!loading?"lock":"info",19));
    $("trust").classList.toggle("secure",secure&&!problem&&!loading);
    $("root").setAttribute("busy",String(loading));
  }
  function removeEngine(){
    if(engine){
      endFind();
      const old=engine;
      engine=null;
      try{old.removeProgressListener(progress)}catch{}
      try{old.stop()}catch{}
      old.remove();progress=null;
    }
    loading=false;secure=false;pending="";
  }
  function emptyPage(){
    removeEngine();endFind();dismiss();problem=false;
    $("stage").setAttribute("hidden","true");
    $("problems").hidden=true;
    $("start").hidden=false;
    editing=false;
    current.url="";current.name="";
    drawStart();updateAddress();
  }
  function failed(msg) {
    loading=false;problem=true;secure=false;
    $("stage").setAttribute("hidden","true");
    $("start").hidden=true;
    $("reason").textContent=msg;
    $("problems").hidden=false;
    updateAddress();
  }
  function rememberLocation(url){
    if(!url)return;
    if(current.entries[current.at]!==url){
      current.entries.splice(current.at+1);
      current.entries.push(url);
      if(current.entries.length>48)current.entries.shift();
      current.at=current.entries.length-1;
    }
    current.url=url;
    current.name=host(url);
  }
  function finished(b){
    if(engine!==b||problem)return;
    let uri;
    try{uri=publicURL(b.currentURI.spec)}catch{}
    if(!uri)return;
    if(!current.url||uri!==current.url)rememberLocation(uri);
    const name=clean(b.contentTitle)||host(uri);
    current.name=name;
    try{b.browsingContext.fullZoom=current.zoom}catch{}
    visits=visits.filter(v=>v.url!==uri);
    visits.unshift({url:uri,name});
    visits.length=Math.min(40,visits.length);
    loading=false;pending="";
    updateAddress();
  }
  function ensureEngine() {
    if(engine)return engine;
    const b=document.createXULElement("browser");
    b.setAttribute("type","content");
    b.setAttribute("remote","true");
    b.setAttribute("maychangeremoteness","true");
    b.setAttribute("flex","1");
    b.setAttribute("primary","true");
    $("stage").append(b);
    if(!b.isRemoteBrowser||!b.browsingContext||typeof b.loadURI!=="function"){
      b.remove();throw Error("Remote browser unavailable");
    }
    engine=b;
    const state=Ci.nsIWebProgressListener;
    progress={
      QueryInterface: ChromeUtils.generateQI(["nsIWebProgressListener","nsISupportsWeakReference"]),
      onLocationChange(p,r,u,flags){
        if(engine!==b||!p.isTopLevel)return;
        if(flags&state.LOCATION_CHANGE_ERROR_PAGE){
          failed("Check Wi-Fi and the site’s secure address.");
          return;
        }
        if(u.spec==="about:blank")return;
        if (document.activeElement?.localName !== "input") title("Browser");
        const url=publicURL(u.spec);
        if(!url){b.stop();failed("This view opens secure web pages only.");return;}
        secure=false;
        rememberLocation(url);
        updateAddress();
      },
      onSecurityChange(p,r,flags){
        if(engine!==b||!p.isTopLevel)return;
        secure=Boolean(flags&state.STATE_IS_SECURE)&&!(flags&state.STATE_IS_BROKEN);
        updateAddress();
      },
      onStateChange(p,r,flags,status){
        if(engine!==b||!p.isTopLevel||!(flags&state.STATE_IS_NETWORK))return;
        if(flags&state.STATE_START){
          loading=true;secure=false;updateAddress();
        }
        if(flags&state.STATE_STOP && !problem){
          if(!Components.isSuccessCode(status)&&status!==Cr.NS_BINDING_ABORTED){
            failed("Check Wi-Fi or try the page again.");
            return;
          }
          finished(b);
        }
      },
      onProgressChange(){},onStatusChange(){},onContentBlockingEvent(){}
    };
    b.addProgressListener(progress,Ci.nsIWebProgress.NOTIFY_ALL);
    b.addEventListener("pagetitlechanged",()=>{if(!loading)finished(b)});
    b.addEventListener("oop-browser-crashed",()=>{if(engine===b)failed("The page stopped. Close unused apps and reload.")});
    return b;
  }
  function visit(url,history=true) {
    const u=publicURL(url);
    if(!u){toastText("Enter an HTTPS address or search term.");return;}
    dismiss();endFind();$("url").blur();problem=false;
    $("start").hidden=true;$("problems").hidden=true;
    $("stage").removeAttribute("hidden");
    loading=true;secure=false;pending=u;
    if(history)rememberLocation(u);
    else current.url=u;
    updateAddress();
    try{
      const b=ensureEngine();
      b.loadURI(Services.io.newURI(u),{triggeringPrincipal:Services.scriptSecurityManager.createNullPrincipal({})});
    }catch{failed("The browser couldn’t start a page. Try again.")}
  }
  function go(delta){
    const i=current.at+delta;
    if(i<0){current.at=-1;emptyPage();return;}
    if(i>=current.entries.length)return;
    current.at=i;
    visit(current.entries[i],false);
  }
  function newTab(){
    if(tabs.length>=MAX_TABS){toastText("Close a tab to open another.");return;}
    const t={url:"",name:"",entries:[],at:-1,zoom:1};
    tabs.push(t);current=t;
    emptyPage();
  }
  function switchTab(t){
    dismiss();
    if(current===t)return;
    removeEngine();current=t;
    if(t.url)visit(t.url,false);else emptyPage();
  }
  function closeTab(t){
    const i=tabs.indexOf(t);if(i<0)return;
    tabs.splice(i,1);
    if(!tabs.length){newTab();return;}
    if(current===t)switchTab(tabs[Math.min(i,tabs.length-1)]);
    updateAddress();
    if(!current.url)drawStart();
    tabSheet();
  }
  function tabSheet(){
    const menu=showSheet("Tabs");
    row(menu,"plus","New tab","",newTab);
    for(const t of tabs){
      const line=node("div",null,"row"+(current===t?" active":""));
      const open=control("",()=>switchTab(t),"labels");
      open.style.flexDirection="column";open.style.alignItems="start";
      open.append(node("span",t.name||"Start Page","label"));
      if(t.url)open.append(node("span",host(t.url),"url"));
      const close=control("",()=>closeTab(t));
      close.setAttribute("aria-label","Close tab");
      close.append(icon("stop",18));
      line.append(open,close);menu.append(line);
    }
    menu.append(node("p","Only the selected page stays in memory. Switching tabs reloads the page and can clear unsent text."));
  }
  function drawStart(){
    const tiles=$("tiles");tiles.replaceChildren();
    $("edit").textContent=editing?"Finish":"Edit";
    for(const [i,b] of bookmarks.entries()){
      const tile=control("",()=>{
        if(!editing)visit(b.url);else favoriteEdit(i);
      },"tile");
      const mark=node("span",null,"brand");
      const [a,c]=themes[i%themes.length];
      mark.style.background="linear-gradient(155deg,"+a+","+c+")";
      if(b.url==="https://www.openstreetmap.org/")mark.append(icon("location",40));
      else if(b.url==="https://duckduckgo.com/")mark.append(icon("search",39));
      else mark.textContent=(Array.from(b.name)[0]||"•").toUpperCase();
      if(editing)mark.append(node("span","…","remove"));
      tile.append(mark,node("span",b.name));tiles.append(tile);
    }
    if(bookmarks.length<MAX_MARKS){
      const tile=control("",()=>favoriteEdit(-1),"tile");
      const mark=node("span",null,"brand add");mark.append(icon("plus",31));
      tile.append(mark,node("span","Add"));tiles.append(tile);
    }
    $("recent").hidden=!visits.length;
    $("visits").replaceChildren();
    for(const v of visits.slice(0,4))row($("visits"),"clock",v.name,host(v.url),()=>visit(v.url));
    const others=tabs.filter(t=>t!==current&&t.url);
    $("resume").hidden=!others.length;
    $("others").replaceChildren();
    for(const t of others.slice(-4))row($("others"),"globe",t.name,host(t.url),()=>switchTab(t));
  }
  function favoriteEdit(i){
    const f=i>=0?bookmarks[i]:current;
    if(i<0&&bookmarks.length>=MAX_MARKS){toastText("Remove a favorite to make room.");return;}
    const menu=showSheet(i>=0?"Edit Favorite":"New Favorite");
    const label=node("input"),link=node("input");
    label.value=f.name||"";link.value=f.url||"";
    label.maxLength=60;link.maxLength=2048;
    label.placeholder="Name";link.placeholder="https://example.com";
    label.setAttribute("aria-label","Favorite name");link.setAttribute("aria-label","Address");
    for(const field of [label,link]){entryFocus(field);menu.append(field)}
    row(menu,"check","Save","",()=>{
      const url=publicURL(/^https:\/\//i.test(link.value.trim())?link.value.trim():"https://"+link.value.trim());
      if(!url||url.length>2048||(/^[a-z][a-z0-9+.-]*:/i.test(link.value.trim())&&!/^https:/i.test(link.value.trim()))){toastText("Enter a valid HTTPS address.");return;}
      const mark={url,name:clean(label.value.trim())||host(url)};
      if(i>=0)bookmarks[i]=mark;else bookmarks.push(mark);
      updateBookmarks();dismiss();drawStart();toastText("Favorite saved");
    });
    if(i>=0)row(menu,"trash","Remove Favorite","",()=>{
      bookmarks.splice(i,1);updateBookmarks();dismiss();drawStart();
    },"danger");
  }
  function entryFocus(field){
    field.addEventListener("focus",()=>title("Vela Browser · Address"));
    field.addEventListener("blur",()=>title("Browser"));
  }
  function endFind(){
    if(!$("finding").hidden){
      try{activeFinder?.removeSelection(false);activeFinder?.removeResultListener(lookup)}catch{}
      activeFinder=null;$("matches").textContent="";
      $("finding").hidden=true;
      $("query").value="";
    }
  }
  const lookup={
    onFindResult(value) {
      if(!engine||$("finding").hidden||value.searchString!==$("query").value)return;
      if(value.result===Ci.nsITypeAheadFind.FIND_NOTFOUND)$("matches").textContent="No results";
      else $("matches").textContent="Found";
    },
    onMatchesCountResult(result) {
      if(!engine||$("finding").hidden||result.searchString!==$("query").value)return;
      $("matches").textContent=result.total<0?"Many":result.total===0?"No results":result.current+" of "+result.total;
    },
    onHighlightFinished(){},onCurrentSelection(){},onSelectionChange(){}
  };
  function find(backward=false){
    if(!$("query").value||!engine)return;
    try{
      const text=$("query").value;
      const finder=engine.finder;
      if(activeFinder!==finder){
        activeFinder=finder;
        finder.addResultListener(lookup);
      }
      if(finder.searchString!==text){
        finder.fastFind(text,false,true);
        finder.highlight(true,text,false);
      }else finder.findAgain(text,backward,false,true);
    }catch{toastText("Find is unavailable on this page.")}
  }
  function showDesktop(){
    const menu=showSheet("Desktop LibreWolf");
    menu.append(node("p","Close the touch window and start the full LibreWolf interface for add-ons, downloads and advanced settings. It can take several minutes on this iPad."));
    menu.append(node("p","The desktop window uses a different profile. Your current tabs will close. The next launch will return to touch mode."));
    row(menu,"desktop","Start desktop browser","",async()=>{
      if(requested)return;
      requested=true;
      try{
        await saveChain;
        await IOUtils.writeUTF8(PathUtils.join(PathUtils.profileDir,"desktop-request"),"desktop");
        window.close();
      }catch{requested=false;toastText("Couldn’t start the desktop browser.")}
    });
    row(menu,"stop","Cancel","",dismiss);
  }
  function more(){
    const menu=showSheet("Browser");
    if(engine&&!problem){
      const z=node("div",null,"zoom");
      const percent=node("span",Math.round(current.zoom*100)+"%");
      function setZoom(v){
        try{
          current.zoom=Math.max(.6,Math.min(2,Math.round(v*10)/10));
          engine.browsingContext.fullZoom=current.zoom;
          percent.textContent=Math.round(current.zoom*100)+"%";
        }catch{toastText("Zoom is unavailable.")}
      }
      z.append(control("A−",()=>setZoom(current.zoom-.1)),percent,control("A+",()=>setZoom(current.zoom+.1)));
      menu.append(z);
      row(menu,"star","Add to Favorites","",()=>favoriteEdit(-1));
      row(menu,"search","Find on Page","",()=>{
        dismiss();$("finding").hidden=false;$("query").focus();
      });
      row(menu,"share","Copy Address","",()=>{
        try{
          Cc["@mozilla.org/widget/clipboardhelper;1"].getService(Ci.nsIClipboardHelper).copyString(current.url);
          dismiss();toastText("Address copied");
        }catch{toastText("Clipboard unavailable.")}
      });
    }
    row(menu,"home","Start Page","",()=>{current.at=-1;emptyPage()});
    row(menu,"book","Favorites",String(bookmarks.length)+" saved",()=>{
      const folder=showSheet("Favorites");
      for(const b of bookmarks)row(folder,"star",b.name,host(b.url),()=>visit(b.url));
      row(folder,"plus","New Favorite","",()=>favoriteEdit(-1));
    });
    row(menu,"clock","History","This session",()=>{
      const past=showSheet("History");
      if(!visits.length)past.append(node("p","No pages visited in this session."));
      for(const v of visits)row(past,"clock",v.name,host(v.url),()=>visit(v.url));
      if(visits.length)row(past,"trash","Clear History","",()=>{visits=[];dismiss();drawStart()},"danger");
    });
    row(menu,"desktop","Desktop LibreWolf","Full browser and extensions",showDesktop);
    row(menu,"stop","Close Browser","",async()=>{await saveChain;window.close()},"danger");
  }
  function boot(){
    // The standalone toolkit does not load Firefox's desktop glue. Register
    // its own built-in actors before creating the first remote web frame.
    try {
      ChromeUtils.importESModule("resource://gre/modules/ActorManagerParent.sys.mjs");
    } catch {
      toastText("Some browser tools are unavailable.");
    }
    try {
      const focus = {observe(host, topic, mode) {
        if (!engine || host !== engine || topic !== "vela-browser-field" ||
            problem || !$("veil").hidden ||
            document.activeElement?.localName === "input") return;
        title(mode === "protected" ? "Vela Browser · Private" :
              mode === "text" ? "Vela Browser · Typing" : "Browser");
      }};
      Services.obs.addObserver(focus,"vela-browser-field");
      window.addEventListener("unload",()=>{
        Services.obs.removeObserver(focus,"vela-browser-field");
      }, {once:true});
      ChromeUtils.registerWindowActor("VelaField", {
        // Accept only three fixed keyboard modes from HTTPS web frames.
        safeForUntrustedWebProcess:true,
        remoteTypes:["web"],
        parent: {esModuleURI:"resource://vela/VelaFieldParent.sys.mjs"},
        child: {
          esModuleURI:"resource://vela/VelaFieldChild.sys.mjs",
          events: {
            pointerdown: {capture:true,mozSystemGroup:true},
            click: {capture:true,mozSystemGroup:true},
            focusin: {capture:true,mozSystemGroup:true},
            focusout: {capture:true,mozSystemGroup:true},
            pagehide: {capture:true,mozSystemGroup:true}
          }
        },
        matches:["https://*/*"],
        allFrames:true
      });
    } catch {
      // The system keyboard remains available from the status bar.
    }
    for(const id of ["back","forward","home","plus","more"])$(id).append(icon(id));
    for(const id of ["earlier","later","endFind"])$(id).append(icon(id==="earlier"?"back":id==="later"?"forward":"stop"));
    $("warning").append(icon("globe",50));
    bind($("back"),()=>go(-1));bind($("forward"),()=>go(1));
    bind($("plus"),newTab);bind($("more"),more);bind($("tabs"),tabSheet);
    bind($("edit"),()=>{editing=!editing;drawStart()});
    bind($("clear"),()=>{visits=[];drawStart()});
    bind($("home"),()=>{current.at=-1;emptyPage()});
    bind($("retry"),()=>{const url=pending||current.url;removeEngine();if(url)visit(url,false);else emptyPage()});
    bind($("reload"),()=>{
      if(loading){engine?.stop();loading=false;updateAddress()}
      else if(engine&&!problem)engine.reload();
      else if(current.url)visit(current.url,false);
    });
    bind($("trust"),()=>{
      if(!current.url){$("url").focus();return}
      const m=showSheet("Page Information");
      m.append(node("p",secure&&!problem&&!loading?"Gecko reports a secure connection.":"No verified connection for this view."));
      m.append(node("p",current.url));
    });
    bind($("earlier"),()=>find(true));bind($("later"),()=>find(false));bind($("endFind"),endFind);
    bind($("veil"),e=>{if(e.target===$("veil"))dismiss()});
    entryFocus($("url"));entryFocus($("query"));
    $("url").addEventListener("focus",e=>{
      e.target.value=current?.url||"";e.target.select();
    });
    $("url").addEventListener("blur",()=>setTimeout(updateAddress,0));
    $("address").addEventListener("submit",e=>{e.preventDefault();visit(address($("url").value))});
    let findTimer;
    $("query").addEventListener("input",()=>{
      clearTimeout(findTimer);
      $("matches").textContent="";
      if(!$("query").value)activeFinder?.removeSelection(false);
      else findTimer=setTimeout(()=>find(),260);
    });
    $("query").addEventListener("keydown",e=>{if(e.key==="Enter")find(e.shiftKey)});
    window.addEventListener("keydown",e=>{
      if(!e.isTrusted)return;
      if(e.key==="Escape"){
        if(!$("veil").hidden)dismiss();
        else if(!$("finding").hidden)endFind();
        else $("url").blur();
        return;
      }
      if(!e.ctrlKey&&!e.metaKey)return;
      switch(e.key.toLowerCase()){
        case "l":$("url").focus();$("url").select();break;
        case "f":if(!engine)return;$("finding").hidden=false;$("query").focus();break;
        case "t":newTab();break;
        case "w":closeTab(current);break;
        case "r":engine?.reload();break;
        default:return;
      }
      e.preventDefault();
    });
    newTab();
    try{
      favoritesFile=PathUtils.join(PathUtils.profileDir,"favorites.json");
      IOUtils.readUTF8(favoritesFile).then(text=>{
        if(text.length>180000)return;
        const values=JSON.parse(text);
        if(!Array.isArray(values))return;
        bookmarks=values.filter(v=>v&&publicURL(v.url)&&typeof v.name==="string").slice(0,MAX_MARKS).map(v=>({url:publicURL(v.url),name:clean(v.name)}));
        drawStart();
      }).catch(()=>{});
    }catch{}
    const start=Services.prefs.getIntPref("vela.startMode",0);
    if(start===1)visit("https://www.openstreetmap.org/");
    else if(start===2)visit("https://auth.openai.com/codex/device");
  }
  window.addEventListener("load",boot,{once:true});
})();
