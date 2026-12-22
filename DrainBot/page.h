// The phone control page. The ESP32 sends this text to the phone's browser.
#pragma once

static const char CONTROL_PAGE[] = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>Drain Bot</title>
<style>
:root{--yellow:#f7b500;--ink:#1c1a15;--paper:#f3f0e8;--card:#fff;--line:#cfc8b8;--mute:#5f594c;--red:#c4161c;--green:#1d6b3a}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{margin:0;height:100%}
body{font:600 15px/1.3 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;background:var(--paper);color:var(--ink);
 display:flex;flex-direction:column;max-width:520px;margin:0 auto;-webkit-user-select:none;user-select:none}
header{background:var(--yellow);padding:8px 14px;display:flex;align-items:center;gap:10px}
h1{font-size:18px;margin:0;flex:1;letter-spacing:-.01em}
.pill{background:var(--ink);color:#fff;border-radius:99px;padding:4px 10px;font-size:13px;white-space:nowrap}
.pill.off{background:var(--red)}
#msg{min-height:42px;padding:10px 14px;background:#e6e0d2;border-bottom:1px solid var(--line)}
#msg.warn{background:var(--red);color:#fff}
#msg.note{background:var(--ink);color:#fff}
main{flex:1;padding:10px 14px;display:flex;flex-direction:column;gap:10px;min-height:0}
.view{background:var(--card);border:1px solid var(--line);border-radius:10px;display:grid;grid-template-columns:1fr 104px;overflow:hidden}
.view svg{display:block;width:100%;height:132px}
.bin{border-left:1px solid var(--line);padding:8px 10px;display:flex;flex-direction:column;font-size:13px}
.bin b{font-size:18px}
.tank{flex:1;border:2px solid var(--ink);border-top:0;border-radius:0 0 6px 6px;position:relative;margin-top:6px;overflow:hidden;min-height:40px}
.tank i{position:absolute;left:0;right:0;bottom:0;height:0;background:#7a5c34;transition:height .3s}
.full .tank i{background:var(--red)}
.pads{display:grid;grid-template-columns:3fr 2fr;gap:12px}
.pad{display:grid;gap:6px}
.drive{grid-template-columns:repeat(3,1fr)}
.arm{grid-template-columns:1fr 1fr}
.cap{grid-column:1/-1;font-size:13px;color:var(--mute)}
button{font:inherit;color:var(--ink);background:var(--card);border:2px solid var(--ink);border-radius:10px;min-height:56px;padding:4px;touch-action:none;cursor:pointer}
button svg{width:26px;height:26px;display:block;margin:0 auto;fill:currentColor;pointer-events:none}
button small{display:block;font-size:12px;pointer-events:none}
button.on,button:active{background:var(--yellow)}
button:disabled{opacity:.4;cursor:default}
button:focus-visible,input:focus-visible{outline:3px solid #1f5fd0;outline-offset:2px}
.acts{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.acts button{min-height:50px;touch-action:manipulation}
.acts button.live{background:var(--green);border-color:var(--green);color:#fff}
label{display:grid;grid-template-columns:auto 1fr 44px;gap:10px;align-items:center;font-size:14px}
input[type=range]{width:100%;height:32px;accent-color:var(--ink)}
.noarm #arm,.noarm #clean{display:none}
.noarm .pads,.noarm .acts{grid-template-columns:1fr}
.noarm .drive button{min-height:72px}
.nowall #wall,.nowall #twf,.nowall #twr,.nowall #auto,.nobin #bin{display:none}
.nobin .view{grid-template-columns:1fr}
footer{position:sticky;bottom:0;padding:8px 14px calc(10px + env(safe-area-inset-bottom));background:var(--paper)}
#stop{width:100%;min-height:64px;background:var(--red);border-color:var(--red);color:#fff;font-size:22px;letter-spacing:.06em}
#stop:active{background:#8f0f14}
</style>
</head>
<body>
<header><h1>Drain Bot</h1><span class="pill" id="bat" hidden></span><span class="pill off" id="link">Connecting</span></header>
<div id="msg" role="status" aria-live="polite">Connecting to the robot</div>
<main>
 <section class="view" id="view" aria-label="Sensors">
  <svg viewBox="0 0 250 132" role="img" aria-label="Robot seen from above with sensor distances">
   <g id="wall"><rect id="wallbar" x="232" y="6" width="10" height="120" fill="#8d8470"/>
    <line id="lf" x1="158" y1="58" x2="232" y2="58" stroke="#1c1a15" stroke-width="2" stroke-dasharray="4 4"/>
    <line id="lr" x1="158" y1="108" x2="232" y2="108" stroke="#1c1a15" stroke-width="2" stroke-dasharray="4 4"/></g>
   <rect id="ahead" x="104" y="6" width="42" height="6" rx="2" fill="#8d8470"/>
   <line id="fl" x1="125" y1="14" x2="125" y2="36" stroke="#1c1a15" stroke-width="2" stroke-dasharray="4 4"/>
   <rect x="104" y="46" width="42" height="74" rx="6" fill="#f7b500" stroke="#1c1a15" stroke-width="2"/>
   <path d="M108 46v-8h34v8" fill="none" stroke="#1c1a15" stroke-width="4"/>
   <g fill="#1c1a15"><rect x="96" y="54" width="8" height="20" rx="2"/><rect x="146" y="54" width="8" height="20" rx="2"/><rect x="96" y="94" width="8" height="20" rx="2"/><rect x="146" y="94" width="8" height="20" rx="2"/></g>
   <g font-size="14" font-weight="700" fill="#1c1a15" font-family="inherit">
    <text id="tf" x="94" y="26" text-anchor="end">--</text>
    <text id="twf" x="194" y="52" text-anchor="middle">--</text>
    <text id="twr" x="194" y="102" text-anchor="middle">--</text></g>
  </svg>
  <div class="bin" id="bin"><span>Container</span><b id="binpct">--</b><div class="tank"><i id="fill"></i></div></div>
 </section>
 <div class="pads">
  <div class="pad drive">
   <span class="cap">Drive (hold)</span>
   <span></span><button data-k="d" data-v="F" aria-label="Forward"><svg viewBox="0 0 24 24"><path d="M12 4l9 14H3z"/></svg></button><span></span>
   <button data-k="d" data-v="L" aria-label="Turn left"><svg viewBox="0 0 24 24"><path d="M4 12L18 3v18z"/></svg></button>
   <button data-k="d" data-v="B" aria-label="Backward"><svg viewBox="0 0 24 24"><path d="M12 20L3 6h18z"/></svg></button>
   <button data-k="d" data-v="R" aria-label="Turn right"><svg viewBox="0 0 24 24"><path d="M20 12L6 21V3z"/></svg></button>
  </div>
  <div class="pad arm" id="arm">
   <span class="cap">Bucket (hold)</span>
   <button data-k="a" data-v="U">Arm<small>up</small></button><button data-k="b" data-v="U">Tip<small>out</small></button>
   <button data-k="a" data-v="D">Arm<small>down</small></button><button data-k="b" data-v="D">Tip<small>back</small></button>
  </div>
 </div>
 <label>Speed<input id="spd" type="range" min="90" max="255" step="5" value="90"><output id="spdv">--</output></label>
 <div class="acts"><button id="auto">Follow wall</button><button id="clean">Clean here</button></div>
</main>
<footer><button id="stop">STOP</button></footer>
<script>
const $=id=>document.getElementById(id);
const held={};            // d, a, b -> value while a button is held
let release={};           // keys that need one final "S"
let act='',busy=false,again=false,online=false,fails=0,lastSeq=-1,msgUntil=0,timer=0,speedDirty=false,speedSet=false;

function query(){
  const q=[];
  if(act){q.push('act='+act);act=''}
  for(const k of 'dab'){
    if(held[k])q.push(k+'='+held[k]);
    else if(release[k])q.push(k+'=S');
  }
  release={};
  if(speedSet&&(held.d||speedDirty)){q.push('v='+$('spd').value);speedDirty=false}
  return q.join('&');
}
async function send(){
  if(busy){again=true;return}
  busy=true;clearTimeout(timer);
  const ctl=new AbortController(),t=setTimeout(()=>ctl.abort(),900),stopping=act==='stop';
  try{
    const r=await fetch('/api?'+query(),{signal:ctl.signal,cache:'no-store'});
    if(!r.ok)throw 0;
    const s=await r.json();
    fails=0;online=true;show(s);
  }catch(e){
    if(stopping)act='stop';                       // never lose a STOP
    if(++fails>=2&&(online||fails===2)){online=false;offline()}
  }
  clearTimeout(t);busy=false;
  if(again){again=false;send()}
  else timer=setTimeout(send,Object.keys(held).length?120:220);
}
const showSpeed=()=>text('spdv',Math.round(100*$('spd').value/$('spd').max)+'%');
function text(id,v){if($(id).textContent!==v)$(id).textContent=v}
function banner(t,c){text('msg',t);$('msg').className=c}
function offline(){
  $('link').className='pill off';text('link','Offline');
  banner('No connection. Join the DrainBot Wi-Fi and turn off mobile data.','warn');
}
const cm=(v,has)=>!has?'none':v===-2?'check':v<0?'clear':v+' cm';
function show(s){
  const [hf,hw,hb,hv,ha]=s.has;
  if(!speedSet){                                 // the limits come from config.h
    speedSet=true;[$('spd').min,$('spd').max]=[s.spd[0],s.spd[2]];$('spd').value=s.spd[1];showSpeed();
  }
  $('link').className='pill';text('link',{manual:'Manual',auto:'Auto',clean:'Cleaning'}[s.mode]);
  text('tf',cm(s.f,hf));text('twf',cm(s.wf,hw));text('twr',cm(s.wr,hw));
  $('ahead').setAttribute('fill',s.blk?'#c4161c':'#8d8470');
  // Draw the wall on whichever side the sensors face.
  $('wall').setAttribute('transform',s.right?'':'matrix(-1 0 0 1 250 0)');
  for(const id of['twf','twr'])$(id).setAttribute('x',s.right?194:56);
  $('tf').setAttribute('x',s.right?94:156);$('tf').setAttribute('text-anchor',s.right?'end':'start');
  $('wallbar').setAttribute('opacity',hw&&(s.wf>=0||s.wr>=0)?1:.25);
  text('binpct',!hb?'none':s.bin===-2?'check':s.bin<0?'--':s.bin+'%');
  $('fill').style.height=(hb&&s.bin>0?s.bin:0)+'%';$('bin').classList.toggle('full',!!s.full);
  $('bat').hidden=!(hv&&s.bat>0);text('bat',s.bat.toFixed(1)+' V');$('bat').classList.toggle('off',!!s.low);
  $('auto').classList.toggle('live',s.mode==='auto');$('clean').classList.toggle('live',s.mode==='clean');
  $('auto').disabled=!(hf&&hw);
  // Hide whatever is not fitted.
  for(const [c,on] of[['noarm',ha],['nowall',hw],['nobin',hb]])document.body.classList.toggle(c,!on);

  if(s.seq!==lastSeq){
    if(s.msg&&(lastSeq>=0||s.lvl===2)){
      msgUntil=Date.now()+4000;banner(s.msg,s.lvl===2?'warn':'note');
      if(s.lvl===2&&navigator.vibrate)navigator.vibrate([120,60,120]);
    }
    lastSeq=s.seq;
  }
  if(Date.now()<msgUntil)return;
  if(s.f===-2&&hf)banner('Front sensor not responding. Obstacle stop is off.','warn');
  else if(s.blk)banner('Obstacle ahead. Forward is locked.','warn');
  else if(s.full)banner('Container full. Empty it to continue.','warn');
  else if(s.low)banner('Battery low. Recharge soon.','warn');
  else if(s.mode==='clean')banner('Cleaning: '+s.step,'note');
  else if(s.mode==='auto')banner(s.step==='Bend'?'Following the wall: turning at a bend':'Following the wall','note');
  else banner('Ready','');
}
function press(k,v){held[k]=v;send()}
function letGo(k){if(held[k]){delete held[k];release[k]=1;send()}}
function letGoAll(){for(const k of 'dab')letGo(k);document.querySelectorAll('button.on').forEach(b=>b.classList.remove('on'))}
document.querySelectorAll('button[data-k]').forEach(b=>{
  const k=b.dataset.k,v=b.dataset.v;
  const up=()=>{if(b.classList.contains('on')){b.classList.remove('on');letGo(k)}};
  b.addEventListener('pointerdown',e=>{e.preventDefault();b.setPointerCapture(e.pointerId);b.classList.add('on');press(k,v)});
  for(const n of['pointerup','pointercancel','lostpointercapture'])b.addEventListener(n,up);
  b.addEventListener('keydown',e=>{if((e.key===' '||e.key==='Enter')&&!e.repeat){e.preventDefault();b.classList.add('on');press(k,v)}});
  b.addEventListener('keyup',up);b.addEventListener('blur',up);
});
function tap(a){act=a;send()}
$('stop').addEventListener('pointerdown',()=>{letGoAll();tap('stop')});
$('stop').addEventListener('click',()=>{letGoAll();tap('stop')});
$('auto').addEventListener('click',()=>tap($('auto').classList.contains('live')?'stop':'auto'));
$('clean').addEventListener('click',()=>tap($('clean').classList.contains('live')?'stop':'clean'));
$('spd').addEventListener('input',()=>{showSpeed();speedDirty=true});
const keys={ArrowUp:'F',ArrowDown:'B',ArrowLeft:'L',ArrowRight:'R'};
addEventListener('keydown',e=>{
  if(e.target.id==='spd')return;
  if(e.key==='Escape'){letGoAll();tap('stop')}
  if(keys[e.key]&&!e.repeat){e.preventDefault();press('d',keys[e.key])}
});
addEventListener('keyup',e=>{if(keys[e.key]&&held.d===keys[e.key])letGo('d')});
addEventListener('contextmenu',e=>e.preventDefault());
addEventListener('blur',letGoAll);
document.addEventListener('visibilitychange',()=>{if(document.hidden){letGoAll();tap('stop')}});
send();
</script>
</body>
</html>
)HTML";
