#ifndef PAGE_APP_H
#define PAGE_APP_H

#include <Arduino.h>

// Remote app, served by the radio and bundled into the Android app (android/).
// Transports: Android bridge (window.Native), WebSocket /ws, or POST /api.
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
main{max-width:860px;margin:0 auto;padding:10px;display:grid;gap:10px}
section{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:12px}
h3{margin:0 0 8px;font-size:15px}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:flex-end;margin-top:8px}
.row>*{flex:1 1 auto}
button,select,input,textarea{font:inherit;color:var(--text);background:#1c2633;border:1px solid var(--line);border-radius:10px;padding:10px 12px;min-width:0}
button{cursor:pointer}
button:active{background:#2b3a4e}
button.on{border-color:var(--on);color:var(--on)}
button.off{border-color:var(--off);color:var(--off)}
button.sel{background:var(--accent);color:#000;border-color:var(--accent)}
input[type=range]{padding:0;accent-color:var(--accent);width:100%}
label{display:flex;flex-direction:column;gap:3px;font-size:13px;color:var(--dim)}
[hidden]{display:none!important}
/* Digit tuner */
#digits{display:flex;justify-content:center;align-items:baseline;font:700 clamp(30px,10vw,76px)/1.25 ui-monospace,Consolas,monospace;color:var(--accent);user-select:none;-webkit-user-select:none}
#digits b{width:.66em;text-align:center;border-radius:6px;cursor:ns-resize;touch-action:none}
#digits b:hover{background:linear-gradient(#3ddc9733 50%,#ff5d6c33 50%)}
#digits b.zero{opacity:.25}
#digits b.fine{color:var(--dim);cursor:default}
#digits i{width:.3em}
#digits small{font:600 .28em system-ui;color:var(--dim);margin-left:8px}
#info{text-align:center;color:var(--dim);min-height:1.4em;font-size:14px}
#meter{height:12px;background:#0006;border-radius:6px;overflow:hidden;margin:8px 0}
#meter i{display:block;height:100%;width:0;background:linear-gradient(90deg,var(--on),var(--accent) 70%,var(--off));transition:width .2s}
canvas{width:100%;display:block;background:#05080c;border-radius:8px}
nav{display:flex;gap:6px;position:sticky;top:0;z-index:2;background:var(--bg);padding:4px 0}
nav button{flex:1;padding:10px 4px}
.tab{display:grid;gap:10px}
.note{color:var(--dim);font-size:12px;margin-top:6px}
.setting{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:8px 0;border-bottom:1px solid var(--line)}
.setting span{flex:1}.setting small{display:block;color:var(--dim)}
.setting select,.setting input{width:170px}
table{width:100%;border-collapse:collapse}
td{padding:4px;border-bottom:1px solid var(--line)}
td button{padding:6px 10px}
textarea{width:100%;font:13px ui-monospace,Consolas,monospace;margin-top:8px}
pre{background:#05080c;padding:8px;border-radius:8px;overflow:auto;font-size:12px}
#link{font-size:12px;color:var(--dim);text-align:right}
a{color:var(--accent)}
</style>
</head>
<body>
<main>
<div id="link">connecting…</div>

<section id="conn" hidden>
  <h3>Connect to the radio</h3>
  <div class="row"><button id="useWifi">Wi-Fi</button><button id="useBle">Bluetooth</button></div>
  <div id="wifiForm">
    <div class="row"><input id="host" placeholder="Radio address, e.g. 192.168.0.10"></div>
    <div class="row"><input id="user" placeholder="User (if set)"><input id="pass" type="password" placeholder="Password"></div>
  </div>
  <div class="note" id="bleHelp" hidden>On the radio set Settings → Bluetooth → Ad hoc. When the phone asks, type the PIN shown on the radio screen.</div>
  <div class="row"><button id="connectBtn" class="sel">Connect</button></div>
</section>

<section>
  <div id="digits"></div>
  <div id="info"></div>
  <div id="meter"><i></i></div>
  <canvas id="trace" width="600" height="56" title="Signal history"></canvas>
  <div class="row">
    <button data-tune="-1">◀ step</button><button data-seek="-1">⟨ seek</button>
    <button data-seek="1">seek ⟩</button><button data-tune="1">step ▶</button>
  </div>
  <form class="row" id="goForm"><input id="goFreq" inputmode="decimal" placeholder="Type: 104.5, 810 or 14.074M"><button style="flex:0 0 80px">Go</button></form>
  <div class="note">Digits: mouse wheel changes one, right-click zeroes it and all to the right. Touch: swipe up/down, long-press to zero.</div>
</section>

<nav><button data-tab="radio" class="sel">Radio</button><button data-tab="memories">Memories</button><button data-tab="settings">Settings</button><button data-tab="help">Help</button></nav>

<div class="tab" id="radio">
  <section>
    <label>Band<select id="band"></select></label>
    <div class="row" id="modes"></div>
    <div class="row"><label>Tuning step<select id="step"></select></label><label>Filter width<select id="bw"></select></label><label>VFO<select id="vfo"><option value="0">A</option><option value="1">B</option></select></label></div>
  </section>
  <section>
    <label>Volume <span></span><input type="range" id="volume" min="0" max="63"></label>
    <div class="row"><button id="speaker">Radio speaker</button><button id="mute">Mute all</button><button id="listen" hidden>🔈 Listen here</button></div>
  </section>
  <section>
    <h3>Auto squelch <small class="note" id="sqState"></small></h3>
    <div class="row" id="auto"></div>
    <label id="manualSq" style="margin-top:8px">Manual squelch level <span></span><input type="range" id="squelch" min="0" max="127"></label>
    <div class="note">Mutes the noise between stations. On SSB it is an estimate; lower it if weak signals are cut.</div>
  </section>
  <section>
    <h3>Spectrum</h3>
    <div class="row"><button id="scan">Scan around this frequency</button><label style="flex:0 0 130px">Width<select id="span"></select></label></div>
    <canvas id="spectrum" width="600" height="180" style="margin-top:8px"></canvas>
    <div class="note">The sound pauses for a few seconds while scanning. Tap a peak to tune.</div>
  </section>
  <section>
    <h3>Receiver tuning</h3>
    <div class="row">
      <label>RF attenuation (0 = automatic) <span></span><input type="range" id="agc" min="0"></label>
      <label>Max audio gain <span></span><input type="range" id="avc" min="12" max="90" step="2"></label>
      <label>Soft mute <span></span><input type="range" id="softmute" min="0" max="32"></label>
    </div>
  </section>
</div>

<div class="tab" id="memories" hidden>
  <section>
    <div class="row"><input id="memName" maxlength="9" placeholder="Name"><input id="memSlot" type="number" min="1" max="99" placeholder="Slot" style="flex:0 0 80px"><button id="memSave">★ Save current station</button></div>
    <table><tbody id="mems"></tbody></table>
  </section>
  <section>
    <h3>Backup and bulk edit (JSON)</h3>
    <textarea id="memJson" rows="5" placeholder='[{"slot":1,"freq":104500000,"mode":"FM","name":"Radio"}]'></textarea>
    <div class="row"><button id="memExport">Export</button><button id="memImport">Import</button><button id="memReplace">Replace all</button></div>
  </section>
</div>

<div class="tab" id="settings" hidden></div>

<div class="tab" id="help" hidden>
  <section>
    <h3>Button on the radio</h3>
    Click: menu · hold ¼ s: volume · hold ½ s: speaker on/off · hold 2 s: sleep. Turn while pressed: move the frequency cursor.
  </section>
  <section>
    <h3>Control it with JSON</h3>
    Send one object per request: HTTP <code>POST /api</code> with <code>Content-Type: application/json</code>, WebSocket <code>/ws</code>, or one line over USB or Bluetooth. Every reply has <code>ok</code>, and <code>error</code> when it fails.
<pre>{"cmd":"get"}                     state
{"cmd":"options"}                 bands, modes, settings
{"cmd":"set","freq":104500000}    frequency in Hz
{"cmd":"set","mode":"USB","volume":30,"mute":false,"speaker":true}
{"cmd":"set","autoSquelch":2}     0 off, 1-3 strength
{"cmd":"seek","dir":1}            FM and AM only
{"cmd":"memories"}
{"cmd":"setMemory","slot":1,"freq":810000,"mode":"AM","name":"News"}
{"cmd":"setMemories","list":[...],"replace":true}
{"cmd":"save","slot":2,"name":"Here"}
{"cmd":"recall","slot":2}
{"cmd":"sweep","points":100,"step":100000}
{"cmd":"wifi","mode":2,"networks":[{"ssid":"home","pass":"secret"}]}</pre>
    PC example: <pre>curl -H "Content-Type: application/json" -d "{\"cmd\":\"get\"}" http://ats-mini.local/api</pre>
  </section>
  <section>
    <h3>Try a command</h3>
    <textarea id="req" rows="3">{"cmd":"get"}</textarea>
    <div class="row"><button id="send">Send</button></div>
    <textarea id="res" rows="8" readonly></textarea>
  </section>
</div>
</main>

<script>
const $=id=>document.getElementById(id);
const all=s=>document.querySelectorAll(s);
const native=window.Native;
let st={},opt={},ws,useHttp=false,seq=0,busy=0,chain=Promise.resolve(),up=false;
const waiting=new Map();

function link(t){$('link').textContent=t}
window.nativeStatus=t=>link(t);
window.nativeReply=(id,text)=>{const w=waiting.get(id);if(!w)return;waiting.delete(id);
  try{w(JSON.parse(text))}catch(e){w({ok:false,error:'bad reply'})}};

function wait(id,send){
  return new Promise(done=>{waiting.set(id,done);send();setTimeout(()=>{if(waiting.delete(id))done({ok:false,error:'timeout'})},30000)});
}
function transport(msg){
  const text=JSON.stringify(msg);
  if(native)return wait(msg.id,()=>native.send(msg.id,text));
  if(!useHttp&&ws&&ws.readyState==1)return wait(msg.id,()=>ws.send(text));
  return fetch('/api',{method:'POST',headers:{'Content-Type':'application/json'},body:text}).then(r=>r.json()).catch(()=>({ok:false,error:'no connection'}));
}
// One request at a time: Bluetooth is slow and replies must not interleave
function api(msg){
  msg.id=++seq;busy++;
  const result=chain.then(()=>transport(msg)).then(r=>{
    busy--;
    if(r.state)show(r.state);
    link(r.ok?'connected':'⚠ '+r.error);
    return r;
  });
  chain=result;return result;
}
const set=o=>api({cmd:'set',...o});

function connectSocket(){
  ws=new WebSocket((location.protocol=='https:'?'wss://':'ws://')+location.host+'/ws');
  let opened=false;
  ws.onopen=()=>{opened=true;useHttp=false;init()};
  ws.onmessage=e=>{const m=JSON.parse(e.data),w=waiting.get(m.id);if(w){waiting.delete(m.id);w(m)}};
  ws.onclose=()=>{
    waiting.forEach(w=>w({ok:false,error:'disconnected'}));waiting.clear();
    if(opened){up=false;link('reconnecting…');setTimeout(connectSocket,2000)}
    else{useHttp=true;init()}
  };
}
async function init(){
  const r=await api({cmd:'options'});if(!r.ok)return;
  opt=r;up=true;document.title=r.name+' Remote';
  await api({cmd:'get'});buildBands();buildModes();buildSettings();spans();loadMemories();
  if(native)$('conn').hidden=true;
}
async function refresh(){const r=await api({cmd:'options'});if(r.ok){opt=r;buildBands();buildModes();show(st)}}

// Android app: choose Wi-Fi or Bluetooth
if(native){
  let kind=localStorage.kind||'wifi';
  const pick=k=>{kind=k;$('useWifi').className=k=='wifi'?'sel':'';$('useBle').className=k=='ble'?'sel':'';
    $('wifiForm').hidden=k!='wifi';$('bleHelp').hidden=k!='ble'};
  $('conn').hidden=false;
  $('host').value=localStorage.host||'ats-mini.local';$('user').value=localStorage.user||'';$('pass').value=localStorage.pass||'';
  $('useWifi').onclick=()=>pick('wifi');$('useBle').onclick=()=>pick('ble');pick(kind);
  $('connectBtn').onclick=()=>{
    localStorage.kind=kind;localStorage.host=$('host').value;localStorage.user=$('user').value;localStorage.pass=$('pass').value;
    up=false;link('connecting…');
    native.connect(kind,$('host').value.trim(),$('user').value,$('pass').value);
  };
  window.nativeReady=()=>init();
  $('link').onclick=()=>$('conn').hidden=!$('conn').hidden;
  link('choose a connection');
}else if(location.protocol=='file:')useHttp=true;else connectSocket();

// ---------- Digit tuner: 9 digits, Hz ----------
const digits=[];
for(let p=8;p>=0;p--){
  const d=document.createElement('b');d.dataset.p=p;$('digits').append(d);digits.push(d);
  if(p==6||p==3)$('digits').append(Object.assign(document.createElement('i'),{textContent:' '}));
}
$('digits').append(Object.assign(document.createElement('small'),{textContent:'Hz'}));
let want=null,sending=false;
const resolution=()=>st.mode=='FM'?10000:st.mode=='AM'?1000:1;
function clampFreq(hz,dir){
  hz=Math.min(108e6,Math.max(150000,Math.round(hz)));
  if(hz>30e6&&hz<64e6)hz=dir<0?30e6:64e6; // The chip has no coverage here
  return hz;
}
function draw(hz){
  const text=String(hz).padStart(9,'0'),lead=text.search(/[1-9]/);
  digits.forEach((d,i)=>{d.textContent=text[i];d.className=i<lead?'zero':10**(8-i)<resolution()?'fine':''});
}
// Show the target at once, send only the newest value
async function tune(hz,dir){
  want=clampFreq(hz,dir);draw(want);
  if(sending)return;
  sending=true;
  let sent;
  do{sent=want;const mode=st.mode,band=st.bandIndex;await set({freq:sent});if(st.mode!=mode||st.bandIndex!=band)await refresh()}while(want!=sent);
  sending=false;want=null;draw(st.freq);
}
const current=()=>want??st.freq;
const bump=(d,n)=>{const unit=10**+d.dataset.p;if(unit>=resolution())tune(current()+n*unit,n)};
const zero=d=>{const unit=10**(+d.dataset.p+1);tune(current()-current()%unit,-1)};
digits.forEach(d=>{
  d.addEventListener('wheel',e=>{e.preventDefault();if(st.freq)bump(d,e.deltaY<0?1:-1)},{passive:false});
  d.oncontextmenu=e=>{e.preventDefault();if(st.freq)zero(d)};
  let y=null,moved=false,timer;
  d.onpointerdown=e=>{
    if(e.button)return;y=e.clientY;moved=false;d.setPointerCapture(e.pointerId);
    if(e.pointerType=='touch')timer=setTimeout(()=>{moved=true;zero(d)},600);
  };
  d.onpointermove=e=>{
    if(y==null)return;const n=Math.trunc((y-e.clientY)/22);
    if(n){clearTimeout(timer);moved=true;y-=n*22;bump(d,n)}
  };
  d.onpointerup=e=>{
    clearTimeout(timer);
    // Plain click: upper half up, lower half down
    if(y!=null&&!moved){const r=d.getBoundingClientRect();bump(d,e.clientY<r.top+r.height/2?1:-1)}
    y=null;
  };
  d.onpointercancel=()=>{clearTimeout(timer);y=null};
});

$('goForm').onsubmit=e=>{
  e.preventDefault();
  const m=$('goFreq').value.trim().replace(',','.').match(/^([\d.]+)\s*([mk]?)/i);
  if(!m)return;
  const v=parseFloat(m[1]),u=m[2].toLowerCase();
  tune(v*(u=='m'?1e6:u=='k'?1e3:v<200?1e6:v<150000?1e3:1),1);
  $('goFreq').blur();
};

// ---------- Bands with plain names ----------
const metres={'11M':'11 m','13M':'13 m','15M':'15 m','16M':'16 m','19M':'19 m','22M':'22 m','25M':'25 m','31M':'31 m','41M':'41 m','49M':'49 m','60M':'60 m','75M':'75 m','90M':'90 m','120M':'120 m'};
const range=b=>b.max<1800001?`${b.min/1000}–${b.max/1000} kHz`:`${+(b.min/1e6).toFixed(3)}–${+(b.max/1e6).toFixed(3)} MHz`;
function describe(b){
  if(b.name=='VHF')return['Broadcast','FM radio'];
  if(b.name=='ALL')return['General','Everything below 30 MHz'];
  if(b.name=='CB')return['General','CB radio'];
  if(b.mode!='AM')return['Ham radio (amateur)',b.name.replace('M',' m')+' amateur'];
  if(b.name.startsWith('LW'))return['Broadcast','Long wave'];
  if(b.max<=3500000)return['Broadcast','Medium wave '+b.name.slice(2)];
  return['Shortwave broadcast',(metres[b.name]||b.name)+' shortwave'];
}
function buildBands(){
  const groups={};
  ['Broadcast','Shortwave broadcast','Ham radio (amateur)','General'].forEach(g=>groups[g]=Object.assign(document.createElement('optgroup'),{label:g}));
  opt.bands.map((b,i)=>({b,i})).sort((a,c)=>a.b.min-c.b.min).forEach(({b,i})=>{const[g,n]=describe(b);groups[g].append(new Option(`${n}  ·  ${range(b)}`,i))});
  $('band').replaceChildren(...Object.values(groups));
  $('band').value=st.bandIndex;
}
$('band').onchange=e=>{e.target.blur();set({bandIndex:+e.target.value}).then(refresh)};
function buildModes(){
  const list=st.mode=='FM'?['FM']:opt.modes.filter(m=>m!='FM');
  $('modes').replaceChildren(...list.map(m=>{const b=document.createElement('button');b.textContent=m;b.dataset.mode=m;
    b.className=m==st.mode?'sel':'';b.onclick=()=>set({mode:m}).then(refresh);return b}));
}

// ---------- State ----------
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
const levels=['Off','Low','Medium','High'];
levels.forEach((n,i)=>{const b=document.createElement('button');b.textContent=n;b.onclick=()=>set({autoSquelch:i,squelch:0});$('auto').append(b)});
function show(s){
  const changed=st.mode!=s.mode;
  st=s;
  if(want==null)draw(s.freq);
  $('info').textContent=[s.mode,s.station,s.text,`signal ${s.rssi} dBµV`,`SNR ${s.snr} dB`,`battery ${(+s.battery).toFixed(2)} V`].filter(Boolean).join(' · ');
  document.querySelector('#meter i').style.width=Math.min(100,s.rssi*100/80)+'%';
  trace(s);
  if(opt.steps){fill('step',opt.steps,s.step);fill('bw',opt.bws,s.bw)}
  if(document.activeElement!=$('band'))$('band').value=s.bandIndex;
  if(document.activeElement!=$('vfo'))$('vfo').value=s.vfo;
  all('#modes button').forEach(b=>b.className=b.dataset.mode==s.mode?'sel':'');
  slider('volume',s.volume);slider('agc',s.agc,s.agcMax);slider('squelch',s.squelch);slider('avc',s.avc);slider('softmute',s.softmute);
  [...$('auto').children].forEach((b,i)=>b.className=i==s.autoSquelch?'sel':'');
  $('manualSq').hidden=s.autoSquelch>0;
  $('sqState').textContent=s.squelched?'muting noise':'';
  $('speaker').className=s.speaker?'on':'off';$('speaker').textContent=s.speaker?'Radio speaker on':'Radio speaker off';
  $('mute').className=s.mute?'off':'';$('mute').textContent=s.mute?'Unmute all':'Mute all';
  if(changed&&opt.bands){buildModes();spans()}
}
// Rolling signal history: shows activity without touching the audio
const history=[];
function trace(s){
  history.push([s.rssi,s.snr]);if(history.length>150)history.shift();
  const c=$('trace').getContext('2d');c.clearRect(0,0,600,56);
  history.forEach(([r,n],i)=>{
    const x=600-(history.length-i)*4,h=Math.min(54,r*54/70);
    c.fillStyle=n>5?'#3ddc97':'#3a5575';c.fillRect(x,56-h,3,h);
  });
}

for(const id of['step','bw'])$(id).onchange=e=>{e.target.blur();set({[id]:e.target.value})};
$('vfo').onchange=e=>{e.target.blur();set({vfo:+e.target.value}).then(refresh)};
for(const id of['volume','agc','squelch','avc','softmute']){
  $(id).oninput=e=>{const s=e.target.parentNode.querySelector('span');if(s)s.textContent=e.target.value};
  $(id).onchange=e=>{set({[id]:+e.target.value});e.target.blur()};
}
$('speaker').onclick=()=>set({speaker:!st.speaker});
$('mute').onclick=()=>set({mute:!st.mute});
all('[data-tune]').forEach(b=>b.onclick=()=>tune(current()+st.stepHz*+b.dataset.tune,+b.dataset.tune));
all('[data-seek]').forEach(b=>b.onclick=()=>api({cmd:'seek',dir:+b.dataset.seek}));
all('nav button').forEach(b=>b.onclick=()=>{
  all('nav button').forEach(o=>o.className=o==b?'sel':'');
  all('.tab').forEach(t=>t.hidden=t.id!=b.dataset.tab);
});

// ---------- Spectrum ----------
let last=null;
function spans(){
  const list=st.mode=='FM'?[2e6,5e6,10e6,20e6]:[50e3,200e3,500e3,1e6,5e6];
  $('span').replaceChildren(...list.map(v=>new Option(v>=1e6?v/1e6+' MHz':v/1e3+' kHz',v)));
  $('span').value=list[2];last=null;
}
function spectrum(r){
  last=r;
  const c=$('spectrum').getContext('2d'),n=r.rssi.length,W=600,H=180,max=Math.max(40,...r.rssi),x=i=>i*W/Math.max(1,n-1);
  c.clearRect(0,0,W,H);c.strokeStyle='#263242';c.fillStyle='#8b9bb0';c.font='12px system-ui';c.lineWidth=1;
  for(let i=0;i<=4;i++){
    const gx=i*W/4;c.beginPath();c.moveTo(gx,0);c.lineTo(gx,H-16);c.stroke();
    c.textAlign=i==0?'left':i==4?'right':'center';c.fillText(((r.from+r.step*(n-1)*i/4)/1e6).toFixed(3),gx,H-4);
  }
  c.beginPath();c.moveTo(0,H-18);r.rssi.forEach((v,i)=>c.lineTo(x(i),H-18-v*(H-26)/max));c.lineTo(W,H-18);
  c.fillStyle='#ffb34740';c.fill();c.strokeStyle='#ffb347';c.lineWidth=2;c.stroke();
  const cx=(st.freq-r.from)/(r.step*(n-1))*W;
  c.strokeStyle='#ff5d6c';c.beginPath();c.moveTo(cx,0);c.lineTo(cx,H-16);c.stroke();
}
$('scan').onclick=async()=>{
  const unit=st.mode=='FM'?10000:1000,points=100;
  const step=Math.max(unit,Math.round(+$('span').value/(points-1)/unit)*unit);
  $('scan').disabled=true;$('scan').textContent='Scanning…';
  const r=await api({cmd:'sweep',points,step});
  $('scan').disabled=false;$('scan').textContent='Scan around this frequency';
  if(r.ok)spectrum(r);
};
$('spectrum').onclick=e=>{
  if(!last)return;
  const b=$('spectrum').getBoundingClientRect(),hz=last.from+(e.clientX-b.left)/b.width*last.step*(last.rssi.length-1);
  const unit=st.mode=='FM'?100000:st.mode=='AM'?1000:100;
  tune(Math.round(hz/unit)*unit,1);
};

// ---------- Memories ----------
const fmt=(hz,mode)=>mode=='FM'?(hz/1e6).toFixed(2)+' MHz':mode=='AM'?hz/1000+' kHz':(hz/1000).toFixed(3)+' kHz';
async function loadMemories(){
  const r=await api({cmd:'memories'});if(!r.ok)return[];
  $('mems').replaceChildren(...r.list.map(m=>{
    const tr=document.createElement('tr');
    [m.slot,m.name||'—',fmt(m.freq,m.mode),m.mode].forEach(t=>tr.insertCell().textContent=t);
    const c=tr.insertCell(),go=document.createElement('button'),del=document.createElement('button');
    go.textContent='▶';del.textContent='✕';
    go.onclick=()=>api({cmd:'recall',slot:m.slot}).then(refresh);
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

// ---------- Settings: [key, label, hint, choices | [min,max,step]] ----------
const onOff=['Off','On'],ports=['Off','Ad hoc (app, JSON)','CAT TS-2000','FM-DX'];
const groups=[
 ['Screen',[['layout','Screen layout','',['Classic','S-meter','Big text']],['theme','Colours','','themes'],['brightness','Brightness','',[10,255,5]],
   ['sleepTimer','Screen off after (seconds)','0 = never',[0,255,5]],['sleepMode','While screen is off','',['Knob locked','Knob works','Deep power saving']],
   ['offTimer','Power off after (minutes)','0 = never',[0,240,5]],['zoom','Large menu text','',onOff]]],
 ['Knob',[['dialVolume','Turning the knob changes','',['Frequency','Volume']],['reverseScroll','Reverse menu direction','',onOff],
   ['encoderAccel','Faster when turned quickly','',onOff],['halfStep','Half-step encoder','Only if one click moves twice or not at all',onOff]]],
 ['Sound and reception',[['fmStereo','FM stereo','',['Automatic','Mono']],['fmRegion','FM region','',['Europe / Asia','Americas']],
   ['rds','Station information (RDS)','',['Name','Name + time','Name + ID','Name, ID, time','Everything (Europe)','Everything (US)','All + time (Europe)','All + time (US)','Off']],
   ['autoAntCap','Automatic antenna tuning (MW/LW)','',onOff],['audioClamp','Quiet muting circuit','Leave on',onOff],
   ['audioStream','Sound over Wi-Fi','Needs the extra ADC board soldered in',onOff]]],
 ['Connections',[['wifiMode','Wi-Fi','',['Off','Own hotspot','Hotspot + home network','Home network','Only fetch time']],
   ['bleMode','Bluetooth','',['Off','On (app, JSON)','CAT TS-2000','FM-DX','Keyboard / remote']],
   ['usbMode','USB port','',ports],['tcpMode','Network port 60000','',ports],['wifiPower','Wi-Fi power (dBm)','',[2,5,7,9,11,13,14,15,17,18,20]],
   ['blePower','Bluetooth power (dBm)','',[-12,-9,-6,-3,0,3,6,9]]]],
 ['Time',[['utcOffset','Time zone','','utcOffsets']]]];
function buildSettings(){
  const root=$('settings');root.replaceChildren();
  for(const[title,items]of groups){
    const sec=document.createElement('section');sec.append(Object.assign(document.createElement('h3'),{textContent:title}));
    for(const[key,label,hint,kind]of items){
      const row=document.createElement('div');row.className='setting';
      const name=document.createElement('span');name.textContent=label;
      if(hint)name.append(Object.assign(document.createElement('small'),{textContent:hint}));
      const list=typeof kind=='string'?opt[kind]:kind,isNumber=key=='brightness'||key=='sleepTimer'||key=='offTimer';
      const e=document.createElement(isNumber?'input':'select');
      if(isNumber){e.type='number';[e.min,e.max,e.step]=list}
      else if(key=='wifiPower'||key=='blePower')list.forEach(v=>e.add(new Option(v,v)));
      else list.forEach((n,i)=>e.add(new Option(n,i)));
      e.value=opt.settings[key];
      e.onchange=async()=>{
        opt.settings[key]=+e.value;
        if(key!='wifiMode')return set({[key]:+e.value});
        if(confirm('Change Wi-Fi mode? You may lose this connection.'))api({cmd:'wifi',mode:+e.value});
      };
      row.append(name,e);sec.append(row);
    }
    root.append(sec);
  }
  const sec=document.createElement('section');
  sec.innerHTML='<h3>More</h3><div class="row"><button id="syncTime">Set radio clock from this device</button></div><p class="note" id="pin"></p>'+
    (native?'':'<p><a href="/wifi">Wi-Fi networks and password</a> · <a href="/config">Advanced</a> · <a href="/status">Status</a> · <a href="/update">Update</a></p>');
  root.append(sec);
  $('pin').textContent='Bluetooth pairing PIN: '+opt.blePin;
  $('syncTime').onclick=()=>set({time:Math.floor(Date.now()/1000)});
  $('listen').hidden=!opt.settings.audioStream||!!native;
}
$('send').onclick=async()=>{
  try{$('res').value=JSON.stringify(await api(JSON.parse($('req').value)),null,1)}catch(e){$('res').value=String(e)}
};

// ---------- Audio stream (only with the I2S ADC mod) ----------
let audio,aws,at=0;
$('listen').onclick=()=>{
  if(aws){aws.close();audio.close();aws=audio=null;$('listen').className='';return}
  audio=new AudioContext();at=0;$('listen').className='on';
  aws=new WebSocket('ws://'+location.host+'/audio');aws.binaryType='arraybuffer';
  aws.onmessage=e=>{
    const pcm=new Int16Array(e.data);if(!pcm.length)return;
    const buf=audio.createBuffer(1,pcm.length,16000),d=buf.getChannelData(0);
    pcm.forEach((v,i)=>d[i]=v/32768);
    const src=audio.createBufferSource();src.buffer=buf;src.connect(audio.destination);
    if(at<audio.currentTime||at>audio.currentTime+.5)at=audio.currentTime+.1;
    src.start(at);at+=buf.duration;
  };
};

if(useHttp)init();
setInterval(()=>{if(up&&!busy&&!document.hidden)api({cmd:'get'})},800);
</script>
</body>
</html>
)HTML";

#endif // PAGE_APP_H
