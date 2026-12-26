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
.lk{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:10px;margin:10px 0}
.lk>div{background:#262626;border-radius:8px;overflow:hidden;border:2px solid transparent}.lk>.use{border-color:var(--acc)}
.lk img{display:block;width:100%;aspect-ratio:4/3;background:#000}.lk .t{padding:8px}.lk label{color:var(--fg);font-size:14px;margin:0 0 4px}
.lk input{width:18px;height:18px;vertical-align:middle;margin:0 6px 0 0}.lk button.b{padding:7px 10px;font-size:13px;margin:6px 6px 0 0}
#lkmsg{min-height:20px;margin:8px 0}summary{padding:8px 0;color:var(--dim)}
.two{display:grid;grid-template-columns:1fr 1fr;gap:8px}
</style></head><body>
<header><b>&#9749; E61 Timer</b><span id="clock"></span></header>
<nav id="nav"></nav>
<main>
<section class="tab" id="t-live">
 <div class="card"><div class="big" id="sec">0.0</div><div class="sub" id="state">idle</div>
 <canvas id="graph" width="600" height="90"></canvas>
 <div class="row"><small id="vib"></small><small id="recipe"></small></div>
 <div class="row"><small id="mach"></small><small id="bagl"></small></div>
 <div id="drift" class="due" style="display:none">Pump vibration has changed from normal for 3 shots: check the sensor is still firm, or re-calibrate.</div></div>
 <div class="card"><div class="grid">
  <div class="stat"><b id="warm">-</b><span>warm-up</span></div>
  <div class="stat"><b id="today">-</b><span>shots today</span></div>
  <div class="stat"><b id="avg">-</b><span>avg time (last 10)</span></div>
  <div class="stat"><b id="sd">-</b><span>consistency</span></div>
  <div class="stat"><b id="score">-</b><span>avg score</span></div>
  <div class="stat"><b id="life">-</b><span>lifetime shots</span></div>
 </div></div>
 <div class="card"><h3>Grind setting</h3><small>Saved with every shot from now on. Beans are on the Beans tab.</small>
  <div class="two"><div><label>Bean (when no bag is picked)</label><input id="bean" maxlength="23"></div>
  <div><label>Grind</label><input id="grind" maxlength="7"></div></div>
  <button class="b" onclick="saveBean()">Save</button></div>
</section>
<section class="tab" id="t-looks">
 <div class="card"><h3>On this timer</h3><small id="lkroom"></small>
  <p id="lkmsg" role="status"></p><div class="lk" id="lks"></div>
  <button class="b w" id="lkcard" onclick="lkAct('card',0,'Card found')">I've put a card in</button></div>
 <div class="card"><h3>Library</h3><div id="lib"></div>
  <details id="libset"><summary>Library code</summary><label>Your code</label><input id="lcode" maxlength="19" autocapitalize="characters" placeholder="ABCD-EFGH-JKMN">
  <label>Library address</label><input id="lurl" maxlength="79" placeholder="https://...">
  <button class="b" onclick="libSave()">Save</button></details></div>
 <div class="card"><h3>Add from a file</h3><small>A look file ends in .e61look. You can pick several.</small>
  <input type="file" id="lkf" multiple accept=".e61look" onchange="lkFiles()"></div>
</section>
<section class="tab" id="t-hist">
 <div class="card"><h3>Shot history</h3>
 <button class="b" onclick="location='/history.csv'">Download spreadsheet (CSV)</button>
 <button class="b w" onclick="location='/sd-shots.csv'">microSD log</button>
 <button class="b w" onclick="clearHist()">Clear history</button>
 <small>Tap a shot to see its graph, rate it and add the weight.</small>
 <table><thead><tr><th>When</th><th>Time</th><th>Score</th><th>Taste</th><th>Out</th><th>Bean / grind</th></tr></thead>
 <tbody id="hist"></tbody></table></div>
 <div class="card" id="shot" style="display:none"><h3 id="shotT"></h3><canvas id="sg" width="600" height="140" style="height:140px"></canvas>
  <small id="shotInfo"></small>
  <div class="two"><div><label>Taste</label><select id="sTaste"><option value="0">Not rated</option><option value="1">Sour</option><option value="2">Balanced</option><option value="3">Bitter</option></select></div>
  <div><label>Weight in the cup (g)</label><input id="sYield" type="number" step="0.1"></div></div>
  <button class="b" onclick="saveShot()">Save</button><button class="b w" onclick="flipShot()" id="sFlip"></button>
  <button class="b w" onclick="delShot()">Delete</button><button class="b w" id="sCsv">Graph as CSV</button></div>
</section>
<section class="tab" id="t-recipes"><div id="presets"></div>
 <div class="card"><label>Active recipe</label><select id="preset"></select>
 <button class="b" onclick="saveRecipes()">Save recipes</button></div>
</section>
<section class="tab" id="t-beans"><div class="card"><h3>Beans</h3>
 <small>Up to 6 bags. The active bag goes with every shot (with days off roast) and its dose is counted.</small>
 <label>Bag in the grinder now</label><select id="activeBag"></select></div><div id="bags"></div>
 <button class="b" onclick="saveBags()">Save beans</button></section>
<section class="tab" id="t-set"><form id="setf" onsubmit="return false">
 <div class="card"><h3>Machine</h3><small>One timer per machine. Each machine keeps its own calibration; pick which one this timer sits on.</small>
  <label>This timer is on</label><select name="profile"><option value="0" id="m0o">Rocket</option><option value="1" id="m1o">VBM</option></select>
  <div class="two"><div><label>Machine 1 name</label><input name="m0Name" maxlength="11"></div><div><label>Machine 2 name</label><input name="m1Name" maxlength="11"></div></div>
  <small>The name sets the hotspot name and the address (e.g. http://e61-rocket.local). Restart after changing it.</small></div>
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
  <div class="two"><div><label>Stop below (% of the threshold)</label><input name="stopPct" type="number" step="5"></div>
  <div><label>Warn when the pump vibration drifts</label><select name="driftWarn"><option value="0">Off</option><option value="1">On</option></select></div></div>
  <label>Mains frequency</label><select name="pumpHz"><option value="50">50 Hz (NZ, AU, UK, EU)</option><option value="60">60 Hz (US)</option></select>
  <small>Tip: Auto-calibrate on the timer (Setup tab, "Auto-calibrate") sets the threshold for you.</small>
 </div>
 <div class="card"><h3>Screen</h3>
  <div class="two"><div><label>Theme</label><select name="theme"></select></div>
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
 <div class="card"><h3>Shot screen</h3>
  <div class="two"><div><label>Huge digits (read from across the room)</label><select name="digitSize"><option value="0">Off</option><option value="1">On</option></select></div>
  <div><label>Count down to the target</label><select name="countdown"><option value="0">Off</option><option value="1">On</option></select></div></div>
  <div class="two"><div><label>Beep before the target (s, 0 = off)</label><input name="preBeepS" type="number"></div>
  <div><label>Keep result (s, 0 = until next shot or tap)</label><input name="resultHoldS" type="number" step="5"></div></div>
  <div class="two"><div><label>Cooling flush (s)</label><input name="coolFlushS" type="number"></div>
  <div><label>Setup on the timer shows</label><select name="setupAdvanced"><option value="0">Basic</option><option value="1">All (advanced)</option></select></div></div>
 </div>
 <div class="card"><h3>Shot face and screens</h3>
  <div class="two"><div><label>Shot face</label><select name="shotFace"><option value="0">Ring</option><option value="1">E61 gauge</option><option value="2">Minimal (seconds only)</option></select></div>
  <div><label>Flash the screen at the target</label><select name="targetFlash"><option value="0">Off</option><option value="1">On</option></select></div></div>
  <div class="two"><div><label>Last shot's time while brewing</label><select name="showLast"><option value="0">Off</option><option value="1">On</option></select></div>
  <div><label>Best shot's graph behind the live one</label><select name="showBest"><option value="0">Off</option><option value="1">On</option></select></div></div>
  <div class="two"><div><label>High contrast, large text</label><select name="bigText"><option value="0">Off</option><option value="1">On</option></select></div>
  <div><label>Screen lock for wiping (s)</label><input name="wipeLockS" type="number"></div></div>
  <div class="two"><div><label>Idle screen</label><select name="idleMode"><option value="0">Off</option><option value="1">Clock</option><option value="2">Logo</option></select></div>
  <div><label>Idle after (min)</label><input name="idleMin" type="number"></div></div>
  <label>Home screen shows</label>
  <div class="two"><div><label>Clock</label><select name="homeClock"><option value="0">Off</option><option value="1">On</option></select></div><div><label>Last shot</label><select name="homeLast"><option value="0">Off</option><option value="1">On</option></select></div></div>
  <div class="two"><div><label>Beans</label><select name="homeBeans"><option value="0">Off</option><option value="1">On</option></select></div><div><label>Start / Cool buttons</label><select name="homeButtons"><option value="0">Off</option><option value="1">On</option></select></div></div>
  <div class="two"><div><label>Status line</label><select name="homeStatus"><option value="0">Off</option><option value="1">On</option></select></div><div></div></div>
 </div>
 <div class="card"><h3>Service</h3>
  <div class="two"><div><label>Warm-up time (min)</label><input name="warmupMin" type="number"></div>
  <div><label>Backflush every (shots)</label><input name="backflushEvery" type="number"></div></div>
  <div class="two"><div><label>Descale every (days)</label><input name="descaleDays" type="number"></div>
  <div><label>Group gasket every (days)</label><input name="gasketDays" type="number"></div></div>
  <label>Backflush guide: cycles / seconds on / seconds off</label>
  <div class="two"><input name="bfCycles" type="number"><div class="two"><input name="bfOnS" type="number"><input name="bfOffS" type="number"></div></div>
 </div>
 <div class="card"><h3>Home Assistant (MQTT)</h3>
  <small>Needs the MQTT integration in Home Assistant (e.g. the Mosquitto add-on). The timer appears by itself as a device.</small>
  <div class="two"><div><label>MQTT</label><select name="mqttOn"><option value="0">Off</option><option value="1">On</option></select></div>
  <div><label>Status</label><div id="mqst" style="padding:8px 0"></div></div></div>
  <div class="two"><div><label>Broker address (e.g. 192.168.1.20)</label><input name="mqttHost" maxlength="39"></div>
  <div><label>Port</label><input name="mqttPort" type="number"></div></div>
  <div class="two"><div><label>User</label><input name="mqttUser" maxlength="23"></div>
  <div><label>Password ("-" removes it)</label><input name="mqttPass" type="password" placeholder="(unchanged)"></div></div>
 </div>
 <div class="card"><h3>Storage</h3>
  <div class="row"><span>Timer</span><span id="flinfo"></span></div><div class="row"><span>microSD</span><span id="sdinfo"></span></div>
  <label>Write log and graphs to the microSD card</label><select name="sdLog"><option value="0">Off</option><option value="1">On</option></select></div>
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
  <label>Setup hotspot password (8 or more characters; shown on the timer's Wi-Fi tab)</label><input name="apPass" type="password" placeholder="(unchanged)" minlength="8" maxlength="15">
 </div>
 <button class="b" onclick="saveSettings()">Save settings</button>
</form></section>
<section class="tab" id="t-svc"><div class="card"><h3>Service reminders</h3><div id="svc"></div></div></section>
<section class="tab" id="t-sys">
 <div class="card"><h3>Wi-Fi</h3><small>Join a different network. The timer restarts after saving.</small>
  <button class="b w" onclick="scan()">Scan</button><div id="nets"></div>
  <form method="post" action="/api/wifi"><label>Network</label><input name="ssid" id="ssid">
  <label>Password</label><input name="pass" type="password"><button class="b">Save &amp; restart</button></form></div>
 <div class="card"><h3>Firmware update</h3><small>Pick the <b>e61-shottimer-cyd-ota.bin</b> file from the release page.</small>
  <input type="file" id="fw" accept=".bin"><button class="b" onclick="upload()">Upload</button>
  <div id="upmsg"></div></div>
 <div class="card"><h3>Backup</h3><small>Settings, both machine calibrations, recipes, beans, counters and the shot log in one file. Restore it after a factory reset, or onto the second timer (then pick its machine).</small>
  <button class="b" onclick="location='/api/backup'">Download backup</button>
  <label>Restore from a backup file</label><input type="file" id="bk" accept=".json">
  <label><input type="checkbox" id="bkSet" style="width:auto"> settings only (keep this timer's shot log)</label>
  <button class="b w" onclick="restore()">Restore</button><div id="bkmsg"></div></div>
 <div class="card"><h3>Extra themes</h3><small>Add up to 40 screen looks without updating the firmware. Upload a themes file (.json), then pick a look in Setup &gt; Theme. Uploading replaces the extra themes; the built-in ones stay.</small>
  <input type="file" id="thf" accept=".json"><button class="b" onclick="upThemes()">Upload themes</button>
  <button class="b" onclick="location='/api/themes'">Download current file</button><div id="thmsg"></div></div>
 <div class="card"><div class="row"><span>Firmware</span><span id="fwv"></span></div>
  <button class="b w" onclick="post('/api/restart',{})">Restart timer</button></div>
</section>
</main>
<script>
const $=id=>document.getElementById(id);
const tabs=[["live","Live"],["looks","Themes"],["hist","History"],["recipes","Recipes"],["beans","Beans"],["set","Settings"],["svc","Service"],["sys","System"]];
let cur="live",S={};
tabs.forEach(([k,n])=>{const b=document.createElement("button");b.textContent=n;b.onclick=()=>show(k);b.id="n-"+k;$("nav").appendChild(b)});
function show(k){cur=k;tabs.forEach(([t])=>{$("t-"+t).classList.toggle("on",t==k);$("n-"+t).classList.toggle("on",t==k)});
 if(k=="hist")loadHist();if(k=="set"||k=="recipes"||k=="live"||k=="beans")loadSettings();if(k=="looks")loadLooks();}
function post(u,d){return fetch(u,{method:"POST",headers:{"Content-Type":"application/x-www-form-urlencoded"},body:new URLSearchParams(d)}).then(r=>{if(!r.ok)throw r;return r})}
function mmss(s){return Math.floor(s/60)+":"+String(s%60).padStart(2,"0")}
function zone(t,d){if(d.zoneStyle==1)return t<d.green?"var(--g)":t<d.orange?"var(--o)":"var(--r)";
 const w=d.zoneWindow;return t<d.target-w?"var(--g)":t<=d.target+w?"var(--o)":"var(--r)"}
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
 $("mach").textContent=d.machine+(d.drip>0?"  first drip "+d.drip+"s":"");$("bagl").textContent=d.bag?d.bag+(d.roastDays>=0?", "+d.roastDays+" days off roast":""):"";
 $("drift").style.display=d.drift?"block":"none";$("mqst").textContent=d.mqtt;$("sdinfo").textContent=d.card;$("flinfo").textContent=d.flash;
 $("recipe").textContent=d.preset+" "+d.dose+"g > "+d.yield+"g, "+d.target+"s";
 $("warm").innerHTML=d.warmupLeft>0?'<span class="due">'+mmss(d.warmupLeft)+'</span>':'<span class="ok">READY</span>';
 $("today").textContent=d.today;$("avg").textContent=d.avg?d.avg+"s":"-";$("sd").textContent=d.avg?"\u00b1"+d.sd+"s":"-";
 $("score").textContent=d.avg?d.avgScore:"-";$("life").textContent=d.lifetime;
 draw(d.trace,d.thresh);
 const sv=$("svc");sv.textContent="";d.service.forEach((s,i)=>{const r=document.createElement("div");r.className="row";
  const a=document.createElement("span");a.textContent=s.name+": "+s.status;if(s.due)a.className="due";
  const b=document.createElement("button");b.className="b w";b.textContent="Done";b.onclick=()=>post("/api/service",{item:i});r.append(a,b);sv.appendChild(r)});
 }catch(e){$("state").textContent="offline"}}
const el=(t,p,...k)=>{const e=Object.assign(document.createElement(t),p||{});e.append(...k);return e},lkSay=t=>$("lkmsg").textContent=t;
const lkBtn=(t,f,w)=>el("button",{className:"b"+(w?" w":""),textContent:t,onclick:f});
let LK={items:[]},LIB=null,libPics={};
async function loadLooks(){try{LK=await(await fetch("/api/looks")).json()}catch(e){lkSay("The timer didn't answer. Try again.");return}
 $("lkroom").textContent=LK.room+". Ticked looks can be picked on the timer, in Setup > Look.";$("lkcard").style.display=LK.card?"none":"";
 const g=$("lks");g.textContent="";
 g.append(el("div",{className:LK.active?"":"use"},el("div",{className:"t"},el("b",{textContent:"Built-in shot face"}),el("br"),LK.active?lkBtn("Use this",()=>lkAct("use",0,"Using the built-in shot face")):el("small",{textContent:"In use now"}))));
 LK.items.forEach(k=>{const u=k.num==LK.active&&k.on,c=el("input",{type:"checkbox",checked:k.on,onchange:()=>lkAct(c.checked?"on":"off",k.num,k.name+(c.checked?" ticked":" unticked"))});
  g.append(el("div",{className:u?"use":""},el("img",{alt:"",loading:"lazy",src:"/api/looks/pic?num="+k.num+"&s="+k.size}),el("div",{className:"t"},el("label",{},c,k.name),
   u?el("small",{textContent:LK.problem?LK.problem+". The built-in shot face is shown instead. ":"In use now "}):lkBtn("Use this",()=>lkAct("use",k.num,"Using "+k.name)),lkBtn("Delete",()=>{if(confirm("Delete "+k.name+" from this timer?"))lkAct("delete",k.num,k.name+" deleted")},1))))});
 loadLib()}
async function lkAct(a,n,ok){lkSay("...");try{const r=await fetch("/api/looks",{method:"POST",body:new URLSearchParams({act:a,num:n})});lkSay(r.ok?ok:await r.text())}catch(e){lkSay("The timer didn't answer. Try again.")}await loadLooks()}
async function lkSend(b,name){const fd=new FormData();fd.append("look",b,"look.e61look");
 const r=await fetch("/api/looks/upload",{method:"POST",body:fd}).catch(()=>null);if(!r)throw Error("The timer didn't answer. Try again.");if(!r.ok)throw Error(await r.text());return name+" added"}
async function lkFiles(){const o=[];for(const f of $("lkf").files){lkSay("Adding "+f.name+"...");try{o.push(await lkSend(f,f.name))}catch(e){o.push(f.name+": "+e.message)}}$("lkf").value="";await loadLooks();lkSay(o.join(". "))}
async function libGet(p){let r;try{r=await fetch(LIB.url+"/api/looks"+p,{headers:{Authorization:"Bearer "+LIB.code}})}catch(e){throw Error("The library can't be reached. This phone or computer needs internet, not just the timer's hotspot.")}
 if(!r.ok)throw Error((await r.json().catch(()=>({}))).error||"The library had a problem.");return r}
async function loadLib(){const g=$("lib");if(!LIB){try{LIB=await(await fetch("/api/looks/lib")).json()}catch(e){return}$("lcode").value=LIB.code;$("lurl").value=LIB.url}
 if(!LIB.url||!LIB.code){g.textContent="Enter your library code to see the looks you can add.";$("libset").open=true;return}
 let l;try{l=(await(await libGet("")).json()).looks}catch(e){g.textContent=e.message;return}
 const box=el("div",{className:"lk"});g.textContent=l.length?"":"The library is empty.";g.append(box);
 l.forEach(k=>{const h=LK.items.find(x=>x.num==k.num),im=el("img",{alt:""}),key=k.num+"-"+k.crc;
  (libPics[key]=libPics[key]||libGet("/"+k.num+"/pic").then(r=>r.blob()).then(b=>URL.createObjectURL(b))).then(u=>im.src=u).catch(()=>delete libPics[key]);
  box.append(el("div",{},im,el("div",{className:"t"},k.name,el("br"),el("small",{textContent:Math.ceil(k.size/1024)+" KB"}),el("br"),
   lkBtn(h?"Add again":"Add",async e=>{e.target.disabled=true;lkSay("Adding "+k.name+"...");let m;try{m=await lkSend(await(await libGet("/"+k.num)).blob(),k.name)}catch(x){m=k.name+": "+x.message}await loadLooks();lkSay(m)},h))))})}
async function libSave(){const u=$("lurl").value.trim().replace(/\/(admin)?\/*$/,"");if(u&&!/^https:\/\//.test(u)){lkSay("The library address starts with https://");return}
 try{await post("/api/looks/lib",{url:u,code:$("lcode").value.trim()});LIB=null;$("libset").open=false;lkSay("Saved");loadLib()}catch(e){lkSay("Not saved (password?)")}}
let H=[],SI=-1;const TN=["","sour","balanced","bitter"];
async function loadHist(){H=await (await fetch("/api/history")).json();const tb=$("hist");tb.textContent="";
 H.forEach((r,i)=>{const tr=document.createElement("tr");tr.style.cursor="pointer";tr.onclick=()=>openShot(i);
 [r.t||"-",r.s+"s"+(r.flush?(r.refill?" refill":" flush"):"")+(r.manual?" (manual)":""),r.flush?"":r.score,TN[r.taste]||"",r.yield?r.yield+"g":"",[r.bean,r.grind].filter(x=>x).join(" / ")].forEach(v=>{const td=document.createElement("td");td.textContent=v;tr.appendChild(td)});tb.appendChild(tr)})}
async function openShot(i){SI=i;const r=H[i];$("shot").style.display="block";$("shotT").textContent=(r.t||"")+"  "+r.s+" s"+(r.flush?" (flush)":"  score "+r.score);
 $("shotInfo").textContent=[r.machine,r.recipe,r.dose+" g in",r.yield?r.yield+" g out, 1:"+(r.yield/r.dose).toFixed(2):"",r.drip?"pre-infusion "+r.drip+" s, extraction "+(r.s-r.drip).toFixed(1)+" s":"",r.bean,r.roast>=0?r.roast+" days off roast":"",r.grind?"grind "+r.grind:""].filter(x=>x).join(" · ");
 $("sTaste").value=r.taste;$("sYield").value=r.yield||"";$("sFlip").textContent=r.flush?"Make it a shot":"Make it a flush";
 $("sCsv").onclick=()=>location="/api/trace?id="+r.rec;
 const c=$("sg"),x=c.getContext("2d");x.clearRect(0,0,c.width,c.height);$("shot").scrollIntoView();
 if(!r.rec){x.fillStyle="#999";x.fillText("no graph saved",10,20);return}
 const t=await fetch("/api/trace?id="+r.rec);if(!t.ok){x.fillStyle="#999";x.fillText("graph no longer kept",10,20);return}
 const v=(await t.text()).trim().split("\n").slice(1).map(l=>+l.split(",")[1]);const top=Math.max(...v,0.1)*1.1;
 const X=i=>i*c.width/Math.max(v.length-1,1),Y=a=>c.height-a*c.height/top;
 if(r.target){x.strokeStyle="#f90";x.beginPath();x.moveTo(X(r.target*10),0);x.lineTo(X(r.target*10),c.height);x.stroke()}
 if(r.drip){x.strokeStyle="#2c6";x.beginPath();x.moveTo(X(r.drip*10),0);x.lineTo(X(r.drip*10),c.height);x.stroke()}
 x.strokeStyle="#2bb3ff";x.lineWidth=2;x.beginPath();v.forEach((a,i)=>i?x.lineTo(X(i),Y(a)):x.moveTo(X(i),Y(a)));x.stroke();x.lineWidth=1}
function saveShot(){post("/api/shot",{i:SI,taste:$("sTaste").value,yield:$("sYield").value||0}).then(loadHist).catch(()=>alert("Not saved (password?)"))}
function flipShot(){post("/api/shot",{i:SI,flush:H[SI].flush?0:1}).then(()=>{$("shot").style.display="none";loadHist()})}
function delShot(){if(confirm("Delete this shot?"))post("/api/shot",{i:SI,delete:1}).then(()=>{$("shot").style.display="none";loadHist()})}
function upThemes(){const f=$("thf").files[0];if(!f)return;f.text().then(t=>fetch("/api/themes",{method:"POST",headers:{"Content-Type":"application/json"},body:t})).then(async r=>{$("thmsg").textContent=await r.text();loadSettings()}).catch(()=>$("thmsg").textContent="Failed")}
function restore(){const f=$("bk").files[0];if(!f)return;if(!confirm("Replace this timer's settings"+($("bkSet").checked?"":" and shot log")+" with the backup?"))return;
 f.text().then(t=>fetch("/api/restore"+($("bkSet").checked?"?settingsOnly=1":""),{method:"POST",headers:{"Content-Type":"application/json"},body:t}))
 .then(async r=>$("bkmsg").textContent=await r.text()).catch(()=>$("bkmsg").textContent="Failed")}
function bagCard(i){return '<div class="card"><h3>Bag '+(i+1)+'</h3><div class="two"><div><label>Bean</label><input data-b="b'+i+'Name" maxlength="23"></div><div><label>Roaster</label><input data-b="b'+i+'Roaster" maxlength="15"></div></div><div class="two"><div><label>Roast date</label><input data-b="b'+i+'Roast" type="date"></div><div><label>Bag size (g) / used so far (g)</label><div class="two"><input data-b="b'+i+'Size" type="number"><input data-b="b'+i+'Used" type="number"></div></div></div><small id="left'+i+'"></small></div>'}
function fillBags(){const bs=$("bags");if(!bs.childElementCount){let h="";for(let i=0;i<6;i++)h+=bagCard(i);bs.innerHTML=h}
 bs.querySelectorAll("input").forEach(e=>e.value=S[e.dataset.b]);const a=$("activeBag");a.textContent="";
 const o=document.createElement("option");o.value=-1;o.textContent="None";a.appendChild(o);
 for(let i=0;i<6;i++){const n=S["b"+i+"Name"];if(S["b"+i+"Size"])$("left"+i).textContent="about "+Math.max(0,Math.round((S["b"+i+"Size"]-S["b"+i+"Used"])/(S.p0Dose||18)))+" shots left";
  if(!n)continue;const p=document.createElement("option");p.value=i;p.textContent=n;a.appendChild(p)}a.value=S.activeBag}
function saveBags(){const d={activeBag:$("activeBag").value};$("bags").querySelectorAll("input").forEach(e=>d[e.dataset.b]=e.value);post("/api/settings",d).then(()=>{alert("Saved");loadSettings()}).catch(()=>alert("Not saved (password?)"))}
async function loadSettings(){S=await (await fetch("/api/settings")).json();
 const th=document.querySelector('select[name=theme]');th.textContent="";(S.themes||[]).forEach((n,i)=>{const o=document.createElement("option");o.value=i;o.textContent=n;th.appendChild(o)});
 const f=$("setf");for(const k in S){const e=f.elements[k];if(e&&e.type!="password")e.value=S[k]}
 $("bean").value=S.bean;$("grind").value=S.grind;
 const ps=$("presets");ps.textContent="";const sel=$("preset");sel.textContent="";
 for(let i=0;i<4;i++){const c=document.createElement("div");c.className="card";
  c.innerHTML='<h3>Recipe '+(i+1)+'</h3><label>Name</label><input data-k="p'+i+'Name" maxlength="11"><div class="two"><div><label>Dose (g)</label><input data-k="p'+i+'Dose" type="number" step="0.1"></div><div><label>Yield (g)</label><input data-k="p'+i+'Yield" type="number" step="0.1"></div></div><div class="two"><div><label>Target time (s)</label><input data-k="p'+i+'Target" type="number"></div><div><label>Green until / orange until (s)</label><div class="two"><input data-k="p'+i+'Green" type="number"><input data-k="p'+i+'Orange" type="number"></div></div></div>';
  ps.appendChild(c);const o=document.createElement("option");o.value=i;o.textContent=S["p"+i+"Name"];sel.appendChild(o)}
 ps.querySelectorAll("input").forEach(e=>e.value=S[e.dataset.k]);sel.value=S.preset;
 $("m0o").textContent=S.m0Name;$("m1o").textContent=S.m1Name;fillBags()}
function saveSettings(){const d={};new FormData($("setf")).forEach((v,k)=>{if((k=="apPass"||k=="mqttPass"||k=="webPass")&&!v)return;d[k]=v});post("/api/settings",d).then(()=>alert("Saved")).catch(()=>alert("Not saved (password?)"))}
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
