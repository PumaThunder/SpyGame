// Game setup page, served by the device at http://spygame.local/setup
// Type the agents (adult or kid), pick teams and the end time, then link each
// agent's card by tapping it on the reader. Works on a phone or a laptop.
#pragma once
#include <Arduino.h>

static const char SETUP_HTML[] PROGMEM = R"SPYHTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>SPYGAME // Setup</title>
<style>
:root{--bg:#050b14;--panel:#0b1626;--line:#24384f;--cyan:#56c8f5;--dim:#8fa8c8;--text:#eaf4ff;--red:#ff6e6e;--green:#69f0ae;--amber:#ffc857;
--title:"Archivo Black","Arial Black",Impact,sans-serif;--mono:"JetBrains Mono",ui-monospace,Menlo,Consolas,monospace;--body:Inter,system-ui,"Segoe UI",Arial,sans-serif}
*{box-sizing:border-box}
body{margin:0;min-height:100vh;background:radial-gradient(ellipse at 50% 0%,#0f2340 0%,#081324 50%,var(--bg) 100%) fixed;color:var(--text);font:16px/1.4 var(--body)}
.wrap{max-width:760px;margin:0 auto;padding:18px 16px 60px}
header{display:flex;align-items:center;gap:12px;padding-bottom:14px;border-bottom:1px solid var(--line)}
.logo{display:flex;align-items:center;gap:12px;font:700 24px var(--mono);letter-spacing:5px;color:var(--cyan)}
.dia{width:18px;height:18px;border:2px solid var(--cyan);transform:rotate(45deg);position:relative}.dia:after{content:"";position:absolute;inset:3px;background:var(--cyan)}
header .sub{margin-left:auto;font:13px var(--mono);letter-spacing:2px;color:var(--dim)}
header a{color:var(--cyan)}
h2{font:700 14px var(--mono);letter-spacing:4px;color:var(--cyan);margin:28px 0 10px}
.card{background:rgba(11,22,38,.9);border:1px solid var(--line);border-radius:6px;padding:16px}
.row{display:flex;gap:8px;align-items:center;margin-bottom:8px;flex-wrap:wrap}
.cardsel{width:160px;padding:10px 8px;border-left-width:6px}
@media (max-width:560px){.row{padding-bottom:8px;border-bottom:1px solid var(--line)}.row input[type=text]{flex-basis:calc(100% - 34px)}.cardsel{flex:1}}
.row .n{width:26px;color:var(--dim);font:13px var(--mono);text-align:right}
input,select{background:#081322;color:var(--text);border:1px solid #2f6f92;border-radius:4px;padding:10px 12px;font:16px var(--body)}
input:focus,select:focus{outline:none;border-color:var(--cyan)}
.row input[type=text]{flex:1 1 160px;min-width:0}
.seg{display:flex;border:1px solid var(--line);border-radius:4px;overflow:hidden;flex:none}
.seg button{background:#0b1626;color:var(--dim);border:0;padding:10px 12px;font:700 13px var(--mono);letter-spacing:1px;cursor:pointer}
.seg button.on{background:var(--cyan);color:#07111e}
.x{background:none;border:0;color:var(--dim);font-size:22px;cursor:pointer;padding:4px 8px}
.x:hover{color:var(--red)}
.btn{background:#0b1626;border:1px solid #34506e;color:var(--text);border-radius:5px;padding:12px 18px;font:700 15px var(--mono);letter-spacing:2px;cursor:pointer}
.btn:hover{border-color:var(--cyan)}
.btn.p{background:var(--cyan);border-color:var(--cyan);color:#07111e}
.btn:disabled{opacity:.4;cursor:default}
.btns{display:flex;gap:10px;flex-wrap:wrap;margin-top:14px}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:14px}
label{display:block;font:12px var(--mono);letter-spacing:2px;color:var(--dim);margin-bottom:6px}
.grid input,.grid select{width:100%}
.hint{color:var(--dim);font-size:14px;margin-top:8px}
.warn{color:var(--amber);font-size:14px;margin-top:10px}
.err{color:var(--red);font-size:14px;margin-top:10px;min-height:1px}
.tally{font:13px var(--mono);color:var(--dim);letter-spacing:1px}
.banner{border:1px solid var(--red);color:var(--red);border-radius:6px;padding:12px 14px;margin-top:16px}
.link{display:flex;flex-direction:column;gap:6px}
.ag{display:flex;align-items:center;gap:10px;padding:10px 12px;border:1px solid var(--line);border-radius:5px;background:#081322}
.ag b{flex:1}.ag small{font:12px var(--mono);letter-spacing:1px;color:var(--dim)}
.ag.done{opacity:.65}.ag.done:before{content:"\2713";color:var(--green);font-weight:700}
.ag.todo{cursor:pointer}.ag.todo:hover{border-color:#34506e}
.ag.next{border-color:var(--cyan);box-shadow:0 0 14px rgba(86,200,245,.25);opacity:1}
.ag.next small{color:var(--cyan)}
.pulse{width:10px;height:10px;border-radius:50%;background:var(--cyan);box-shadow:0 0 10px var(--cyan);animation:b 1.2s infinite}
@keyframes b{50%{opacity:.25}}
.teams{display:grid;grid-template-columns:repeat(auto-fill,minmax(220px,1fr));gap:12px}
.team{border:1px solid var(--line);border-radius:6px;padding:12px;background:#081322}
.team .h{display:flex;align-items:center;gap:10px;margin-bottom:8px}
.team img{width:46px;height:46px;object-fit:contain}
.team b{font:20px var(--title);color:var(--c)}
.team div.m{color:var(--text);font-size:15px}.team .k{color:var(--dim);font-size:12px;font-family:var(--mono)}
.big{font:28px var(--title);margin:4px 0 8px}
.hide{display:none}
</style></head><body><div class="wrap">
<header><div class="logo"><div class="dia"></div>SPYGAME</div><div class="sub">SETUP &middot; <a href="/cards">CARDS</a> &middot; <a href="/">SCOREBOARD</a></div></header>
<div id="running" class="banner hide">A game is running. Sending a new setup ends it and clears the scores.</div>
<div id="nextban" class="hint hide" style="margin-top:16px">Agents keep the card already linked to their name, so only new agents need to tap in. Change the names, teams or end time, then press SEND TO DEVICE.</div>

<section id="form">
<h2>01 // AGENTS</h2>
<div class="card">
<div id="rows"></div>
<div class="btns" style="margin-top:6px"><button class="btn" id="add">+ ADD AGENT</button><span class="tally" id="tally" style="align-self:center"></span></div>
<div class="hint">Press Enter in a name to add the next one. Mark each agent as a kid or an adult: every team with kids gets at least one adult. Pick which of <a href="/cards" style="color:var(--cyan)">your cards</a> each agent has, or leave it on <b>Tap a tag</b> and they tap one in after you send.</div>
</div>
<h2>02 // TEAMS &amp; DEADLINE</h2>
<div class="card"><div class="grid">
<div><label>TEAMS</label><select id="teams"></select></div>
<div><label>&nbsp;</label><div class="tally" id="split" style="padding-top:12px"></div></div>
<div><label>GAME ENDS (DATE)</label><input type="date" id="edate"></div>
<div><label>GAME ENDS (TIME)</label><input type="time" id="etime" step="900"></div>
</div>
<div class="hint" id="span"></div>
<div class="warn" id="warn"></div>
</div>
<div class="btns"><button class="btn p" id="send">SEND TO DEVICE</button></div>
<div class="err" id="ferr"></div>
</section>

<section id="linking" class="hide">
<h2>03 // LINK THE CARDS</h2>
<div class="card">
<div class="big" id="lnext"></div>
<div class="hint" id="lhint">Tap their card on the reader. Click any other name to link that agent next instead.</div>
<div class="link" id="llist" style="margin-top:12px"></div>
<div class="btns"><button class="btn" id="undo">UNDO LAST</button><button class="btn" id="edit">EDIT AGENTS</button></div>
<div class="err" id="lerr"></div>
</div>
</section>

<section id="teamsec" class="hide">
<h2>04 // TEAM ASSIGNMENTS</h2>
<div class="card">
<div class="teams" id="tlist"></div>
<div class="warn" id="twarn"></div>
<div class="btns"><button class="btn" id="shuffle">SHUFFLE</button><button class="btn p" id="start">START GAME</button></div>
<div class="err" id="terr"></div>
</div>
</section>

<section id="live" class="hide">
<h2 id="lvh">GAME RUNNING</h2>
<div class="card"><div class="hint" style="margin:0" id="lvt">The game has started. Open the <a href="/" style="color:var(--cyan)">scoreboard</a> on the big screen.</div>
<div class="btns"><button class="btn p" id="again">SET UP NEXT GAME</button><a class="btn" href="/" style="text-decoration:none">SCOREBOARD</a></div></div>
</section>
</div>
<script>
const $=id=>document.getElementById(id);
let S=null,agents=[],editing=false,formLoaded=false;
const MAXN=24;
function esc(s){return String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}
function save(){try{localStorage.spySetup=JSON.stringify({agents,teams:$('teams').value,d:$('edate').value,t:$('etime').value})}catch(e){}}
function renderRows(focusIdx){
  const r=$('rows');r.innerHTML='';
  agents.forEach((a,i)=>{
    const d=document.createElement('div');d.className='row';
    d.innerHTML='<span class="n">'+(i+1)+'</span><input type="text" maxlength="'+(S?S.maxName:16)+'" placeholder="Agent name" value="'+esc(a.name)+'">'+
      '<div class="seg"><button class="'+(a.adult===0?'on':'')+'">KID</button><button class="'+(a.adult===1?'on':'')+'">ADULT</button></div>'+cardSelect(a,i)+'<button class="x" title="Remove">&times;</button>';
    const inp=d.querySelector('input'),b=d.querySelectorAll('.seg button');
    inp.oninput=()=>{a.name=inp.value;update()};
    inp.onkeydown=e=>{if(e.key==='Enter'){e.preventDefault();if(i===agents.length-1)addRow();else r.children[i+1].querySelector('input').focus()}};
    b[0].onclick=()=>{a.adult=0;renderRows();update()};
    b[1].onclick=()=>{a.adult=1;renderRows();update()};
    const cs=d.querySelector('select');if(cs)cs.onchange=()=>{a.card=+cs.value;renderRows();update()};
    d.querySelector('.x').onclick=()=>{agents.splice(i,1);if(!agents.length)agents.push({name:'',adult:-1});renderRows();update()};
    r.appendChild(d);
  });
  if(focusIdx!=null){const el=r.children[focusIdx];if(el)el.querySelector('input').focus()}
}
function cardLabel(a){const c=S.cards&&S.cards.find(c=>c.i===a.card);return c?esc(c.name.toUpperCase())+' CARD':'LINKED'}
function libCards(){return S&&S.cards?S.cards.filter(c=>c.linked):[]}
function cardSelect(a,i){
  const L=libCards();if(!L.length)return '';
  if(a.card==null||!L.some(c=>c.i===a.card))a.card=-1;
  const used=agents.filter((x,k)=>k!==i&&x.card>=0).map(x=>x.card);
  const cur=L.find(c=>c.i===a.card);
  return '<select class="cardsel" style="border-left-color:'+(cur?cur.color:'#2f6f92')+'"><option value="-1">Tap a tag</option>'+
    L.map(c=>'<option value="'+c.i+'"'+(c.i===a.card?' selected':'')+(used.includes(c.i)?' disabled':'')+'>'+esc(c.name)+' card</option>').join('')+'</select>';
}
function addRow(){if(agents.length>=MAXN)return;agents.push({name:'',adult:-1,card:-1});renderRows(agents.length-1);update()}
function filled(){return agents.filter(a=>a.name.trim())}
function endEpoch(){const d=$('edate').value,t=$('etime').value;if(!d||!t)return 0;return Math.floor(new Date(d+'T'+t).getTime()/1000)}
function fmtSpan(s){const d=Math.floor(s/86400),h=Math.floor(s%86400/3600),m=Math.floor(s%3600/60);return (d?d+' day'+(d>1?'s ':' '):'')+(h?h+' hr ':'')+(d?'':m+' min')}
function update(){
  const f=filled(),n=f.length,ad=f.filter(a=>a.adult===1).length,kid=f.filter(a=>a.adult===0).length,unset=n-ad-kid;
  $('tally').textContent=n+' agents \u00b7 '+ad+' adults \u00b7 '+kid+' kids'+(unset?' \u00b7 '+unset+' not marked':'');
  const sel=$('teams'),prev=+sel.value||(S&&S.numTeams)||2,maxT=Math.max(2,Math.min(S?S.maxTeams:6,Math.floor(n/2)));
  sel.innerHTML='';for(let t=2;t<=maxT;t++){const o=document.createElement('option');o.value=t;o.textContent=t+' teams';sel.appendChild(o)}
  sel.value=Math.min(prev,maxT);const T=+sel.value;
  if(n>=4){const per=Math.floor(n/T),ex=n%T;$('split').textContent=ex?T+' teams of '+per+'-'+(per+1):T+' teams of '+per}else $('split').textContent='';
  const e=endEpoch(),now=Date.now()/1000;
  $('span').textContent=e?(e<=now+60?'That time has already passed.':'The game will last '+fmtSpan(e-now)+'.'):'';
  $('span').style.color=e&&e<=now+60?'var(--red)':'';
  let w=[];
  if(unset)w.push(unset+' agent'+(unset>1?'s are':' is')+' not marked as kid or adult yet.');
  if(kid&&ad<T)w.push('Only '+ad+' adult'+(ad==1?'':'s')+' for '+T+' teams, so a team of kids would have no adult. Choose '+(ad>=2?ad+' teams or fewer':'more adults')+'.');
  const names=f.map(a=>a.name.trim().toLowerCase());if(new Set(names).size!==names.length)w.push('Two agents have the same name.');
  $('warn').innerHTML=w.join('<br>');
  $('send').disabled=n<4||unset>0||!e||e<=now+60;
  save();
}
async function post(url,body){
  const r=await fetch(url,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(body||{})});
  const j=await r.json().catch(()=>({error:'No answer from the device'}));
  if(!r.ok)throw new Error(j.error||'Failed');return j;
}
$('add').onclick=addRow;
$('teams').onchange=update;$('edate').oninput=update;$('etime').oninput=update;
$('send').onclick=async()=>{
  $('ferr').textContent='';
  if(S&&S.phase===1&&!confirm('This ends the current game and clears the scores. Carry on?'))return;
  const f=filled();
  try{
    S=await post('/api/setup',{names:f.map(a=>a.name.trim()).join('\n'),adult:f.map(a=>a.adult).join(''),card:f.map(a=>a.card>=0?a.card:-1).join(','),teams:$('teams').value,end:endEpoch(),now:Math.floor(Date.now()/1000),force:S&&S.phase!==0?1:0});
    editing=false;render();
  }catch(e){$('ferr').textContent=e.message}
};
$('undo').onclick=async()=>{$('lerr').textContent='';try{S=await post('/api/setup/undo');render()}catch(e){$('lerr').textContent=e.message}};
$('edit').onclick=()=>{editing=true;loadForm();render()};
$('shuffle').onclick=async()=>{$('terr').textContent='';try{S=await post('/api/setup/shuffle');render()}catch(e){$('terr').textContent=e.message}};
$('start').onclick=async()=>{$('terr').textContent='';try{S=await post('/api/setup/start');render()}catch(e){$('terr').textContent=e.message}};
$('again').onclick=()=>{editing=true;loadForm();render()};
function loadForm(){
  if(S&&S.agents.length&&(S.preset||S.phase!==0)){agents=S.agents.map(a=>({name:a.name,adult:a.adult,card:a.card}))}
  else{try{const d=JSON.parse(localStorage.spySetup||'null');if(d){agents=d.agents||[];if(d.d)$('edate').value=d.d;if(d.t)$('etime').value=d.t}}catch(e){}}
  if(!agents.length)agents=[{name:'',adult:-1}];
  if(S&&S.endEpoch>S.now+60){const dt=new Date(S.endEpoch*1000);setEnd(dt)}
  else if(!$('edate').value){const dt=new Date(Date.now()+86400000);dt.setMinutes(Math.ceil(dt.getMinutes()/15)*15,0,0);setEnd(dt)}
  if(S&&S.numTeams)$('teams').value=S.numTeams;
  renderRows();update();formLoaded=true;
}
function setEnd(dt){const p=n=>String(n).padStart(2,'0');$('edate').value=dt.getFullYear()+'-'+p(dt.getMonth()+1)+'-'+p(dt.getDate());$('etime').value=p(dt.getHours())+':'+p(dt.getMinutes())}
function render(){
  if(!S)return;
  const setup=S.phase===0,linking=setup&&S.preset&&S.registered<S.numPlayers,teamsUp=setup&&S.registered>0&&S.registered>=S.numPlayers;
  const showForm=editing||(setup&&!linking&&!teamsUp);
  $('running').classList.toggle('hide',!(showForm&&S.phase===1));
  $('nextban').classList.toggle('hide',!(showForm&&(S.phase===2||(setup&&S.agents.some(a=>a.linked)))));
  if(!setup){$('lvh').textContent=S.phase===2?'GAME OVER':'GAME RUNNING';
    $('lvt').innerHTML=S.phase===2?'That game has finished. Set up the next one here: change the agents, teams or end time, then press START GAME.':'The game has started. Open the <a href="/" style="color:var(--cyan)">scoreboard</a> on the big screen.'}
  $('form').classList.toggle('hide',!showForm);
  $('linking').classList.toggle('hide',showForm||!linking);
  $('teamsec').classList.toggle('hide',showForm||!teamsUp);
  $('live').classList.toggle('hide',showForm||setup);
  if(linking){
    const nx=S.agents[S.registered];
    $('lnext').innerHTML='<span style="color:var(--cyan)">'+esc(nx.name.toUpperCase())+'</span>, tap your card';
    $('lhint').textContent=S.nfc?'Tap their card on the reader. Click any other name to link that agent next instead.':'The card reader isn\'t responding. Check its wiring.';
    $('lhint').style.color=S.nfc?'':'var(--red)';
    const L=$('llist');L.innerHTML='';
    S.agents.forEach((a,i)=>{
      const d=document.createElement('div');
      d.className='ag '+(a.linked?'done':i===S.registered?'next':'todo');
      d.innerHTML=(i===S.registered?'<span class="pulse"></span>':'')+'<b>'+esc(a.name)+'</b><small>'+(a.adult?'ADULT':'KID')+(a.linked?' \u00b7 '+cardLabel(a):i===S.registered?' \u00b7 TAP CARD NOW':'')+'</small>';
      if(!a.linked&&i!==S.registered)d.onclick=async()=>{try{S=await post('/api/setup/next',{i});render()}catch(e){$('lerr').textContent=e.message}};
      L.appendChild(d);
    });
    $('undo').disabled=S.registered===0;
  }
  if(teamsUp){
    const T=$('tlist');T.innerHTML='';
    S.teams.forEach((t,ti)=>{
      const m=S.agents.filter(a=>a.team===ti);
      const d=document.createElement('div');d.className='team';d.style.setProperty('--c',t.color);
      d.innerHTML='<div class="h"><img src="/badge/'+t.badge+'.webp" alt=""><b>'+esc(t.name)+'</b></div>'+
        m.map(a=>'<div class="m">'+esc(a.name)+' <span class="k">'+(a.adult?'ADULT':'KID')+'</span></div>').join('');
      T.appendChild(d);
    });
    const ad=S.agents.filter(a=>a.adult).length,kid=S.agents.length-ad;
    $('twarn').textContent=kid&&ad<S.numTeams?'Only '+ad+' adult'+(ad==1?'':'s')+' for '+S.numTeams+' teams, so a team of kids has no adult.':'';
  }
  if(showForm&&!formLoaded)loadForm();
}
async function poll(){
  try{const r=await fetch('/api/setup',{cache:'no-store'});S=await r.json();render()}catch(e){}
  setTimeout(poll,1500);
}
poll();
</script></body></html>)SPYHTML";
