#ifndef PAGE_APP_H
#define PAGE_APP_H

#include <Arduino.h>

// Remote control app. Talks JSON over /ws, falling back to POST /api.
static const char pageApp[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="mobile-web-app-capable" content="yes">
<meta name="theme-color" content="#0b0f14">
<title>ATS-Mini Remote</title>
<style>
:root{--bg:#0b0f14;--card:#141b24;--line:#263242;--text:#e6edf5;--dim:#8b9bb0;--accent:#ffb347;--on:#3ddc97;--off:#ff5d6c}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--text);font:16px system-ui,sans-serif}
main{max-width:900px;margin:0 auto;padding:10px;display:grid;gap:10px}
section,details{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:12px}
summary{cursor:pointer;font-weight:600}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
.row>*{flex:1 1 auto}
button,select,input,textarea{font:inherit;color:var(--text);background:#1c2633;border:1px solid var(--line);border-radius:10px;padding:10px 12px;min-width:0}
button{cursor:pointer}
button:active{background:#2b3a4e}
button.on{border-color:var(--on);color:var(--on)}
button.off{border-color:var(--off);color:var(--off)}
input[type=range]{padding:0;accent-color:var(--accent)}
input[type=checkbox]{flex:0 0 auto}
label{display:flex;flex-direction:column;gap:3px;font-size:13px;color:var(--dim)}
#freq{font:700 clamp(46px,14vw,92px)/1.1 ui-monospace,Consolas,monospace;color:var(--accent);text-align:center;letter-spacing:1px}
#freq small{font-size:.3em;color:var(--dim);margin-left:8px}
#info{text-align:center;color:var(--dim);min-height:1.4em}
#meter{height:12px;background:#0006;border-radius:6px;overflow:hidden;margin:8px 0}
#meter i{display:block;height:100%;width:0;background:linear-gradient(90deg,var(--on),var(--accent) 70%,var(--off));transition:width .2s}
canvas{width:100%;display:block;background:#05080c;border-radius:8px;cursor:crosshair}
table{width:100%;border-collapse:collapse}
td{padding:4px;border-bottom:1px solid var(--line)}
td button{padding:6px 10px}
textarea{width:100%;font:13px ui-monospace,Consolas,monospace}
#link{font-size:12px;color:var(--dim);text-align:right}
a{color:var(--accent)}
</style>
</head>
<body>
<main>
<div id="link">connecting…</div>

<section>
  <div id="freq">---</div>
  <div id="info"></div>
  <div id="meter"><i></i></div>
  <div class="row">
    <button data-tune="-10">⏪</button><button data-tune="-1">◀ step</button>
    <button id="seekDown">⟨ seek</button><button id="seekUp">seek ⟩</button>
    <button data-tune="1">step ▶</button><button data-tune="10">⏩</button>
  </div>
  <form class="row" id="goForm" style="margin-top:8px">
    <input id="goFreq" inputmode="decimal" placeholder="Any frequency">
    <select id="goUnit" style="flex:0 0 90px"><option value="1000">kHz</option><option value="1000000">MHz</option></select>
    <button style="flex:0 0 80px">Tune</button>
  </form>
</section>

<section>
  <div class="row">
    <label>Band<select id="band"></select></label>
    <label>Mode<select id="mode"></select></label>
    <label>Step<select id="step"></select></label>
    <label>Bandwidth<select id="bw"></select></label>
    <label>VFO<select id="vfo"><option value="0">A</option><option value="1">B</option></select></label>
  </div>
  <label style="margin-top:8px">Volume <span id="volText"></span><input type="range" id="volume" min="0" max="63"></label>
  <div class="row" style="margin-top:8px">
    <button id="speaker">Device speaker</button><button id="mute">Mute all</button><button id="listen">🔈 Listen here</button>
  </div>
  <div class="row" style="margin-top:8px">
    <label>AGC / Att <span></span><input type="range" id="agc" min="0"></label>
    <label>Squelch <span></span><input type="range" id="squelch" min="0" max="127"></label>
    <label>AVC <span></span><input type="range" id="avc" min="12" max="90" step="2"></label>
    <label>Soft mute <span></span><input type="range" id="softmute" min="0" max="32"></label>
  </div>
</section>

<section>
  <div class="row">
    <button id="sweepOnce">Sweep</button><button id="sweepRun">Waterfall ▶</button>
    <label>Span<select id="span"></select></label>
    <label>Points<select id="points"><option>50</option><option selected>100</option><option>200</option></select></label>
  </div>
  <canvas id="spectrum" width="600" height="160" style="margin-top:8px"></canvas>
  <canvas id="waterfall" width="600" height="160" style="margin-top:4px"></canvas>
  <div style="color:var(--dim);font-size:12px">Sound mutes during each sweep. Tap the graph to tune.</div>
</section>

<details open>
  <summary>Memories</summary>
  <div class="row" style="margin:8px 0">
    <input id="memSlot" type="number" min="1" max="99" placeholder="Slot" style="flex:0 0 80px">
    <input id="memName" maxlength="9" placeholder="Name">
    <button id="memSave">Save current</button>
  </div>
  <table><tbody id="mems"></tbody></table>
  <textarea id="memJson" rows="4" placeholder='[{"slot":1,"freq":104500000,"mode":"FM","name":"Radio"}]'></textarea>
  <div class="row"><button id="memExport">Export JSON</button><button id="memImport">Import JSON</button><button id="memReplace">Replace all</button></div>
</details>

<details id="settingsBox">
  <summary>Settings</summary>
  <div class="row" id="settings" style="margin-top:8px"></div>
  <div class="row" style="margin-top:8px"><button id="syncTime">Set device clock</button></div>
  <p><a href="/config">Full config</a> · <a href="/wifi">Wi-Fi</a> · <a href="/status">Status</a> · <a href="/update">Update</a></p>
</details>

<details>
  <summary>JSON console</summary>
  <textarea id="req" rows="3">{"cmd":"get"}</textarea>
  <button id="send">Send</button>
  <textarea id="res" rows="6" readonly></textarea>
</details>
</main>

<script>
const $=id=>document.getElementById(id);
let st={},opt={},ws,useHttp=false,seq=0,busy=false;
const waiting=new Map();

function link(t){$('link').textContent=t}
function connect(){
  if(!location.host){useHttp=true;return}
  ws=new WebSocket((location.protocol=='https:'?'wss://':'ws://')+location.host+'/ws');
  let opened=false;
  ws.onopen=()=>{opened=true;useHttp=false;link('connected');init()};
  ws.onmessage=e=>{const m=JSON.parse(e.data),w=waiting.get(m.id);if(w){waiting.delete(m.id);w(m)}};
  ws.onclose=()=>{
    waiting.forEach(w=>w({ok:false,error:'disconnected'}));waiting.clear();
    if(opened){link('reconnecting…');setTimeout(connect,2000)}
    else{useHttp=true;link('connected (HTTP)');init()}
  };
}
async function api(msg){
  msg.id=++seq;
  let r;
  if(!useHttp&&ws&&ws.readyState==1){
    r=await new Promise(done=>{
      waiting.set(msg.id,done);ws.send(JSON.stringify(msg));
      setTimeout(()=>{if(waiting.delete(msg.id))done({ok:false,error:'timeout'})},30000);
    });
  }else{
    try{r=await(await fetch('/api',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(msg)})).json()}
    catch(e){r={ok:false,error:'no connection'}}
  }
  if(r.state)show(r.state);
  if(!r.ok)link('⚠ '+r.error);else link('connected'+(useHttp?' (HTTP)':''));
  return r;
}

const set=o=>api({cmd:'set',...o}).then(r=>{if('band'in o||'mode'in o||'freq'in o)loadOptions();return r});

function fill(id,list,val){
  const e=$(id),key=list.join();
  if(e.dataset.k!=key){e.dataset.k=key;e.replaceChildren(...list.map(v=>new Option(v,v)))}
  if(document.activeElement!=e)e.value=val;
}
function slider(id,v,max){
  const e=$(id);if(max!=null)e.max=max;
  if(document.activeElement!=e)e.value=v;
  const s=e.parentNode.querySelector('span');if(s)s.textContent=e.value;
}
function fmt(hz,mode){
  return mode=='FM'?[(hz/1e6).toFixed(2),'MHz']:mode=='AM'?[String(hz/1000),'kHz']:[(hz/1000).toFixed(3),'kHz'];
}
function show(s){
  const changed=st.band!=s.band||st.mode!=s.mode;
  st=s;
  const [v,u]=fmt(s.freq,s.mode);
  $('freq').innerHTML=v+'<small>'+u+'</small>';
  $('info').textContent=[s.band,s.mode,s.station,s.text,`RSSI ${s.rssi} dBµV`,`SNR ${s.snr} dB`,`${(+s.battery).toFixed(2)} V`].filter(Boolean).join(' · ');
  document.querySelector('#meter i').style.width=Math.min(100,s.rssi*100/80)+'%';
  if(opt.bands){fill('band',opt.bands.map(b=>b.name),s.band);fill('mode',s.mode=='FM'?['FM']:opt.modes.filter(m=>m!='FM'),s.mode)}
  if(opt.steps){fill('step',opt.steps,s.step);fill('bw',opt.bws,s.bw)}
  if(document.activeElement!=$('vfo'))$('vfo').value=s.vfo;
  slider('volume',s.volume);$('volText').textContent=s.volume;
  slider('agc',s.agc,s.agcMax);slider('squelch',s.squelch);slider('avc',s.avc);slider('softmute',s.softmute);
  $('speaker').className=s.speaker?'on':'off';$('speaker').textContent=s.speaker?'Device speaker on':'Device speaker off';
  $('mute').className=s.mute?'off':'';$('mute').textContent=s.mute?'Unmute all':'Mute all';
  if(changed){spans();if(opt.bands)loadOptions()}
}

const choices={sleepMode:['Locked','Unlocked','CPU Sleep'],layout:['Default','S-Meter','Big'],usbMode:['Off','Ad hoc','CAT TS-2000','FM-DX'],
  tcpMode:['Off','Ad hoc','CAT TS-2000','FM-DX'],bleMode:['Off','Ad hoc','CAT TS-2000','FM-DX','HID'],fmStereo:['Auto','Mono'],fmRegion:['EU/JP/AU','US'],
  rds:['PS','PS+CT','PS+PI','PS+PI+CT','ALL-CT (EU)','ALL-CT (US)','ALL (EU)','ALL (US)','OFF'],wifiMode:['Off','AP Only','AP+Connect','Connect','Sync Only']};
const bools=['zoom','reverseScroll','encoderAccel','halfStep','dialVolume','audioClamp','autoAntCap','audioStream'];
function buildSettings(){
  $('settings').replaceChildren(...Object.entries(opt.settings).map(([k,v])=>{
    const l=document.createElement('label');l.textContent=k;
    const list=k=='theme'?opt.themes:k=='utcOffset'?opt.utcOffsets:bools.includes(k)?['Off','On']:choices[k];
    const e=document.createElement(list?'select':'input');
    if(list)list.forEach((n,i)=>e.add(new Option(n,i)));else e.type='number';
    e.value=v;
    e.onchange=()=>k=='wifiMode'?confirm('Change Wi-Fi mode? You may lose this connection.')&&api({cmd:'wifi',mode:+e.value}):set({[k]:+e.value});
    l.append(e);return l;
  }));
}
async function loadOptions(){
  const r=await api({cmd:'options'});if(!r.ok)return;
  opt=r;st.band&&show(st);
}
async function init(){
  const r=await api({cmd:'options'});if(!r.ok)return;
  opt=r;document.title=r.name+' Remote';buildSettings();await api({cmd:'get'});loadMemories();
}

async function loadMemories(){
  const r=await api({cmd:'memories'});if(!r.ok)return;
  $('mems').replaceChildren(...r.list.map(m=>{
    const tr=document.createElement('tr'),[v,u]=fmt(m.freq,m.mode);
    [m.slot,m.name||'—',v+' '+u,m.mode].forEach(t=>tr.insertCell().textContent=t);
    const c=tr.insertCell();
    const go=document.createElement('button'),del=document.createElement('button');
    go.textContent='▶';del.textContent='✕';
    go.onclick=()=>api({cmd:'recall',slot:m.slot}).then(loadOptions);
    del.onclick=()=>confirm('Clear slot '+m.slot+'?')&&api({cmd:'setMemory',slot:m.slot,freq:0}).then(loadMemories);
    c.append(go,' ',del);return tr;
  }));
  return r.list;
}
$('memSave').onclick=()=>{
  let slot=+$('memSlot').value;
  if(!slot){const used=new Set([...$('mems').rows].map(r=>+r.cells[0].textContent));slot=1;while(used.has(slot))slot++}
  api({cmd:'save',slot,name:$('memName').value}).then(loadMemories);
};
$('memExport').onclick=async()=>$('memJson').value=JSON.stringify(await loadMemories());
function importMemories(replace){
  let list;try{list=JSON.parse($('memJson').value)}catch(e){return link('⚠ invalid JSON')}
  if(replace&&!confirm('Erase all slots not in this list?'))return;
  api({cmd:'setMemories',list,replace}).then(loadMemories);
}
$('memImport').onclick=()=>importMemories(false);
$('memReplace').onclick=()=>importMemories(true);

for(const id of['band','mode','step','bw'])$(id).onchange=e=>set({[id]:e.target.value});
$('vfo').onchange=e=>set({vfo:+e.target.value}).then(loadOptions);
for(const id of['volume','agc','squelch','avc','softmute'])$(id).onchange=e=>{set({[id]:+e.target.value});e.target.blur()};
$('speaker').onclick=()=>set({speaker:!st.speaker});
$('mute').onclick=()=>set({mute:!st.mute});
document.querySelectorAll('[data-tune]').forEach(b=>b.onclick=()=>set({freq:st.freq+st.stepHz*+b.dataset.tune}));
$('seekDown').onclick=()=>api({cmd:'seek',dir:-1});
$('seekUp').onclick=()=>api({cmd:'seek',dir:1});
$('goForm').onsubmit=e=>{
  e.preventDefault();
  const hz=Math.round(parseFloat($('goFreq').value.replace(',','.'))*+$('goUnit').value);
  if(hz>0)set({freq:hz});
};
$('syncTime').onclick=()=>set({time:Math.floor(Date.now()/1000)});
$('send').onclick=async()=>{
  try{$('res').value=JSON.stringify(await api(JSON.parse($('req').value)),null,1)}catch(e){$('res').value=String(e)}
};

// Spectrum and waterfall
let running=false,last=null;
const sc=$('spectrum').getContext('2d'),wf=$('waterfall').getContext('2d');
function spans(){
  const list=st.mode=='FM'?[2e6,5e6,10e6,20e6,44e6]:[50e3,200e3,500e3,1e6,5e6,30e6];
  const e=$('span');e.replaceChildren(...list.map(v=>new Option(v>=1e6?v/1e6+' MHz':v/1e3+' kHz',v)));
  e.value=list[2];last=null;
}
function color(v){return`hsl(${240-240*v},90%,${8+52*v}%)`}
function draw(r){
  last=r;
  const n=r.rssi.length,W=600,H=160,max=Math.max(40,...r.rssi),x=i=>i*W/Math.max(1,n-1);
  sc.clearRect(0,0,W,H);
  sc.strokeStyle='#263242';sc.fillStyle='#8b9bb0';sc.font='12px system-ui';
  for(let i=0;i<=4;i++){
    const gx=i*W/4,hz=r.from+r.step*(n-1)*i/4;
    sc.beginPath();sc.moveTo(gx,0);sc.lineTo(gx,H-16);sc.stroke();
    sc.textAlign=i==0?'left':i==4?'right':'center';sc.fillText((hz/1e6).toFixed(3),gx,H-4);
  }
  [[r.rssi,'#ffb347'],[r.snr,'#3ddc97']].forEach(([d,c])=>{
    sc.strokeStyle=c;sc.lineWidth=2;sc.beginPath();
    d.forEach((v,i)=>sc.lineTo(x(i),H-20-v*(H-28)/max));sc.stroke();
  });
  sc.lineWidth=1;
  const cx=(st.freq-r.from)/(r.step*(n-1))*W;
  sc.strokeStyle='#ff5d6c';sc.beginPath();sc.moveTo(cx,0);sc.lineTo(cx,H-16);sc.stroke();
  wf.drawImage(wf.canvas,0,4);
  const lo=Math.min(...r.rssi);
  r.rssi.forEach((v,i)=>{wf.fillStyle=color((v-lo)/Math.max(20,max-lo));wf.fillRect(x(i)-W/n/2,0,W/n+1,4)});
}
async function sweep(){
  const points=+$('points').value,unit=st.mode=='FM'?10000:1000;
  const step=Math.max(unit,Math.round(+$('span').value/(points-1)/unit)*unit);
  const r=await api({cmd:'sweep',points,step});
  if(r.ok)draw(r);
  return r.ok;
}
async function once(){if(busy)return false;busy=true;const ok=await sweep();busy=false;return ok}
$('sweepOnce').onclick=once;
$('sweepRun').onclick=async()=>{
  running=!running;$('sweepRun').textContent=running?'Waterfall ■':'Waterfall ▶';
  while(running){if(!await once())break;await new Promise(r=>setTimeout(r,300))}
  running=false;$('sweepRun').textContent='Waterfall ▶';
};
for(const c of[$('spectrum'),$('waterfall')])c.onclick=e=>{
  if(!last)return;
  const b=c.getBoundingClientRect(),hz=last.from+(e.clientX-b.left)/b.width*last.step*(last.rssi.length-1);
  const unit=st.mode=='FM'?100000:st.mode=='AM'?1000:100;
  set({freq:Math.round(hz/unit)*unit});
};

// Audio stream (needs the optional I2S ADC mod)
let audio,aws,at=0,packets=0;
$('listen').onclick=()=>{
  if(aws){aws.close();audio.close();aws=audio=null;$('listen').className='';return}
  set({audioStream:1});
  audio=new AudioContext();at=0;packets=0;$('listen').className='on';
  aws=new WebSocket('ws://'+location.host+'/audio');aws.binaryType='arraybuffer';
  aws.onmessage=e=>{
    const pcm=new Int16Array(e.data);if(!pcm.length)return;packets++;
    const buf=audio.createBuffer(1,pcm.length,16000),d=buf.getChannelData(0);
    pcm.forEach((v,i)=>d[i]=v/32768);
    const src=audio.createBufferSource();src.buffer=buf;src.connect(audio.destination);
    if(at<audio.currentTime||at>audio.currentTime+.5)at=audio.currentTime+.1;
    src.start(at);at+=buf.duration;
  };
  setTimeout(()=>{if(aws&&!packets)link('⚠ no audio: the stock board needs the I2S ADC mod')},3000);
};

spans();connect();if(useHttp)init();
setInterval(()=>{if(!busy&&!document.hidden&&opt.bands)api({cmd:'get'})},1000);
</script>
</body>
</html>
)HTML";

#endif // PAGE_APP_H
