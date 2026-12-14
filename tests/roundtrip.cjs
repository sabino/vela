// Node + ws. Run with an absolute native codex path or an ARM codex and --arm.
// A private HOME, a loopback model fixture, artificial audio, and no account.
const {WebSocketServer}=require('ws')
const fs=require('node:fs'), os=require('node:os'), path=require('node:path')
const http=require('node:http'), cp=require('node:child_process'), assert=require('node:assert/strict')
const root=path.resolve(__dirname,'..'),dir=fs.mkdtempSync(path.join(os.tmpdir(),'vela-rpc-'))
const stdout=console.log
const write=(name,text)=>fs.writeFileSync(path.join(dir,name),text,{mode:0o700})
const send=(response,data)=>response.end('data: '+JSON.stringify(data)+'\n\n')
const pcm=Buffer.alloc(4800)
for(let i=0;i<2400;i++)pcm.writeInt16LE((i%201)-100,i*2)
let turns=0, audio=false
const api=http.createServer((req,res)=>{
  if(!req.url.endsWith('/responses')){res.writeHead(404);res.end();return}
  let body=''
  req.on('data',data=>body+=data)
  req.on('end',()=>{
    const packet=JSON.parse(body)
    const tools=JSON.stringify(packet.tools)
    assert(tools.includes('vela_device') && tools.includes('vela_app'))
    turns++
    if(turns===1){assert.equal(packet.model,'gpt-5.2');assert.equal(packet.reasoning?.effort,'low');stdout('PASS selected model and effort reached Responses')}
    if(turns===2)assert(body.includes('Open IDs') && body.includes('calculator'))
    if(turns===3)assert(body.includes('Opening Calculator'))
    if(turns===4)assert(body.includes('Check tablet battery'))
    if(turns===5)assert(body.includes('Open IDs') && body.includes('Battery'))
    const shell=tools.includes('"exec_command"')?'exec_command':'shell_command'
    if(turns===6)assert(body.includes('direct file and network access') && tools.includes(shell))
    if(turns===7)assert(body.includes('function_call_output'))
    const item=turns===6?{type:'function_call',name:shell,call_id:'write',
      arguments:JSON.stringify({[shell==='exec_command'?'cmd':'command']:'echo mini-armv7 > arm-test.txt'})}:
      turns===7?{type:'message',role:'assistant',id:'written',content:[{type:'output_text',text:'Fixture complete'}]}:
      turns===4?{type:'function_call',name:'vela_device',call_id:'voiceStatus',
      arguments:JSON.stringify({action:'status',value:''})}:turns<=2?{type:'function_call',name:'vela_device',call_id:'op'+turns,
      arguments:JSON.stringify(turns===1?{action:'status',value:''}:{action:'open',value:'calculator'})}:
      {type:'message',role:'assistant',id:'r3',content:[{type:'output_text',text:turns===5?'Checked':'Opened'}]}
    res.writeHead(200,{'Content-Type':'text/event-stream'})
    const id='answer'+turns
    res.write('data: '+JSON.stringify({type:'response.created',response:{id}})+'\n\n')
    res.write('data: '+JSON.stringify({type:'response.output_item.done',item})+'\n\n')
    send(res,{type:'response.completed',response:{id,usage:{input_tokens:0,output_tokens:0,total_tokens:0}}})
  })
})
const ws=new WebSocketServer({server:api})
ws.on('connection',socket=>{
  const emit=msg=>socket.send(JSON.stringify(msg))
  socket.on('message',raw=>{
    const msg=JSON.parse(raw)
    if(msg.type==='session.update')emit({type:'session.updated',session:{id:'session',instructions:'test'}})
    if(msg.type==='input_audio_buffer.append'&&!audio){
      audio=true
      assert.deepEqual(Buffer.from(msg.audio,'base64'),pcm)
      emit({type:'conversation.item.input_audio_transcription.completed',transcript:'Hello Vela',item_id:'in'})
      emit({type:'conversation.item.done',item:{id:'item_tablet',type:'function_call',
        name:'background_agent',call_id:'tablet',arguments:JSON.stringify({prompt:'Check tablet battery'})}})
      emit({type:'response.output_audio.delta',delta:msg.audio,sample_rate:24000,channels:1,samples_per_channel:2400})
    }
  })
})
function client(mode){
  return new Promise((resolve,reject)=>{
    const p=cp.spawn('./client',[mode],{cwd:dir,timeout:85000,stdio:['ignore','inherit','inherit'],
      env:{HOME:dir,CODEX_HOME:path.join(dir,'.codex'),PATH:'/usr/bin:/bin',LANG:'C.UTF-8',TMPDIR:dir,TOKIO_WORKER_THREADS:'2',
        VELA_P105_LOCAL_LOGS:'1', VELA_P105_TRANSIENT:mode==='voice'?'1':'0',
        ...(mode==='voice' && process.argv.includes('--check-transient')
          ? {CODEX_SQLITE_HOME:path.join(dir,'voice-index')} : {})}})
    p.on('exit',code=>code===0?resolve():reject(new Error(mode+' failed '+code)))
  })
}
api.listen(0,'127.0.0.1',async()=>{
  try{
    const port=api.address().port
    fs.mkdirSync(path.join(dir,'.codex'))
    const exe=fs.realpathSync(process.argv[2])
    fs.symlinkSync(exe,path.join(dir,'codex'))
    write('server','#!/bin/sh\nexec '+(process.argv.includes('--arm')?'qemu-arm-static -cpu cortex-a9 ':'')+'./codex -c features.plugins=false -c features.apps=false app-server\n')
    write('input.pcm',pcm)
    write('source','#!/bin/sh\ncat input.pcm\nexec sleep 80\n')
    write('speaker','#!/bin/sh\nexec cat >result.pcm\n')
    write('.codex/config.toml',[
      'model="gpt-5.2"','model_provider="fixture"',
      'experimental_realtime_ws_base_url="ws://127.0.0.1:'+port+'"',
      'experimental_realtime_ws_backend_prompt="test"',
      '[model_providers.fixture]','name="Fixture"','wire_api="responses"',
      'base_url="http://127.0.0.1:'+port+'/v1"','request_max_retries=0','stream_max_retries=0',''
    ].join('\n'))
    write('.codex/auth.json',JSON.stringify({OPENAI_API_KEY:'local-fixture'}))
    cp.execFileSync('sh',['-ec','cc -Os -Idevices/a5/build/mini/host -Idevices/a5/tools/desktop/mini tests/roundtrip.c devices/a5/build/mini/host/layer-shell.c devices/a5/build/mini/host/xdg-shell.c devices/a5/build/mini/host/foreign.c -o "$OUT/client" $(pkg-config --cflags --libs wayland-client pangocairo xkbcommon fontconfig libcurl json-c gio-2.0) -lm'],{cwd:root,env:{...process.env,OUT:dir}})
    await client('actions')
    assert.equal(turns,3)
    await client('voice')
    assert(audio)
    if(process.argv.includes('--check-transient')){
      const index=path.join(dir,'voice-index')
      if(fs.existsSync(index))assert.deepEqual(fs.readdirSync(index),[])
      stdout('PASS live voice needed no SQLite directory or second index')
    }
    assert.equal(turns,5)
    stdout('PASS voice handoff ran the Vela device tool and returned battery state')
    assert.deepEqual(fs.readFileSync(path.join(dir,'result.pcm')),pcm)
    stdout('PASS 4800 PCM bytes returned through local realtime WebSocket')
    await client('direct')
    assert.equal(turns,7)
    assert.equal(fs.readFileSync(path.join(dir,'arm-test.txt'),'utf8'),'mini-armv7\n')
  }finally{
    for(const s of ws.clients)s.terminate()
    ws.close();api.close()
    fs.rmSync(dir,{recursive:true,force:true})
  }
})
