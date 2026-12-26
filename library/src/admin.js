export default `<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>E61 looks library</title><style>
:root{--bg:#121212;--card:#1e1e1e;--fg:#eee;--dim:#a5a5a5;--acc:#2bb3ff}
*{box-sizing:border-box}body{margin:0;font:16px system-ui,sans-serif;background:var(--bg);color:var(--fg)}
main{max-width:900px;margin:auto;padding:16px}h1{font-size:22px}h2{font-size:18px;margin:0 0 6px}
.card{background:var(--card);border-radius:10px;padding:16px;margin-bottom:16px}p{color:var(--dim);margin:4px 0 12px}
button,.pick{display:inline-block;padding:10px 14px;border-radius:8px;border:0;background:var(--acc);color:#000;font:600 15px system-ui;cursor:pointer}
button.w{background:#444;color:var(--fg)}input[type=text],input[type=password]{padding:10px;border-radius:8px;border:1px solid #555;background:#111;color:var(--fg);font-size:16px;width:260px;max-width:100%}
input[type=file]{position:absolute;opacity:0;width:1px}input[type=file]:focus+.pick{outline:2px solid #fff}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(190px,1fr));gap:12px;margin-top:12px}
.look{background:#262626;border-radius:8px;overflow:hidden}.look img{width:100%;aspect-ratio:4/3;display:block;background:#000}
.look div{padding:8px 10px}.look.off img{opacity:.35}.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center;margin-top:8px}
.code{border-top:1px solid #333;padding:10px 0}.code b{font:600 17px ui-monospace,monospace;user-select:all}
.code.off b{text-decoration:line-through;color:var(--dim)}small{color:var(--dim)}#msg{min-height:24px;white-space:pre-line}
</style></head><body><main><h1>E61 looks library</h1><div id="msg" role="status"></div>
<form class="card" id="login"><h2>Sign in</h2><label for="pw">Admin password</label><div class="row"><input type="password" id="pw" autocomplete="current-password"><button>Sign in</button></div></form>
<div id="in" hidden>
<div class="card"><h2>Looks</h2><p>Hidden looks stay here, but customers don't see them.</p>
<input type="file" id="files" multiple accept=".e61look"><label class="pick" for="files">Add look files</label><div class="grid" id="looks"></div></div>
<div class="card"><h2>Customer codes</h2><p>Give each customer their own code. They type it in once, on their timer's Themes page. Switching a code off stops new downloads; looks already on the timer stay there.</p>
<form class="row" id="add"><input type="text" id="label" maxlength="60" placeholder="Customer name" aria-label="Customer name"><button>Make a code</button></form><div id="codes"></div></div>
</div></main><script>
const $=i=>document.getElementById(i),el=(t,p,...k)=>{const e=Object.assign(document.createElement(t),p||{});e.append(...k);return e};
let pw=sessionStorage.getItem("pw")||"";
const say=t=>$("msg").textContent=t;
async function call(m,u,b){const r=await fetch(u,{method:m,body:b,headers:{Authorization:"Bearer "+pw}});
 if(!r.ok){const e=await r.json().catch(()=>({}));throw Object.assign(new Error(e.error||"That didn't work"),{status:r.status})}return r}
const btn=(t,f,w=1)=>el("button",{type:"button",textContent:t,className:w?"w":"",onclick:()=>f().catch(e=>say(e.message))});
async function looks(){const l=await(await call("GET","/admin/looks")).json(),g=$("looks");g.textContent="";if(!l.length)g.append(el("small",{textContent:"No looks yet."}));
 for(const k of l){const im=el("img",{alt:""});call("GET","/admin/looks/"+k.num+"/pic").then(r=>r.blob()).then(b=>im.src=URL.createObjectURL(b)).catch(()=>{});
  g.append(el("div",{className:"look"+(k.live?"":" off")},im,el("div",{},el("span",{textContent:k.num+". "+k.name}),el("br"),el("small",{textContent:Math.ceil(k.size/1024)+" KB"+(k.live?"":", hidden")}),
   el("div",{className:"row"},btn(k.live?"Hide":"Show",async()=>{await call("PATCH","/admin/looks/"+k.num,JSON.stringify({live:!k.live}));await looks()}),
   btn("Delete",async()=>{if(confirm("Delete "+k.name+" from the library?")){await call("DELETE","/admin/looks/"+k.num);await looks()}})))))}}
async function codes(){const l=await(await call("GET","/admin/codes")).json(),g=$("codes");g.textContent="";
 for(const c of l)g.append(el("div",{className:"code"+(c.active?"":" off")},el("b",{textContent:c.code}),el("div",{textContent:c.label}),el("small",{textContent:(c.used?"Last used "+c.used:"Not used yet")+(c.active?"":", switched off")}),
  el("div",{className:"row"},btn(c.active?"Switch off":"Switch on",async()=>{await call("PATCH","/admin/codes/"+c.code,JSON.stringify({active:!c.active}));await codes()}),
  btn("Delete",async()=>{if(confirm("Delete the code for "+c.label+"?")){await call("DELETE","/admin/codes/"+c.code);await codes()}}))))}
async function enter(){try{await looks();await codes();sessionStorage.setItem("pw",pw);$("login").hidden=true;$("in").hidden=false;say("")}catch(e){if(e.status==401){sessionStorage.removeItem("pw")}say(e.message)}}
$("login").onsubmit=e=>{e.preventDefault();pw=$("pw").value;enter()};
$("files").onchange=async e=>{const out=[];for(const f of e.target.files){say("Adding "+f.name+"...");try{const r=await(await call("POST","/admin/looks",f)).json();out.push("Added "+r.num+". "+r.name)}catch(x){out.push(f.name+": "+x.message)}}e.target.value="";await looks().catch(()=>{});say(out.join("\\n"))};
$("add").onsubmit=async e=>{e.preventDefault();try{const r=await(await call("POST","/admin/codes",JSON.stringify({label:$("label").value}))).json();$("label").value="";await codes();say("New code: "+r.code)}catch(x){say(x.message)}};
if(pw)enter();
</script></body></html>`;
