// The web dashboard (one page, served from flash).
#pragma once
#include <Arduino.h>

static const char WEB_PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>E61 Timer</title>
<style>
:root{--bg:#121212;--card:#1e1e1e;--fg:#eee;--dim:#999;--acc:#2bb3ff;--g:#2c6;--o:#f90;--r:#f44}
*{box-sizing:border-box}body{margin:0;font-family:system-ui,sans-serif;background:var(--bg);color:var(--fg)}
header{display:flex;justify-content:space-between;align-items:center;padding:10px 14px;background:#000}
header b{font-size:18px}header span{color:var(--dim);font-size:13px}
nav{display:flex;overflow-x:auto;background:#000;border-bottom:1px solid #333}
nav button{flex:1;padding:10px 8px;background:none;border:0;color:var(--dim);font-size:14px;white-space:nowrap}
nav button.on{color:var(--fg);border-bottom:2px solid var(--acc)}
main{padding:12px;max-width:720px;margin:auto}.tab{display:none}.tab.on{display:block}
.card{background:var(--card);border-radius:10px;padding:14px;margin-bottom:12px}
.big{font-size:72px;font-weight:600;text-align:center;font-variant-numeric:tabular-nums}
.sub{color:var(--dim);text-align:center}.row{display:flex;justify-content:space-between;padding:5px 0}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(130px,1fr));gap:10px}
.stat{background:#262626;border-radius:8px;padding:10px;text-align:center}.stat b{display:block;font-size:22px}
.stat span{color:var(--dim);font-size:12px}
table{width:100%;border-collapse:collapse;font-size:14px}td,th{padding:6px 4px;border-bottom:1px solid #333;text-align:left}
label{display:block;margin:10px 0 4px;color:var(--dim);font-size:13px}
input,select{width:100%;padding:8px;border-radius:6px;border:1px solid #444;background:#111;color:var(--fg);font-size:15px}
button.b{padding:10px 14px;border-radius:8px;border:0;background:var(--acc);color:#000;font-weight:600;font-size:15px;margin:8px 6px 0 0}
button.w{background:#444;color:var(--fg)}canvas{width:100%;height:90px;background:#111;border-radius:6px}
.due{color:var(--o)}.ok{color:var(--g)}small{color:var(--dim)}h3{margin:4px 0 10px}
.two{display:grid;grid-template-columns:1fr 1fr;gap:8px}
</style></head><body>
<header><b>&#9749; E61 Timer</b><span id="clock"></span></header>
<nav id="nav"></nav>
<main>
<section class="tab" id="t-live">
 <div class="card"><div class="big" id="sec">0.0</div><div class="sub" id="state">idle</div>
 <canvas id="graph" width="600" height="90"></canvas>
 <div class="row"><small id="vib"></small><small id="recipe"></small></div></div>
 <div class="card"><div class="grid">
  <div class="stat"><b id="warm">-</b><span>warm-up</span></div>
  <div class="stat"><b id="today">-</b><span>shots today</span></div>
  <div class="stat"><b id="avg">-</b><span>avg time (last 10)</span></div>
  <div class="stat"><b id="sd">-</b><span>consistency</span></div>
  <div class="stat"><b id="score">-</b><span>avg score</span></div>
  <div class="stat"><b id="life">-</b><span>lifetime shots</span></div>
 </div></div>
 <div class="card"><h3>Bean &amp; grind</h3><small>Saved with every shot from now on.</small>
  <div class="two"><div><label>Bean</label><input id="bean" maxlength="23"></div>
  <div><label>Grind</label><input id="grind" maxlength="7"></div></div>
  <button class="b" onclick="saveBean()">Save</button></div>
</section>
<section class="tab" id="t-hist">
 <div class="card"><h3>Shot history</h3>
 <button class="b" onclick="location='/history.csv'">Download spreadsheet (CSV)</button>
 <button class="b w" onclick="clearHist()">Clear history</button>
 <table><thead><tr><th>When</th><th>Time</th><th>Score</th><th>Recipe</th><th>Bean / grind</th></tr></thead>
 <tbody id="hist"></tbody></table></div>
</section>
<section class="tab" id="t-recipes"><div id="presets"></div>
 <div class="card"><label>Active recipe</label><select id="preset"></select>
 <button class="b" onclick="saveRecipes()">Save recipes</button></div>
</section>
<section class="tab" id="t-set"><form id="setf" onsubmit="return false">
 <div class="card"><h3>Shot detection</h3>
  <label>Vibration threshold (live: <span id="live"></span>)</label><input name="vibThresh" type="number" step="0.01">
  <div class="two"><div><label>Start delay (ms)</label><input name="startDebounceMs" type="number" step="250"></div>
  <div><label>Stop delay (ms)</label><input name="stopDelayMs" type="number" step="250"></div></div>
  <div class="two"><div><label>Runs shorter than (s) are flushes</label><input name="flushUnderS" type="number"></div>
  <div><label>Flash screen from (s, 0 = off)</label><input name="alertS" type="number"></div></div>
  <div class="two"><div><label>50 Hz pump filter (experimental)</label><select name="pumpFilter"><option value="0">Off</option><option value="1">On</option></select></div>
  <div><label>Filter minimum share</label><input name="pumpRatioMin" type="number" step="0.05"></div></div>
  <div class="two"><div><label>Pump runs longer than (s) are boiler refills (0 = off)</label><input name="maxShotS" type="number" step="5"></div>
  <div><label>Learn shot vs refill from your corrections</label><select name="learnRefill"><option value="0">Off</option><option value="1">On</option></select></div></div>
  <label>Mains frequency</label><select name="pumpHz"><option value="50">50 Hz (NZ, AU, UK, EU)</option><option value="60">60 Hz (US)</option></select>
  <small>Tip: Auto-calibrate on the timer (Setup tab, "Auto-calibrate") sets the threshold for you.</small>
 </div>
 <div class="card"><h3>Screen</h3>
  <div class="two"><div><label>Theme</label><select name="theme"><option value="0">Classic</option><option value="1">Zones</option><option value="2">Digits</option><option value="3">Night</option><option value="4">Mono</option></select></div>
  <div><label>Rotation</label><select name="rotation"><option value="0">Normal</option><option value="1">Upside down</option></select></div></div>
  <div class="two"><div><label>Panel (fixes colours)</label><select name="panel"><option value="0">ILI9341 (one USB port)</option><option value="1">ST7789 (micro-USB + USB-C)</option><option value="2">ST7789 alt start-up</option></select></div>
  <div><label>Swap red/blue</label><select name="swapRB"><option value="0">No</option><option value="1">Yes</option></select></div></div>
  <div class="two"><div><label>Invert colours</label><select name="invert"><option value="0">No</option><option value="1">Yes</option></select></div>
  <div><label>Boot logo</label><select name="splash"><option value="0">Off</option><option value="1">On</option></select></div></div>
  <div class="two"><div><label>Brightness %</label><input name="brightness" type="number"></div>
  <div><label>Sleep after (min, 0 = never)</label><input name="sleepMin" type="number"></div></div>
  <div class="two"><div><label>Colour zones</label><select name="zoneStyle"><option value="0">Around the target</option><option value="1">Fixed (green / orange until, per recipe)</option></select></div>
  <div><label>Target window (s either side)</label><input name="zoneWindowS" type="number"></div></div>
  <div class="two"><div><label>Auto brightness (light sensor)</label><select name="autoBright"><option value="0">Off</option><option value="1">On</option><option value="2">On (reversed sensor)</option></select></div>
  <div><label>Beeps</label><select name="beep"><option value="0">Off</option><option value="1">Quiet</option><option value="2">Loud</option></select></div></div>
  <div class="two"><div><label>Status LED</label><select name="led"><option value="0">Off</option><option value="1">On</option></select></div>
  <div><label>LED brightness %</label><input name="ledBright" type="number"></div></div>
  <div class="two"><div><label>Night dim %</label><input name="nightDim" type="number"></div>
  <div><label>Night hours (from - to)</label><div class="two"><input name="nightFrom" type="number"><input name="nightTo" type="number"></div></div></div>
 </div>
 <div class="card"><h3>Machine</h3>
  <div class="two"><div><label>Warm-up time (min)</label><input name="warmupMin" type="number"></div>
  <div><label>Backflush every (shots)</label><input name="backflushEvery" type="number"></div></div>
  <div class="two"><div><label>Descale every (days)</label><input name="descaleDays" type="number"></div>
  <div><label>Group gasket every (days)</label><input name="gasketDays" type="number"></div></div>
 </div>
 <div class="card"><h3>Phone notifications (ntfy)</h3>
  <small>Install the free "ntfy" app, subscribe to a hard-to-guess topic name, and enter the same name here.</small>
  <label>ntfy topic</label><input name="ntfyTopic" maxlength="47" placeholder="e.g. peters-e61-7k3x">
  <div class="two"><div><label>"Machine ready"</label><select name="notifyReady"><option value="0">Off</option><option value="1">On</option></select></div>
  <div><label>"Shot done"</label><select name="notifyShot"><option value="0">Off</option><option value="1">On</option></select></div></div>
  <button class="b w" onclick="post('/api/notify-test',{}).then(()=>alert('Sent'))">Send test</button>
 </div>
 <div class="card"><h3>Clock &amp; security</h3>
  <label>Time zone (POSIX)</label><input name="tz" maxlength="47">
  <label>Web password for changes (user "admin"; "-" removes it)</label><input name="webPass" type="password" placeholder="(unchanged)">
 </div>
 <button class="b" onclick="saveSettings()">Save settings</button>
</form></section>
<section class="tab" id="t-svc"><div class="card"><h3>Service reminders</h3><div id="svc"></div></div></section>
<section class="tab" id="t-sys">
 <div class="card"><h3>Wi-Fi</h3><small>Join a different network. The timer restarts after saving.</small>
  <button class="b w" onclick="scan()">Scan</button><div id="nets"></div>
  <form method="post" action="/api/wifi"><label>Network</label><input name="ssid" id="ssid">
  <label>Password</label><input name="pass" type="password"><button class="b">Save &amp; restart</button></form></div>
 <div class="card"><h3>Firmware update</h3><small>Pick the <b>e61-shottimer-esp32-ota.bin</b> file from the release page.</small>
  <input type="file" id="fw" accept=".bin"><button class="b" onclick="upload()">Upload</button>
  <div id="upmsg"></div></div>
 <div class="card"><div class="row"><span>Firmware</span><span id="fwv"></span></div>
  <button class="b w" onclick="post('/api/restart',{})">Restart timer</button></div>
</section>
</main>
<script>
const $=id=>document.getElementById(id);
const tabs=[["live","Live"],["hist","History"],["recipes","Recipes"],["set","Settings"],["svc","Service"],["sys","System"]];
let cur="live",S={};
tabs.forEach(([k,n])=>{const b=document.createElement("button");b.textContent=n;b.onclick=()=>show(k);b.id="n-"+k;$("nav").appendChild(b)});
function show(k){cur=k;tabs.forEach(([t])=>{$("t-"+t).classList.toggle("on",t==k);$("n-"+t).classList.toggle("on",t==k)});
 if(k=="hist")loadHist();if(k=="set"||k=="recipes"||k=="live")loadSettings();}
function post(u,d){return fetch(u,{method:"POST",headers:{"Content-Type":"application/x-www-form-urlencoded"},body:new URLSearchParams(d)}).then(r=>{if(!r.ok)throw r;return r})}
function mmss(s){return Math.floor(s/60)+":"+String(s%60).padStart(2,"0")}
function zone(t,d){return t<d.green?"var(--g)":t<d.orange?"var(--o)":"var(--r)"}
function draw(tr,th){const c=$("graph"),x=c.getContext("2d");x.clearRect(0,0,c.width,c.height);
 x.strokeStyle="#555";x.setLineDash([4,4]);const ty=c.height-c.height/4;x.beginPath();x.moveTo(0,ty);x.lineTo(c.width,ty);x.stroke();x.setLineDash([]);
 if(!tr.length)return;x.strokeStyle="#2bb3ff";x.lineWidth=2;x.beginPath();
 tr.forEach((v,i)=>{const px=i*c.width/Math.max(tr.length-1,1),py=c.height-v*c.height/255;i?x.lineTo(px,py):x.moveTo(px,py)});x.stroke();}
let first=true;
async function poll(){try{const d=await (await fetch("/api/status")).json();
 if(first){first=false;if(d.ap){show("sys");scan()}}
 $("clock").textContent=d.time;$("fwv").textContent=d.fw;
 const t=d.state=="running"||d.state=="done"?d.elapsed:0;$("sec").textContent=t.toFixed(1);$("sec").style.color=d.state=="idle"?"var(--fg)":zone(t,d);
 let st=d.state;if(d.state=="done")st=d.flush?"flush":"done"+(d.last?" - score "+d.last.score:"");
 if(!d.sensor)st="no vibration sensor found";$("state").textContent=st;
 $("vib").textContent="vibration "+d.level.toFixed(2)+" / "+d.thresh.toFixed(2)+"  pump "+Math.round(d.ratio*100)+"%";
 $("live").textContent=d.level.toFixed(2);
 $("recipe").textContent=d.preset+" "+d.dose+"g > "+d.yield+"g, "+d.target+"s";
 $("warm").innerHTML=d.warmupLeft>0?'<span class="due">'+mmss(d.warmupLeft)+'</span>':'<span class="ok">READY</span>';
 $("today").textContent=d.today;$("avg").textContent=d.avg?d.avg+"s":"-";$("sd").textContent=d.avg?"\u00b1"+d.sd+"s":"-";
 $("score").textContent=d.avg?d.avgScore:"-";$("life").textContent=d.lifetime;
 draw(d.trace,d.thresh);
 const sv=$("svc");sv.textContent="";d.service.forEach((s,i)=>{const r=document.createElement("div");r.className="row";
  const a=document.createElement("span");a.textContent=s.name+": "+s.status;if(s.due)a.className="due";
  const b=document.createElement("button");b.className="b w";b.textContent="Done";b.onclick=()=>post("/api/service",{item:i});r.append(a,b);sv.appendChild(r)});
 }catch(e){$("state").textContent="offline"}}
async function loadHist(){const h=await (await fetch("/api/history")).json();const tb=$("hist");tb.textContent="";
 h.forEach(r=>{const tr=document.createElement("tr");[r.t||"-",r.s+"s"+(r.flush?" flush":""),r.flush?"":r.score,r.recipe,[r.bean,r.grind].filter(x=>x).join(" / ")].forEach(v=>{const td=document.createElement("td");td.textContent=v;tr.appendChild(td)});tb.appendChild(tr)})}
async function loadSettings(){S=await (await fetch("/api/settings")).json();
 const f=$("setf");for(const k in S){const e=f.elements[k];if(e&&e.type!="password")e.value=S[k]}
 $("bean").value=S.bean;$("grind").value=S.grind;
 const ps=$("presets");ps.textContent="";const sel=$("preset");sel.textContent="";
 for(let i=0;i<4;i++){const c=document.createElement("div");c.className="card";
  c.innerHTML='<h3>Recipe '+(i+1)+'</h3><label>Name</label><input data-k="p'+i+'Name" maxlength="11"><div class="two"><div><label>Dose (g)</label><input data-k="p'+i+'Dose" type="number" step="0.1"></div><div><label>Yield (g)</label><input data-k="p'+i+'Yield" type="number" step="0.1"></div></div><div class="two"><div><label>Target time (s)</label><input data-k="p'+i+'Target" type="number"></div><div><label>Green until / orange until (s)</label><div class="two"><input data-k="p'+i+'Green" type="number"><input data-k="p'+i+'Orange" type="number"></div></div></div>';
  ps.appendChild(c);const o=document.createElement("option");o.value=i;o.textContent=S["p"+i+"Name"];sel.appendChild(o)}
 ps.querySelectorAll("input").forEach(e=>e.value=S[e.dataset.k]);sel.value=S.preset}
function saveSettings(){const d={};new FormData($("setf")).forEach((v,k)=>d[k]=v);post("/api/settings",d).then(()=>alert("Saved")).catch(()=>alert("Not saved (password?)"))}
function saveRecipes(){const d={preset:$("preset").value};$("presets").querySelectorAll("input").forEach(e=>d[e.dataset.k]=e.value);post("/api/settings",d).then(()=>{alert("Saved");loadSettings()})}
function saveBean(){post("/api/settings",{bean:$("bean").value,grind:$("grind").value}).then(()=>alert("Saved"))}
function clearHist(){if(confirm("Delete all shot history?"))post("/api/history/clear",{}).then(loadHist)}
async function scan(){$("nets").textContent="Scanning...";const n=await (await fetch("/api/scan")).json();$("nets").textContent="";
 n.forEach(w=>{const b=document.createElement("button");b.className="b w";b.textContent=w.ssid+" ("+w.rssi+")";b.onclick=()=>$("ssid").value=w.ssid;$("nets").appendChild(b)})}
function upload(){const f=$("fw").files[0];if(!f)return;const fd=new FormData();fd.append("update",f,f.name);
 const x=new XMLHttpRequest();x.open("POST","/update");x.upload.onprogress=e=>$("upmsg").textContent="Uploading "+Math.round(e.loaded*100/e.total)+"%";
 x.onload=()=>$("upmsg").textContent=x.status==200?"Done, the timer restarts. Reload this page in 20 s.":"Failed: "+x.responseText;x.send(fd)}
show("live");poll();setInterval(()=>{if(cur=="live"||cur=="svc"||cur=="set")poll()},1000);
</script></body></html>)HTML";
