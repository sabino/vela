// SPDX-License-Identifier: GPL-2.0-only
// Same UIWebView and legacy JS engine as the boot screen.
(function () {
  'use strict';
  var get = function (name) { return document.getElementById('vol-' + name); };
  var screen = document.getElementById('capacity');
  var panel = document.querySelector('.wrap');
  var info = null, target = 0, buttons = [], reviewing = false, writing = false, top = 0;
  function set(name,value) { get(name).textContent = value; }
  function fmt(n) { return String(+(n/1024).toFixed(2)) + ' GiB'; }
  function bar(name,n,max) { get(name+'-bar').style.width = (100*Math.max(0,n)/max).toFixed(3)+'%'; }
  function tell(cmd) {
    var f=document.createElement('iframe');
    f.style.display='none';f.src='cascadia:'+cmd;
    document.documentElement.appendChild(f);document.documentElement.removeChild(f);
  }
  function project() {
    if(!info)return;
    var s=info, current=s.current, limit=s.upper;
    var used=(s.blocks-s.freeBlocks)/256, remaining=s.freeBlocks/256+current-target;
    var system=581205/256, total=system+s.blocks/256+current;
    var enabled=s.ready&&s.available&&!writing&&limit>current;
    get('slider').min=current;get('slider').max=Math.max(current+256,limit);get('slider').step=256;
    get('slider').value=target;get('slider').disabled=!enabled;
    get('slider').setAttribute('aria-valuetext',fmt(target));
    get('minus').disabled=!enabled||target<=current;
    get('plus').disabled=!enabled||target>=limit;
    set('device',s.ready?'iPad mini · 32 GB':'iPad mini');
    set('selected',s.current?fmt(target):'—');
    set('current',s.current?fmt(current):'—');
    set('take',fmt(target-current));
    set('summary',s.available?fmt(s.freeBlocks/256)+' available in iOS now':'Open Vela on the iPad to read its storage.');
    set('headroom',s.available?fmt(remaining):'—');
    set('free',s.available?fmt(remaining):'—');set('used',s.available?fmt(used):'—');
    set('system',s.ready?fmt(system):'—');set('lin',s.current?fmt(target):'—');
    if(s.ready){
      bar('system',system,total);bar('used',used,total);
      bar('free',remaining,total);bar('linux',target,total);
    } else {
      bar('system',0,1);bar('used',0,1);bar('free',0,1);bar('linux',0,1);
    }
    var warning='';
    if(!s.ready)warning='The current iPad, boot files and both volume sizes must be verified before a change.';
    else if(limit===current)warning='There isn’t enough room to increase Linux and leave 1 GiB free in iOS.';
    else if(remaining<2048)warning='Less than 2 GiB would remain free for iOS. Photos, app updates and downloads need space.';
    get('warning').hidden=!warning;set('warning',warning);
    set('note',s.ready?'You can select up to '+fmt(limit)+' with at least 1 GiB left free in iOS. Space is checked again before a resize.':'Refresh after checking the boot files.');
    for(var i=0;i<buttons.length;i++){
      var b=buttons[i],v=+b.getAttribute('data-mib');
      b.className=v===target?'chosen':'';
      b.disabled=!s.ready||v>limit||v<current||writing;
      b.setAttribute('aria-pressed',String(v===target));
    }
    get('review').disabled=!(enabled&&target>current&&target<=limit&&target!==s.saved);
    get('review').hidden=reviewing;
    get('review-box').hidden=!reviewing;
    get('confirm').disabled=writing;
    get('reset').hidden=!s.saved;
    get('reset').disabled=writing;
    if(reviewing){
      set('question','Set Linux to '+fmt(target)+'?');
      set('impact','Transfer '+fmt(target-current)+' from iOS. About '+fmt(remaining)+' will remain free there.');
    }
    set('result',s.saved?fmt(s.saved)+' is saved for USB maintenance. The current layout is unchanged.':'');
    if(s.saved>limit)set('result','The saved target is too large for the space available now. Choose again.');
  }
  function select(n){
    if(!info||!info.ready||writing)return;
    target=Math.min(info.upper,Math.max(info.current,info.current+Math.round((n-info.current)/256)*256));
    reviewing=false;project();
  }
  function drawOptions(){
    var el=get('options'),start=info.current;
    var choices=[start],j;
    if(start){
      for(j=1;j<=4;j++)choices.push(start+j*1024);
      if(info.upper>start&&choices.indexOf(info.upper)<0)choices.push(info.upper);
      choices.sort(function(a,b){return a-b;});
    }
    el.textContent='';buttons=[];
    choices.forEach(function (value){
      var b=document.createElement('button');
      b.type='button';b.textContent=fmt(value);b.setAttribute('data-mib',value);
      b.onclick=function(){select(value);};el.appendChild(b);buttons.push(b);
    });
  }
  window.cascadiaSpace=function(s){
    if(!s)return;
    var previous=info;info=s;writing=false;
    if(!previous||previous.current!==s.current||target>s.upper||s.result){
      target=(s.saved&&s.saved>=s.current&&s.saved<=s.upper)?s.saved:s.current;
      reviewing=false;
    }
    drawOptions();project();if(window.velaFree)window.velaFree(s);set('open-value',s.current?fmt(s.current)+' Linux':'Check');
    if(s.result==='error'||s.result==='stale')set('result',s.result==='error'?'Unable to save the target.':'Storage changed. Review the new space estimate.');
    if(s.result==='cleared')set('result','Saved target cleared.');
  };
  function open(){
    if(!screen.hidden)return;
    top=window.pageYOffset||0;panel.hidden=true;screen.hidden=false;
    window.scrollTo(0,0);tell('status');
  }
  window.cascadiaShowStorage=open;
  get('open').onclick=open;
  get('back').onclick=function(){reviewing=false;screen.hidden=true;panel.hidden=false;window.scrollTo(0,top);};
  get('minus').onclick=function(){select(target-256);};
  get('plus').onclick=function(){select(target+256);};
  get('slider').oninput=get('slider').onchange=function(){select(+this.value);};
  get('review').onclick=function(){
    if(get('review').disabled)return;
    reviewing=true;project();get('review-box').scrollIntoView(false);
  };
  get('cancel').onclick=function(){reviewing=false;project();};
  get('confirm').onclick=function(){
    if(!reviewing||writing||get('review').disabled)return;
    writing=true;reviewing=false;project();tell('storage-save:'+target);
  };
  get('reset').onclick=function(){if(!writing){writing=true;project();tell('storage-clear');}};
  get('refresh').onclick=function(){tell('status');};
  get('apps').onclick=function(){tell('storage-apps');};
}());
