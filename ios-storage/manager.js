// SPDX-License-Identifier: GPL-2.0-only
// iOS 9 UIWebView. Only the installed app can act on the fixed bridge verbs.
(function(){
  'use strict';
  var by=function(id){return document.getElementById(id);};
  function text(id,v){by(id).textContent=v;}
  var home=document.querySelector('.wrap'),boot=by('boot'),sheet=by('confirm');
  var state=null, ready=false, pending='', choice='', refreshing=true, night=false;
  var started=0, tick=0, x0=0, y0=0, lastTouch=0, timer=0;
  var labels={'/kernelcache':'Linux kernel','/ramdisk':'Startup disk','/devicetree':'Device tree',
    '/var/root/cascadia/kloader':'Linux loader','/var/root/cascadia/ibec':'Boot image'};
  var names={vela:'Accelerated',original:'Original'};
  var report=[],prompted=false;
  function tell(cmd){
    var f=document.createElement('iframe');
    f.style.display='none';f.src='cascadia:'+cmd;
    document.documentElement.appendChild(f);
    document.documentElement.removeChild(f);
  }
  function fit(){
    document.querySelector('.scene').setAttribute('viewBox',window.innerWidth>=900?'126 -132 506 502':'0 0 680 370');
  }
  fit();window.addEventListener('resize',fit);
  function stamp(){
    var d=new Date(),m=d.getMinutes();
    return d.getHours()+':'+(m<10?'0':'')+m;
  }
  function toast(message){
    clearTimeout(timer);text('toast',message);by('toast').hidden=false;
    timer=setTimeout(function(){by('toast').hidden=true;},3200);
  }
  window.velaTheme=function(value){
    night=!!value;
    document.documentElement.className=night?'night':'';
    by('theme').setAttribute('aria-label',night?'Use light appearance':'Use dark appearance');
    by('theme').setAttribute('aria-pressed',night?'true':'false');
  };
  by('theme').onclick=function(){window.velaTheme(!night);tell(night?'theme-dark':'theme-light');};
  function leave(){
    by('toast').hidden=true;
    cancel();by('kernels').hidden=by('checks').hidden=true;
    home.hidden=false;window.scrollTo(0,0);
  }
  window.showPanel=function(id){
    if(id!=='checks'&&id!=='kernels')return;
    by('toast').hidden=true;
    cancel();home.hidden=true;
    by('checks').hidden=id!=='checks';by('kernels').hidden=id!=='kernels';
    by('capacity').hidden=true;window.scrollTo(0,0);
  };
  by('checks-open').onclick=function(){window.showPanel('checks');};
  by('kernel-open').onclick=function(){window.showPanel('kernels');};
  by('kernel-back').onclick=by('checks-back').onclick=leave;
  function refresh(){
    if(pending||refreshing)return;
    refreshing=true;cancel();controls();tell('status');
  }
  by('refresh').onclick=refresh;
  window.velaFree=function(s){
    text('space',s&&s.available?(+(s.freeBlocks/262144).toFixed(2))+' GiB':'—');
  };
  function controls(){
    var inactive=!!pending||refreshing;
    document.body.className=refreshing?'refreshing':'';
    boot.disabled=!ready||inactive;
    by('refresh').disabled=inactive;
    by('verify').disabled=inactive||!state||!state.switchable||!!state.repair;
    text('verify',pending==='verify'?'Verifying…':'Verify both kernels');
    ['vela','original'].forEach(function(id){
      var el=by('pick-'+id),selected=!!state&&state.kernel===id&&!state.repair;
      el.className='lineitem profile'+(selected?' selected':'');
      el.setAttribute('aria-pressed',selected?'true':'false');
      el.disabled=inactive||!state||!state.switchable||selected;
    });
    by('vol-open').disabled=!!pending;
    by('checks-back').disabled=by('kernel-back').disabled=!!pending;
  }
  function detail(title,value,tone){
    var row=document.createElement('div');row.className='fact';
    var k=document.createElement('span'),v=document.createElement('span');
    k.textContent=title;v.textContent=value;v.className='tail '+(tone||'');
    row.appendChild(k);row.appendChild(v);by('details').appendChild(row);
    report.push(title+'  '+value);
  }
  window.cascadiaStatus=function(s,battery){
    refreshing=false;state=s||null;cancel();
    by('details').textContent='';report=['Vela 1.6.0  ·  '+stamp()];
    var items=s && Array.isArray(s.files)?s.files:[];
    var id=s&&s.kernel,model=s&&s.model==='iPad2,5'&&s.build==='13G36';
    var valid=0,total=items.length,percent=battery>=0?Math.round(battery*100):-1;
    var low=percent>=0&&percent<10;
    var device=model?'iPad mini':s&&s.model?s.model:'Unknown device';
    var version=model?'9.3.5':s&&s.build?s.build:'—';
    text('device',device);text('os',version);text('battery',percent>=0?percent+'%':'—');
    var kernel=names[id]||'Current';
    text('kernel-value',s&&s.repair?'Review selection':s?kernel:'Unavailable');
    text('profile-note',names[id]?kernel+' kernel · 6.12.0':s?'Current kernel':'Status unavailable');
    detail('Device',device+' · iOS '+version);
    detail('Linux volume',s&&s.volumeMiB?(s.volumeMiB/1024)+' GiB':'Missing');
    detail('System helper',s&&s.root?'Available':'Unavailable',s&&s.root?'cleared':'incomplete');
    items.forEach(function(f){
      if(f.ok)valid++;
      detail(labels[f.path]||'Startup file',f.ok?'Verified':'Check failed',f.ok?'cleared':'incomplete');
    });
    report.push('Kernel  '+kernel);
    var problem=!s?'Couldn’t contact the system helper. Refresh to try again.':
      !model?'This build needs an iPad mini 1 running iOS 9.3.5.':
      !s.root?'The system helper needs to be restored over USB.':
      !(s.volumeMiB>=1024)?'Check the Linux volume before starting.':
      s.repair?'Open Kernel and select a verified version to finish the previous switch.':
      !s.manifest||valid!==5||total!==5||id==='unknown'?'Open Diagnostics to check the startup files.':'';
    ready=!problem;
    text('summary',ready?'5 files verified':'Needs review');
    text('state',ready?(low?'Low battery':'Ready to start'):'Check required');
    by('ocean').className='sea '+(ready&&!low?'ready':'blocked');
    text('boot-note',problem||(low?'Connect power before starting Linux.':'Starting Linux closes iOS. Save your work first.'));
    text('hold',pending==='boot'?'Starting…':ready?'Hold to start':'Unavailable');
    text('updated','Checked at '+stamp());
    text('check-summary',problem||'All five startup files match this iPad’s installation.');
    text('kernel-note',pending.indexOf('select-')===0?'Checking both images and saving your selection…':
        s&&s.repair?'The last switch was interrupted. Choose a kernel to finish safely.':
        s&&s.switchable?'The selected kernel will be used the next time you start Linux.':
        'Only the installed kernel is available. An alternate image must be verified over USB.');
    controls();
  };
  window.logText=function(){return report.join('\n');};
  by('copy').onclick=function(){tell('copy');toast('Diagnostic summary copied');};
  function run(cmd){
    if(pending||refreshing)return;
    if(cmd==='boot'&&!ready)return;
    pending=cmd;controls();
    if(cmd==='boot'){text('hold','Starting…');text('boot-note','Checking startup files. The screen will go dark as Linux starts.');}
    if(cmd==='verify')text('verify-result','Reading the two stored kernels…');
    if(cmd.indexOf('select-')===0)text('kernel-note','Verifying both kernels and saving your selection…');
    tell(cmd);
  }
  window.velaResult=function(ok){
    var cmd=pending;pending='';refreshing=true;cancel();
    if(cmd==='verify'){
      text('verify-result',ok?'Both kernel images verified at '+stamp()+'.':'Verification failed. Keep the current kernel and check the files over USB.');
      by('verify-result').className=ok?'foot cleared':'foot incomplete';
    }else if(cmd.indexOf('select-')===0){
      toast(ok?names[cmd.slice(7)]+' selected':'Couldn’t change the kernel. Check Diagnostics.');
    }else if(cmd==='boot'){toast('Linux did not start. Check Diagnostics.');}
    controls();
  };
  function confirmAction(cmd,title,body,action){
    if(pending||refreshing||choice)return;
    choice=cmd;text('question',title);text('effect',body);text('accept',action);
    sheet.hidden=false;by('cancel').focus();
  }
  function select(id){
    if(!state||!state.switchable||by('pick-'+id).disabled)return;
    confirmAction('select-'+id,'Use '+names[id]+'?', 'Vela will verify both local images before switching. Your Linux volume and data stay in place.','Use '+names[id]);
  }
  by('pick-vela').onclick=function(){select('vela');};
  by('pick-original').onclick=function(){select('original');};
  by('verify').onclick=function(){run('verify');};
  by('cancel').onclick=function(){choice='';sheet.hidden=true;};
  by('accept').onclick=function(){var c=choice;choice='';sheet.hidden=true;if(c)run(c);};
  function progress(value){
    var t='scaleX('+Math.max(0,Math.min(1,value))+')';
    by('fill').style.webkitTransform=t;by('fill').style.transform=t;
  }
  function cancel(){
    if(tick)window.cancelAnimationFrame(tick);
    tick=0;started=0;progress(0);
    if(!pending)text('hold',ready?'Hold to start':'Unavailable');
  }
  window.velaCancel=function(){cancel();by('cancel').onclick();};
  function advance(){
    if(!started||!ready||pending||document.hidden){cancel();return;}
    var t=(Date.now()-started)/1200;
    progress(t);
    if(t<1){tick=window.requestAnimationFrame(advance);return;}
    started=0;tick=0;run('boot');
  }
  function askStart(){
    confirmAction('boot','Start Linux?', 'Save your work first. iOS closes when Linux starts.','Start Linux');
  }
  function start(e){
    if(started||pending||choice||boot.disabled||!ready)return;
    if(e.type==='mousedown'&&(e.button!==0||Date.now()-lastTouch<900))return;
    if(e.touches&&e.touches.length!==1)return;
    if(e.cancelable)e.preventDefault();
    if(e.touches)lastTouch=Date.now();
    var p=e.touches?e.touches[0]:e;
    x0=p.clientX;y0=p.clientY;
    prompted=true;started=Date.now();text('hold','Keep holding…');advance();
  }
  function move(e){
    if(!started)return;
    var p=e.touches?e.touches[0]:e;
    if(!p||(e.touches&&e.touches.length!==1)||Math.abs(p.clientX-x0)>32||Math.abs(p.clientY-y0)>26)cancel();
  }
  boot.addEventListener('touchstart',start,false);boot.onmousedown=start;
  document.addEventListener('touchmove',move,false);document.addEventListener('mousemove',move,false);
  ['touchend','touchcancel','mouseup'].forEach(function(event){
    document.addEventListener(event,function(){if(started)cancel();},false);
  });
  boot.onmouseleave=cancel;
  boot.onclick=function(e){
    if(!e.detail&&!prompted)askStart();
    prompted=false;
  };
  boot.onkeydown=function(e){
    if(e.keyCode===13||e.keyCode===32){e.preventDefault();askStart();}
  };
  window.addEventListener('blur',cancel);
  document.addEventListener('visibilitychange',cancel);
  document.addEventListener('keydown',function(e){if(e.keyCode===27)window.velaCancel();});
  controls();
}());
