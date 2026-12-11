#include "web.h"
#include <WebServer.h>
#include "door_hw.h"
#include "car.h"
#include "light.h"
#include "charge.h"
#include "net.h"
#include "secrets.h"
#include "auth.h"
#include <esp_random.h>

static WebServer server(80);

// One self-contained page (no internet needed): neon "night garage" look. It asks /api/status
// twice a second and animates the door, the light and the battery; every button answers with a
// message (toast), big events get a banner, and the phone buzzes on a tap.
//
// Security: the page itself holds no data. Every /api call except /api/login needs the session
// token (X-Token header) that a correct PIN gives (lib/control/auth: 5 wrong PINs = 60 s lock-out,
// 30 min idle = logged out). Commands are POST only. Responses forbid caching and framing.
static const char PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0b0614">
<title>Smart Garage</title>
<style>
:root{--bg:#0b0614;--panel:rgba(20,10,34,.78);--line:rgba(255,255,255,.09);--ink:#f3eefe;--dim:#a89cc4;
--pink:#ff2e88;--cyan:#22e4ff;--yel:#ffd23f;--grn:#39ff88;--red:#ff3b4e;--display:Impact,'Arial Black','Haettenschweiler',sans-serif}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html{background:var(--bg)}
body{margin:0;min-height:100vh;color:var(--ink);font:15px/1.4 system-ui,-apple-system,'Segoe UI',Roboto,sans-serif;
background:radial-gradient(120% 60% at 50% 0%,#3a0f4f 0%,#170a2a 45%,var(--bg) 75%);overflow-x:hidden}
/* synthwave floor */
body:before{content:"";position:fixed;left:-50%;right:-50%;bottom:0;height:45vh;z-index:-1;opacity:.35;
background:linear-gradient(transparent 0 96%,var(--pink) 96%) 0 0/100% 34px,linear-gradient(90deg,transparent 0 97%,var(--cyan) 97%) 0 0/34px 100%;
transform:perspective(300px) rotateX(62deg);transform-origin:bottom;-webkit-mask:linear-gradient(transparent,#000 70%);mask:linear-gradient(transparent,#000 70%)}
header{display:flex;align-items:center;justify-content:space-between;padding:18px 18px 6px;gap:12px}
.sign{font-family:var(--display);font-style:italic;font-size:30px;letter-spacing:.02em;line-height:.9;text-transform:uppercase;margin:0;
color:#fff;text-shadow:0 0 6px var(--pink),0 0 18px var(--pink),0 0 36px var(--pink);animation:flick 6s infinite}
.sign small{display:block;font-size:13px;letter-spacing:.35em;color:var(--cyan);text-shadow:0 0 8px var(--cyan);font-style:normal;margin-top:6px}
@keyframes flick{0%,92%,96%,100%{opacity:1}93%,95%{opacity:.45}}
.live{display:flex;align-items:center;gap:7px;font:700 12px/1 system-ui;letter-spacing:.15em;padding:8px 11px;border-radius:99px;border:1px solid var(--line);background:var(--panel)}
.live i{width:8px;height:8px;border-radius:50%;background:var(--grn);box-shadow:0 0 10px var(--grn);animation:pulse 1.6s infinite}
.live.off i{background:var(--red);box-shadow:0 0 10px var(--red);animation:none}
@keyframes pulse{50%{opacity:.35}}
main{display:grid;gap:14px;padding:10px 14px 28px;grid-template-columns:repeat(auto-fit,minmax(300px,1fr));max-width:1100px;margin:auto}
.card{position:relative;background:var(--panel);border:1px solid var(--line);border-radius:18px;padding:16px;backdrop-filter:blur(8px);-webkit-backdrop-filter:blur(8px);overflow:hidden}
.card:after{content:"";position:absolute;inset:0;border-radius:inherit;pointer-events:none;box-shadow:inset 0 1px 0 rgba(255,255,255,.06)}
.tag{font-family:var(--display);font-style:italic;text-transform:uppercase;font-size:15px;letter-spacing:.08em;color:var(--dim);margin:0 0 10px;display:flex;justify-content:space-between;align-items:center}
.state{font-family:var(--display);font-style:italic;text-transform:uppercase;font-size:40px;line-height:1;margin:0;letter-spacing:.01em;transition:color .3s,text-shadow .3s}
.sub{color:var(--dim);margin:4px 0 12px;min-height:1.4em}
.g{color:var(--grn);text-shadow:0 0 14px rgba(57,255,136,.55)}.y{color:var(--yel);text-shadow:0 0 14px rgba(255,210,63,.5)}
.r{color:var(--red);text-shadow:0 0 14px rgba(255,59,78,.6)}.c{color:var(--cyan);text-shadow:0 0 14px rgba(34,228,255,.5)}
/* door scene */
.scene{width:100%;height:auto;display:block;margin:4px 0 12px}
#slats{transition:transform 1.1s cubic-bezier(.45,0,.3,1)}
.laser{stroke:var(--red);stroke-width:2;filter:drop-shadow(0 0 3px var(--red));transition:opacity .2s}
.laser.cut{stroke-dasharray:6 7;animation:dash .5s linear infinite}
@keyframes dash{to{stroke-dashoffset:-13}}
.zone{transition:fill .3s,opacity .3s}
#carIn{transition:opacity .4s,transform .6s}
.chips{display:flex;flex-wrap:wrap;gap:6px;margin-bottom:12px}
.chip{font-size:12px;font-weight:600;padding:5px 9px;border-radius:99px;border:1px solid var(--line);background:rgba(255,255,255,.04);display:flex;gap:6px;align-items:center}
.chip:before{content:"";width:7px;height:7px;border-radius:50%;background:var(--grn);box-shadow:0 0 8px var(--grn)}
.chip.bad{border-color:rgba(255,59,78,.5);color:#ffd5da}.chip.bad:before{background:var(--red);box-shadow:0 0 8px var(--red)}
.chip.idle:before{background:var(--dim);box-shadow:none}
.row{display:flex;gap:8px}
button{flex:1;position:relative;overflow:hidden;font-family:var(--display);font-style:italic;text-transform:uppercase;font-size:18px;letter-spacing:.06em;
color:#fff;padding:14px 8px;border-radius:12px;border:1px solid rgba(255,255,255,.14);background:linear-gradient(180deg,rgba(255,255,255,.08),rgba(255,255,255,.02));
cursor:pointer;transition:transform .12s,box-shadow .2s,border-color .2s,background .2s;touch-action:manipulation}
button:active{transform:scale(.96)}
button.p{border-color:var(--pink);box-shadow:0 0 16px rgba(255,46,136,.35),inset 0 0 12px rgba(255,46,136,.2)}
button.cy{border-color:var(--cyan);box-shadow:0 0 16px rgba(34,228,255,.3),inset 0 0 12px rgba(34,228,255,.15)}
button.warn{border-color:var(--red);box-shadow:0 0 16px rgba(255,59,78,.35),inset 0 0 12px rgba(255,59,78,.18)}
button.busy{pointer-events:none;opacity:.7}button.busy:after{content:"";position:absolute;left:0;bottom:0;height:3px;width:40%;background:#fff;animation:load .7s ease-in-out infinite}
@keyframes load{0%{left:-40%}100%{left:100%}}
.seg{display:flex;background:rgba(0,0,0,.35);border:1px solid var(--line);border-radius:12px;padding:4px;gap:4px}
.seg button{border:0;background:none;box-shadow:none;font-size:16px;padding:11px 4px;color:var(--dim)}
.seg button.on{color:#111;background:var(--yel);box-shadow:0 0 18px rgba(255,210,63,.55)}
/* bulb */
.bulbwrap{display:flex;align-items:center;gap:16px;margin-bottom:12px}
.bulb{width:78px;height:78px;flex:none;border-radius:50%;display:grid;place-items:center;background:radial-gradient(circle at 50% 40%,#2b2140,#120a1e);border:1px solid var(--line);transition:all .4s}
.bulb svg{width:40px;height:40px;fill:#4a3d63;transition:fill .4s}
.bulb.on{background:radial-gradient(circle at 50% 40%,#fff6c9,#ffd23f 45%,#7a5200);box-shadow:0 0 30px rgba(255,210,63,.8),0 0 80px rgba(255,210,63,.35);border-color:#ffe27a}
.bulb.on svg{fill:#4a3300}
/* battery */
.batt{position:relative;height:64px;border:2px solid rgba(255,255,255,.25);border-radius:12px;padding:5px;margin:6px 10px 14px 0}
.batt:after{content:"";position:absolute;right:-10px;top:20px;width:7px;height:20px;border-radius:0 4px 4px 0;background:rgba(255,255,255,.25)}
.fill{height:100%;width:0;border-radius:7px;background:linear-gradient(90deg,#14b866,var(--grn));box-shadow:0 0 20px rgba(57,255,136,.5);transition:width .6s ease,background .4s;position:relative;overflow:hidden}
.fill.chg:after{content:"";position:absolute;inset:0;background:linear-gradient(100deg,transparent 30%,rgba(255,255,255,.45) 50%,transparent 70%);animation:sweep 1.4s linear infinite}
@keyframes sweep{from{transform:translateX(-100%)}to{transform:translateX(100%)}}
.pct{position:absolute;inset:0;display:grid;place-items:center;font-family:var(--display);font-style:italic;font-size:30px;text-shadow:0 2px 6px #000}
.stats{display:grid;grid-template-columns:repeat(3,1fr);gap:8px;margin-bottom:12px}
.stat{background:rgba(0,0,0,.3);border:1px solid var(--line);border-radius:12px;padding:9px 10px}
.stat b{display:block;font:700 20px/1.1 system-ui;font-variant-numeric:tabular-nums;letter-spacing:-.01em}
.stat span{font-size:11px;letter-spacing:.12em;text-transform:uppercase;color:var(--dim)}
.est{font:600 10px/1 system-ui;letter-spacing:.14em;color:var(--yel);border:1px solid rgba(255,210,63,.45);padding:4px 7px;border-radius:99px}
.hint{display:flex;align-items:center;gap:10px;padding:10px 12px;border-radius:12px;border:1px dashed rgba(34,228,255,.4);color:#c9f6ff;margin-bottom:12px;font-size:14px}
.hint svg{flex:none;width:26px;height:26px;fill:var(--cyan);animation:tap 1.8s ease-in-out infinite}
@keyframes tap{50%{transform:translateY(-3px) rotate(-8deg)}}
/* toast + banner */
#toasts{position:fixed;left:50%;bottom:calc(18px + env(safe-area-inset-bottom));transform:translateX(-50%);display:flex;flex-direction:column;gap:8px;z-index:9;width:min(92vw,420px)}
.toast{display:flex;gap:10px;align-items:center;padding:12px 14px;border-radius:12px;background:rgba(10,4,18,.92);border:1px solid var(--line);border-left:4px solid var(--grn);
box-shadow:0 10px 30px rgba(0,0,0,.5);animation:tin .25s ease-out;font-weight:600}
.toast.bad{border-left-color:var(--red)}.toast.info{border-left-color:var(--cyan)}
.toast.out{animation:tout .25s ease-in forwards}
@keyframes tin{from{opacity:0;transform:translateY(12px) scale(.97)}}@keyframes tout{to{opacity:0;transform:translateY(8px)}}
/* PIN lock screen */
#lock{position:fixed;inset:0;z-index:20;display:none;place-items:center;background:radial-gradient(120% 70% at 50% 0%,#3a0f4f,#0b0614 70%)}
#lock.show{display:grid}
.lockbox{width:min(88vw,320px);text-align:center}
.lockbox .sign{font-size:34px;margin-bottom:18px}
.dots{display:flex;justify-content:center;gap:12px;margin:16px 0 18px;min-height:16px}
.dots i{width:14px;height:14px;border-radius:50%;border:2px solid var(--cyan);box-shadow:0 0 8px rgba(34,228,255,.5)}
.dots i.f{background:var(--cyan)}
.dots.shake{animation:shake .4s}
@keyframes shake{20%,60%{transform:translateX(-10px)}40%,80%{transform:translateX(10px)}}
.pad{display:grid;grid-template-columns:repeat(3,1fr);gap:10px}
.pad button{font-size:26px;padding:16px 0}
#lockMsg{min-height:1.4em;color:var(--dim);margin:0 0 6px}
#lockMsg.bad{color:var(--red)}
.logout{background:none;border:1px solid var(--line);box-shadow:none;flex:none;font-size:12px;padding:8px 10px;color:var(--dim);font-family:system-ui;font-style:normal;letter-spacing:.1em}
#banner{position:fixed;inset:0;display:grid;place-items:center;pointer-events:none;z-index:10;opacity:0}
#banner.show{animation:ban 2.6s ease forwards}
#banner div{font-family:var(--display);font-style:italic;text-transform:uppercase;font-size:clamp(40px,11vw,92px);line-height:.95;text-align:center;
color:var(--yel);-webkit-text-stroke:2px #000;text-shadow:4px 4px 0 #000,0 0 40px rgba(255,210,63,.6);padding:20px 0;width:100%;
background:linear-gradient(90deg,transparent,rgba(0,0,0,.75) 15%,rgba(0,0,0,.75) 85%,transparent)}
#banner div small{display:block;font-size:.3em;letter-spacing:.3em;color:#fff;-webkit-text-stroke:0;text-shadow:0 0 10px #000;margin-top:8px}
#banner.bad div{color:var(--red);text-shadow:4px 4px 0 #000,0 0 40px rgba(255,59,78,.6)}
@keyframes ban{0%{opacity:0;transform:scale(1.25)}12%{opacity:1;transform:scale(1)}80%{opacity:1}100%{opacity:0}}
@media (prefers-reduced-motion:reduce){*,*:before,*:after{animation:none!important;transition:none!important}}
</style></head><body>
<header><h1 class="sign">Smart Garage<small>Bay 01 &middot; Open 24/7</small></h1><div style="display:flex;gap:8px;align-items:center"><div class="live" id="live"><i></i><span>LIVE</span></div><button class="logout" id="logout">LOCK</button></div></header>
<main>
<section class="card">
<p class="tag">Door <span id="doorReason" class="sub" style="margin:0"></span></p>
<p class="state" id="door">&mdash;</p><p class="sub" id="doorNote">Connecting&hellip;</p>
<svg class="scene" viewBox="0 0 320 150" aria-hidden="true">
<defs><clipPath id="clip"><rect x="70" y="22" width="180" height="104"/></clipPath>
<linearGradient id="slat" x1="0" x2="0" y1="0" y2="1"><stop offset="0" stop-color="#3b2a5a"/><stop offset="1" stop-color="#221636"/></linearGradient></defs>
<rect class="zone" id="zone" x="20" y="128" width="280" height="18" rx="4" fill="#22e4ff" opacity=".08"/>
<text x="160" y="141" text-anchor="middle" font-size="9" fill="#a89cc4" letter-spacing="2" id="zoneTxt">SWING ZONE CLEAR</text>
<rect x="62" y="14" width="196" height="114" rx="4" fill="#120a1e" stroke="#ff2e88" stroke-width="2" style="filter:drop-shadow(0 0 6px #ff2e88)"/>
<g id="carIn" opacity="0"><path d="M108 112h104l-8-20c-2-5-6-8-12-8h-62c-6 0-10 3-12 8z" fill="#22e4ff" opacity=".85"/>
<rect x="100" y="104" width="120" height="14" rx="5" fill="#22e4ff"/><circle cx="125" cy="120" r="7" fill="#0b0614" stroke="#22e4ff" stroke-width="3"/><circle cx="195" cy="120" r="7" fill="#0b0614" stroke="#22e4ff" stroke-width="3"/></g>
<g clip-path="url(#clip)"><g id="slats">
<rect x="70" y="22" width="180" height="104" fill="url(#slat)"/>
<g stroke="#0b0614" stroke-width="2"><line x1="70" y1="43" x2="250" y2="43"/><line x1="70" y1="64" x2="250" y2="64"/><line x1="70" y1="85" x2="250" y2="85"/><line x1="70" y1="106" x2="250" y2="106"/></g>
<rect x="146" y="114" width="28" height="4" rx="2" fill="#ffd23f"/></g></g>
<line class="laser" id="laser" x1="64" y1="122" x2="256" y2="122"/>
</svg>
<div class="chips"><span class="chip" id="cBeam">Beam</span><span class="chip" id="cOut">Outside</span><span class="chip idle" id="cCar">Car</span></div>
<div class="row"><button class="cy" data-cmd="open">Open</button><button class="warn" data-cmd="stop">Stop</button><button class="p" data-cmd="close">Close</button></div>
</section>
<section class="card">
<p class="tag">Light</p>
<div class="bulbwrap"><div class="bulb" id="bulb"><svg viewBox="0 0 24 24"><path d="M12 2a7 7 0 0 0-4 12.7V17a1 1 0 0 0 1 1h6a1 1 0 0 0 1-1v-2.3A7 7 0 0 0 12 2zM9 20h6v1a1 1 0 0 1-1 1h-4a1 1 0 0 1-1-1z"/></svg></div>
<div><p class="state" id="light">&mdash;</p><p class="sub" id="lightWhy" style="margin:4px 0 0"></p></div></div>
<div class="seg"><button data-cmd="light_auto" id="mAUTO">Auto</button><button data-cmd="light_on" id="mON">On</button><button data-cmd="light_off" id="mOFF">Off</button></div>
<p class="sub" style="margin:10px 0 0;font-size:13px">Auto: on while a car is parked, off 10 s after it leaves.</p>
</section>
<section class="card">
<p class="tag">EV Charging <span class="est" id="est">ESTIMATED</span></p>
<p class="state" id="chg">&mdash;</p><p class="sub" id="chgWhy"></p>
<div class="batt"><div class="fill" id="fill"></div><div class="pct" id="pct">0%</div></div>
<div class="hint" id="hint"><svg viewBox="0 0 24 24"><path d="M7 3h10a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2zm5 4a3 3 0 1 0 0 6 3 3 0 0 0 0-6z"/></svg><span id="hintTxt">Park the car, then tap the key tag on the reader.</span></div>
<div class="stats">
<div class="stat"><b id="v">&ndash;</b><span>Volts</span></div><div class="stat"><b id="ma">&ndash;</b><span>mA</span></div><div class="stat"><b id="w">&ndash;</b><span>Watts</span></div>
<div class="stat"><b id="wh">&ndash;</b><span>mWh</span></div><div class="stat"><b id="sess">&ndash;</b><span>Session</span></div><div class="stat"><b id="eta">&ndash;</b><span>To full</span></div>
</div>
<div class="row"><button class="warn" data-cmd="charge_stop">Stop &amp; reset</button></div>
</section>
</main>
<div id="lock"><div class="lockbox"><h1 class="sign">Smart Garage<small>Enter PIN</small></h1>
<div class="dots" id="dots"></div><p id="lockMsg"></p>
<div class="pad" id="pad"></div></div></div>
<div id="toasts"></div><div id="banner"><div id="bannerTxt"></div></div>
<script>
const $=id=>document.getElementById(id);let prev=null,fails=0,token=sessionStorage.getItem('t')||'',pin='';
async function api(path,body){const r=await fetch(path,{method:body?'POST':'GET',cache:'no-store',
headers:{'X-Token':token,'Content-Type':'application/x-www-form-urlencoded'},body:body||undefined});
if(r.status==401){lock('');throw new Error('locked')}return r.json()}
function lock(msg,bad){token='';sessionStorage.removeItem('t');pin='';dots();$('lockMsg').textContent=msg||'';$('lockMsg').className=bad?'bad':'';$('lock').className='show'}
function dots(){$('dots').innerHTML='<i class="f"></i>'.repeat(pin.length)+'<i></i>'.repeat(Math.max(0,6-pin.length))}
async function tryPin(){try{const r=await(await fetch('/api/login',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'pin='+encodeURIComponent(pin)})).json();
if(r.ok){token=r.token;sessionStorage.setItem('t',token);$('lock').className='';buzz(20);toast('Welcome back','info');prev=null;refresh()}
else{buzz([60,40,60]);$('dots').classList.remove('shake');void $('dots').offsetWidth;$('dots').classList.add('shake');pin='';dots();
$('lockMsg').textContent=r.msg;$('lockMsg').className='bad'}}catch(e){$('lockMsg').textContent='No answer from the garage'}}
['1','2','3','4','5','6','7','8','9','C','0','OK'].forEach(k=>{const b=document.createElement('button');b.textContent=k;
b.className=k=='OK'?'cy':k=='C'?'warn':'';b.onclick=()=>{buzz(10);if(k=='C')pin='';else if(k=='OK'){if(pin.length>=4)tryPin()}else if(pin.length<8)pin+=k;dots()};$('pad').appendChild(b)});
document.addEventListener('keydown',e=>{if(!$('lock').className)return;if(/^[0-9]$/.test(e.key)&&pin.length<8)pin+=e.key;else if(e.key=='Backspace')pin=pin.slice(0,-1);else if(e.key=='Enter'&&pin.length>=4)return tryPin();dots()});
$('logout').onclick=async()=>{try{await api('/api/logout','x=1')}catch(e){}lock('Locked')};
const buzz=ms=>{try{navigator.vibrate&&navigator.vibrate(ms)}catch(e){}};
function toast(msg,kind){const t=document.createElement('div');t.className='toast '+(kind||'');t.textContent=msg;$('toasts').prepend(t);
while($('toasts').children.length>3)$('toasts').lastChild.remove();setTimeout(()=>{t.classList.add('out');setTimeout(()=>t.remove(),260)},2600)}
function banner(big,small,bad){const b=$('banner');$('bannerTxt').innerHTML=big+(small?'<small>'+small+'</small>':'');b.className='';void b.offsetWidth;b.className='show'+(bad?' bad':'')}
document.querySelectorAll('[data-cmd]').forEach(b=>b.onclick=async()=>{buzz(15);b.classList.add('busy');
try{const r=await api('/api/cmd','do='+b.dataset.cmd);toast(r.msg,r.ok?'':'bad');if(!r.ok)buzz([40,60,40]);refresh()}
catch(e){if(e.message!='locked')toast('No answer from the garage','bad')}b.classList.remove('busy')});
const doorPos={OPEN:-100,OPENING:-100,CLOSED:0,CLOSING:0,STOPPED:-50,UNKNOWN:-50,FAULT:-50};/* % of the 104-unit door */
const doorCls={OPEN:'g',CLOSED:'c',OPENING:'y',CLOSING:'y',STOPPED:'y',UNKNOWN:'y',FAULT:'r'};
const fmt=(x,d)=>x.toFixed(d);
function render(s){
const door=s.door;$('door').textContent=door;$('door').className='state '+(doorCls[door]||'');
$('slats').style.transform='translateY('+(doorPos[door]*1.04)+'px)';
let note='All clear';if(s.beam_fault)note='Beam sensor fault - treated as blocked';else if(s.outside_fault)note='Outside sensor fault - treated as blocked';
else if(s.beam_blocked)note='Something is in the doorway';else if(s.outside_blocked)note='Something is in the swing zone';
else if(door=='OPENING')note='Opening\u2026';else if(door=='CLOSING')note='Closing\u2026';
$('doorNote').textContent=note;$('doorReason').textContent=s.door_reason=='OK'?'':s.door_reason;
$('laser').classList.toggle('cut',s.beam_blocked);
$('zone').setAttribute('fill',s.outside_blocked?'#ff3b4e':'#22e4ff');$('zone').setAttribute('opacity',s.outside_blocked?'.35':'.08');
$('zoneTxt').textContent=s.outside_fault?'OUTSIDE SENSOR FAULT':s.outside_blocked?'SWING ZONE BLOCKED':'SWING ZONE CLEAR';
$('carIn').style.opacity=s.car_present?1:0;
const chip=(id,bad,txt,idle)=>{$(id).textContent=txt;$(id).className='chip'+(bad?' bad':idle?' idle':'')};
chip('cBeam',s.beam_blocked,s.beam_fault?'Beam: fault':s.beam_blocked?'Beam: blocked':'Beam: clear');
chip('cOut',s.outside_blocked,s.outside_fault?'Outside: fault':s.outside_cm>0?'Outside: '+fmt(s.outside_cm,0)+' cm':'Outside: nothing');
chip('cCar',false,s.car_present?'Car parked':'No car',!s.car_present);
$('light').textContent=s.light_on?'ON':'OFF';$('light').className='state '+(s.light_on?'y':'');$('bulb').classList.toggle('on',s.light_on);
$('lightWhy').textContent=s.light_reason;['AUTO','ON','OFF'].forEach(m=>$('m'+m).classList.toggle('on',s.light_mode==m));
const ch=s.charge,charging=ch=='CHARGING';
const chName={NO_CAR:'No car',IDLE:'Ready',CHARGING:'Charging',FULL:'Full',REFUSED:'Refused'}[ch]||ch;
$('chg').textContent=chName;$('chg').className='state '+({CHARGING:'g',FULL:'c',REFUSED:'r',IDLE:'y'}[ch]||'');
$('chgWhy').textContent=s.charge_reason;
$('fill').style.width=s.battery+'%';$('fill').classList.toggle('chg',charging);$('pct').textContent=fmt(s.battery,0)+'%';
$('fill').style.background=ch=='FULL'?'linear-gradient(90deg,#0aa3c2,#22e4ff)':'';
$('hint').style.display=(ch=='IDLE'||ch=='NO_CAR'||ch=='REFUSED')?'':'none';
$('hintTxt').textContent=ch=='IDLE'?'Car parked. Tap the key tag to start charging.':ch=='REFUSED'?'That card is not allowed. Use the key tag.':'Park the car, then tap the key tag on the reader.';
$('est').style.display=s.measured?'none':'';
$('v').textContent=fmt(s.volts,1);$('ma').textContent=fmt(s.ma,0);$('w').textContent=fmt(s.watts,2);
$('wh').textContent=fmt(s.wh*1000,1);$('sess').textContent=s.session_s+' s';$('eta').textContent=charging?s.eta_s+' s':'\u2013';
if(prev){
if(prev.door!=door&&(door=='OPEN'||door=='CLOSED'))toast('Door '+door.toLowerCase(),'info');
if(!prev.beam_blocked&&s.beam_blocked&&door!='CLOSED'){banner('Doorway blocked','door will not close',1);buzz([60,40,60])}
if(!prev.outside_blocked&&s.outside_blocked){toast('Something in the swing zone','bad')}
if(prev.car_present!=s.car_present)toast(s.car_present?'Car detected':'Car left','info');
if(prev.light_on!=s.light_on)toast('Light '+(s.light_on?'on':'off'),'info');
if(prev.charge!='CHARGING'&&charging){banner('Charging','tag accepted');buzz(30)}
if(prev.charge=='CHARGING'&&ch=='FULL'){banner('Charge complete','100% \u00b7 '+fmt(s.wh*1000,1)+' mWh');buzz([80,50,80])}
if(prev.charge=='CHARGING'&&ch!='FULL'&&ch!='CHARGING')toast('Charging stopped: '+s.charge_reason,'info');
if(prev.charge!='REFUSED'&&ch=='REFUSED'){toast('Refused: '+s.charge_reason,'bad');buzz([40,60,40])}}
prev=s}
async function refresh(){if(!token){if(!$('lock').className)lock('');return}try{const s=await api('/api/status');
if(fails>1)toast('Connected again','info');fails=0;$('live').className='live';$('live').lastChild.textContent='LIVE';render(s)}
catch(e){if(e.message=='locked')return;if(++fails==2)toast('Lost the garage - retrying','bad');if(fails>1){$('live').className='live off';$('live').lastChild.textContent='OFFLINE'}}}
refresh();setInterval(refresh,500);
</script></body></html>)HTML";

static String jsonEscape(const char *s) {
  String out;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') out += '\\';
    out += *s;
  }
  return out;
}

static auth_t auth;

// Headers on every answer: never cache, never show inside another site's frame, no type guessing.
static void secureHeaders() {
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("X-Frame-Options", "DENY");
  server.sendHeader("X-Content-Type-Options", "nosniff");
  server.sendHeader("Referrer-Policy", "no-referrer");
}

static void sendJson(int code, const String &body) {
  secureHeaders();
  server.send(code, "application/json", body);
}

// Every protected endpoint starts with this: no valid token -> 401 and the page shows the PIN pad.
static bool authorized() {
  if (auth_check(&auth, server.header("X-Token").c_str(), millis())) return true;
  sendJson(401, "{\"ok\":false,\"msg\":\"Log in first\"}");
  return false;
}

static void handleLogin() {
  uint8_t rnd[16];
  esp_fill_random(rnd, sizeof rnd);  // hardware random number generator
  const auth_result_t r = auth_login(&auth, server.arg("pin").c_str(), WEB_PIN, rnd, millis());
  if (r == AUTH_OK) {
    Serial.println("[web] login OK");
    return sendJson(200, String("{\"ok\":true,\"token\":\"") + auth.token + "\"}");
  }
  if (r == AUTH_LOCKED) {
    const uint32_t s = auth_lock_left_s(&auth, millis());
    Serial.printf("[web] login refused: locked for %lu s\n", (unsigned long)s);
    return sendJson(200, "{\"ok\":false,\"msg\":\"Too many wrong PINs. Wait " + String(s) + " s\"}");
  }
  Serial.printf("[web] wrong PIN (%d of %d)\n", auth.fails, AUTH_MAX_FAILS);
  const int left = AUTH_MAX_FAILS - auth.fails;
  sendJson(200, left > 0 ? "{\"ok\":false,\"msg\":\"Wrong PIN, " + String(left) + " tries left\"}"
                         : String("{\"ok\":false,\"msg\":\"Too many wrong PINs. Locked 60 s\"}"));
}

static void handleLogout() {
  if (!authorized()) return;
  auth_logout(&auth);
  Serial.println("[web] logged out");
  sendJson(200, "{\"ok\":true}");
}

static void sendStatus() {
  if (!authorized()) return;
  const door_t &d = doorState();
  char buf[900];
  snprintf(buf, sizeof buf,
           "{\"door\":\"%s\",\"door_reason\":\"%s\",\"beam_blocked\":%s,\"beam_fault\":%s,"
           "\"outside_cm\":%.1f,\"outside_blocked\":%s,\"outside_fault\":%s,\"car_cm\":%.1f,\"car_present\":%s,"
           "\"light_mode\":\"%s\",\"light_on\":%s,\"light_reason\":\"%s\",\"charge\":\"%s\",\"charge_reason\":\"%s\","
           "\"battery\":%.1f,\"volts\":%.2f,\"ma\":%.0f,\"watts\":%.2f,\"wh\":%.5f,\"session_s\":%lu,\"eta_s\":%lu,"
           "\"measured\":%s}",
           door_state_name(d.state), door_reason_name(d.reason), doorBeamBlocked() ? "true" : "false",
           doorBeamFault() ? "true" : "false", doorOutsideCm(), doorOutsideBlocked() ? "true" : "false",
           doorOutsideFault() ? "true" : "false", carCm(), carPresent() ? "true" : "false", lightModeName(),
           lightIsOn() ? "true" : "false", jsonEscape(lightReason()).c_str(), chargeStateName(),
           jsonEscape(chargeReason()).c_str(), chargeBatteryPct(), chargeBusV(), chargeCurrentMa(), chargePowerW(),
           chargeEnergyWh(), (unsigned long)chargeSessionS(), (unsigned long)chargeEtaS(),
           "false");  // fixed 47 ohm load: values are worked out, not measured
  sendJson(200, buf);
}

static void reply(bool ok, const String &msg) {
  Serial.printf("[web] -> %s%s\n", ok ? "" : "REFUSED: ", msg.c_str());
  sendJson(200, "{\"ok\":" + String(ok ? "true" : "false") + ",\"msg\":\"" + jsonEscape(msg.c_str()) + "\"}");
}

// Door command, then say what really happened (moving, already there, or refused and why).
static void doorReply(door_event_t ev, door_state_t moving, door_state_t done, const char *verb) {
  doorCommand(ev);
  const door_t &d = doorState();
  if (d.state == moving) return reply(true, String("Door ") + verb);
  if (d.state == done) return reply(true, String("Door already ") + door_state_name(done));
  reply(false, String("Door can't move: ") + door_reason_name(d.reason));
}

static void handleCmd() {
  if (!authorized()) return;
  const String c = server.arg("do");
  Serial.printf("[web] %s\n", c.c_str());
  if (c == "open") return doorReply(EV_CMD_OPEN, DOOR_OPENING, DOOR_OPEN, "opening");
  if (c == "close") return doorReply(EV_CMD_CLOSE, DOOR_CLOSING, DOOR_CLOSED, "closing");
  if (c == "stop") {
    doorCommand(EV_CMD_STOP);
    return reply(true, "Door stopped");
  }
  if (c == "light_auto") return lightSetMode(LightMode::AUTO), reply(true, "Light on AUTO");
  if (c == "light_on") return lightSetMode(LightMode::ON), reply(true, "Light ON");
  if (c == "light_off") return lightSetMode(LightMode::OFF), reply(true, "Light OFF");
  if (c == "charge_stop") {
    const bool was = chargeStop("stopped from the web page");
    return reply(true, was ? "Charging stopped, battery reset" : "Battery reset");
  }
  sendJson(400, "{\"ok\":false,\"msg\":\"Unknown command\"}");
}

void webBegin() {
  auth_init(&auth);
  static const char *HEADERS[] = {"X-Token"};
  server.collectHeaders(HEADERS, 1);
  server.on("/", HTTP_GET, [] {
    secureHeaders();
    server.send_P(200, "text/html", PAGE);
  });
  server.on("/api/login", HTTP_POST, handleLogin);
  server.on("/api/logout", HTTP_POST, handleLogout);
  server.on("/api/status", HTTP_GET, sendStatus);
  server.on("/api/cmd", HTTP_POST, handleCmd);  // POST only: a link or a page preload can't move the door
  server.onNotFound([] { server.send(404, "text/plain", "not found"); });
  server.begin();
  Serial.println("[web] page ready on port 80");
}

void webLoop() { server.handleClient(); }
