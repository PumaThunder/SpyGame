// Card library page, served by the device at http://spygame.local/cards
// Name each of your permanent cards, then tap it on the reader once.
#pragma once
#include <Arduino.h>

static const char CARDS_HTML[] PROGMEM = R"SPYHTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>SPYGAME // Cards</title>
<style>
:root{--bg:#050b14;--line:#24384f;--cyan:#56c8f5;--dim:#8fa8c8;--text:#eaf4ff;--red:#ff6e6e;--green:#69f0ae;--amber:#ffc857;
--mono:"JetBrains Mono",ui-monospace,Menlo,Consolas,monospace;--body:Inter,system-ui,"Segoe UI",Arial,sans-serif}
*{box-sizing:border-box}
body{margin:0;min-height:100vh;background:radial-gradient(ellipse at 50% 0%,#0f2340 0%,#081324 50%,var(--bg) 100%) fixed;color:var(--text);font:16px/1.4 var(--body)}
.wrap{max-width:760px;margin:0 auto;padding:18px 16px 60px}
header{display:flex;align-items:center;gap:12px;padding-bottom:14px;border-bottom:1px solid var(--line);flex-wrap:wrap}
.logo{display:flex;align-items:center;gap:12px;font:700 24px var(--mono);letter-spacing:5px;color:var(--cyan)}
.dia{width:18px;height:18px;border:2px solid var(--cyan);transform:rotate(45deg);position:relative}.dia:after{content:"";position:absolute;inset:3px;background:var(--cyan)}
header .sub{margin-left:auto;font:13px var(--mono);letter-spacing:2px;color:var(--dim)}header a{color:var(--cyan)}
h2{font:700 14px var(--mono);letter-spacing:4px;color:var(--cyan);margin:28px 0 10px}
.card{background:rgba(11,22,38,.9);border:1px solid var(--line);border-radius:6px;padding:16px}
.hint{color:var(--dim);font-size:14px;margin:0 0 14px}
.slot{display:flex;gap:10px;align-items:center;padding:10px;border:1px solid var(--line);border-radius:6px;background:#081322;margin-bottom:8px;flex-wrap:wrap}
.slot.armed{border-color:var(--cyan);box-shadow:0 0 14px rgba(86,200,245,.3)}
input[type=color]{width:44px;height:40px;border:1px solid #2f6f92;border-radius:4px;background:#081322;padding:2px;cursor:pointer}
input[type=text]{flex:1;min-width:120px;background:#081322;color:var(--text);border:1px solid #2f6f92;border-radius:4px;padding:10px 12px;font:16px var(--body)}
.st{font:12px var(--mono);letter-spacing:1px;min-width:92px}.st.ok{color:var(--green)}.st.no{color:var(--amber)}.st.wait{color:var(--cyan)}
.btn{background:#0b1626;border:1px solid #34506e;color:var(--text);border-radius:5px;padding:10px 14px;font:700 13px var(--mono);letter-spacing:2px;cursor:pointer}
.btn:hover{border-color:var(--cyan)}.btn.p{background:var(--cyan);border-color:var(--cyan);color:#07111e}
.x{background:none;border:0;color:var(--dim);font-size:22px;cursor:pointer;padding:4px 8px}.x:hover{color:var(--red)}
.err{color:var(--red);font-size:14px;margin-top:10px;min-height:1px}
.pulse{display:inline-block;width:9px;height:9px;border-radius:50%;background:var(--cyan);box-shadow:0 0 10px var(--cyan);animation:b 1.2s infinite;margin-right:6px}
@keyframes b{50%{opacity:.25}}
</style></head><body><div class="wrap">
<header><div class="logo"><div class="dia"></div>SPYGAME</div><div class="sub">CARDS &middot; <a href="/setup">SETUP</a> &middot; <a href="/">SCOREBOARD</a></div></header>
<h2>YOUR CARDS</h2>
<div class="card">
<p class="hint">These cards are saved on the device for good. Press <b>TAP CARD</b>, then hold that card on the reader. You only need to do this once per card. In <a href="/setup" style="color:var(--cyan)">game setup</a> you then pick which card each agent has.</p>
<div id="list"></div>
<div style="display:flex;gap:10px;flex-wrap:wrap;margin-top:6px"><button class="btn" id="add">+ ADD CARD</button></div>
<div class="err" id="err"></div>
</div>
</div>
<script>
const $=id=>document.getElementById(id);
let C=null,built='';
function esc(s){return String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}
async function post(url,body){
  const r=await fetch(url,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(body||{})});
  const j=await r.json().catch(()=>({error:'No answer from the device'}));
  if(!r.ok)throw new Error(j.error||'Failed');return j;
}
async function act(url,body){$('err').textContent='';try{C=await post(url,body);render()}catch(e){$('err').textContent=e.message}}
function build(){
  const L=$('list');L.innerHTML='';
  C.cards.forEach(c=>{
    const d=document.createElement('div');d.className='slot';d.id='s'+c.i;
    d.innerHTML='<input type="color" value="'+c.color.toLowerCase()+'"><input type="text" maxlength="'+C.maxName+'" value="'+esc(c.name)+'" placeholder="Card name">'+
      '<span class="st"></span><button class="btn tap"></button><button class="btn un">UNLINK</button><button class="x" title="Remove">&times;</button>';
    const [col,nm]=d.querySelectorAll('input');
    const saveIt=()=>{if(nm.value.trim())act('/api/cards/set',{i:c.i,name:nm.value.trim(),color:col.value})};
    col.onchange=saveIt;nm.onchange=saveIt;
    d.querySelector('.tap').onclick=()=>act('/api/cards/arm',{i:C.armed===c.i?-1:c.i});
    d.querySelector('.un').onclick=()=>{if(confirm('Forget the card linked to '+c.name+'?'))act('/api/cards/unlink',{i:c.i})};
    d.querySelector('.x').onclick=()=>{if(confirm('Remove '+c.name+' from your cards?'))act('/api/cards/set',{i:c.i,name:'',color:'#000000'})};
    L.appendChild(d);
  });
}
function render(){
  if(!C)return;
  const sig=C.cards.map(c=>c.i+c.name+c.color).join('|');
  if(sig!==built&&!document.activeElement.matches('input')){build();built=sig}
  C.cards.forEach(c=>{
    const d=$('s'+c.i);if(!d)return;const armed=C.armed===c.i;
    d.classList.toggle('armed',armed);
    const st=d.querySelector('.st');
    st.className='st '+(armed?'wait':c.linked?'ok':'no');
    st.innerHTML=armed?'<span class="pulse"></span>TAP IT NOW':c.linked?'\u2713 LINKED':'NO CARD YET';
    const t=d.querySelector('.tap');t.textContent=armed?'CANCEL':c.linked?'RE-TAP':'TAP CARD';t.classList.toggle('p',!c.linked&&!armed);
    d.querySelector('.un').style.display=c.linked&&!armed?'':'none';
  });
  $('add').style.display=C.cards.length<C.slots?'':'none';
  if(!C.nfc)$('err').textContent='The card reader isn\'t responding. Check its wiring.';
}
$('add').onclick=()=>{let i=0;const used=C.cards.map(c=>c.i);while(used.includes(i))i++;act('/api/cards/set',{i,name:'Card '+(i+1),color:'#56c8f5'})};
async function poll(){
  try{const r=await fetch('/api/cards',{cache:'no-store'});C=await r.json();render()}catch(e){}
  setTimeout(poll,C&&C.armed>=0?800:3000);
}
poll();
</script></body></html>)SPYHTML";
