// Big-screen scoreboard, served by the device at http://spygame.local
// Open it full-screen (F11) on a TV or projector. It polls /api every 2 s.
#pragma once
#include <Arduino.h>

static const char SCOREBOARD_HTML[] PROGMEM = R"SPYHTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>SPYGAME // Mission Control</title>
<style>
:root{--bg:#050b14;--panel:#0b1626;--line:#24384f;--cyan:#56c8f5;--dim:#8fa8c8;--text:#eaf4ff;--red:#ff6e6e;--green:#69f0ae;
--title:"Archivo Black","Arial Black","Helvetica Neue",Impact,sans-serif;--mono:"JetBrains Mono",ui-monospace,Menlo,Consolas,monospace;--body:Inter,system-ui,"Segoe UI",Arial,sans-serif}
*{box-sizing:border-box}html,body{margin:0;height:100%;overflow:hidden}
body{background:radial-gradient(ellipse at 50% 30%,#0f2340 0%,#081324 45%,var(--bg) 100%);color:var(--text);font-family:var(--body);font-size:1.6vh}
body:before{content:"";position:fixed;inset:0;pointer-events:none;
background-image:linear-gradient(rgba(86,200,245,.05) 1px,transparent 1px),linear-gradient(90deg,rgba(86,200,245,.05) 1px,transparent 1px);background-size:4.5vh 4.5vh}
.app{position:relative;height:100%;display:flex;flex-direction:column;padding:2.6vh 3vw}
header{display:flex;align-items:center;gap:2vw;padding-bottom:2vh;border-bottom:1px solid var(--line)}
.logo{display:flex;align-items:center;gap:1.2vw;font-family:var(--mono);font-weight:700;font-size:4.4vh;letter-spacing:.9vh;color:var(--cyan)}
.dia{width:3vh;height:3vh;border:.35vh solid var(--cyan);transform:rotate(45deg);position:relative}
.dia:after{content:"";position:absolute;inset:.55vh;background:var(--cyan)}
.mid{flex:1;font-family:var(--mono);color:var(--dim);letter-spacing:.5vh;font-size:1.8vh}
.status{font-family:var(--mono);font-size:1.8vh;letter-spacing:.3vh;color:var(--cyan);display:flex;align-items:center;gap:.8vh}
.status i{width:1.1vh;height:1.1vh;border-radius:50%;background:currentColor;box-shadow:0 0 1vh currentColor;animation:blink 1.6s infinite}
.status.lost{color:var(--red)}
.clock{text-align:right}.clock small{display:block;font-family:var(--mono);color:var(--cyan);letter-spacing:.4vh;font-size:1.5vh}
.clock b{font-family:var(--title);font-size:7vh;line-height:1;letter-spacing:.2vh}
.clock .ends{color:var(--dim);margin-top:.6vh;letter-spacing:.25vh}
.clock b .d{color:var(--cyan)}
.clock.low b{color:var(--red);animation:blink 1s infinite}
main{flex:1;display:grid;grid-template-columns:58fr 42fr;gap:2.4vw;padding-top:2.6vh;min-height:0}
h2{margin:0 0 1.6vh;font-family:var(--mono);font-weight:700;font-size:1.8vh;letter-spacing:.5vh;color:var(--cyan)}
.teams{display:flex;flex-direction:column;gap:1.4vh;min-height:0}
.team{position:relative;display:flex;align-items:center;gap:2vw;background:rgba(11,22,38,.85);border:1px solid var(--line);border-radius:.6vh;padding:1.8vh 2vw;overflow:hidden;transition:border-color .4s,box-shadow .4s}
.team.lead{border-color:var(--cyan);box-shadow:0 0 3vh rgba(86,200,245,.18)}
.team .bar{position:absolute;left:0;bottom:0;height:.45vh;background:var(--c);opacity:.8;transition:width 1s ease}
.rank{font-family:var(--mono);font-size:4vh;color:var(--dim);width:2.4vw}
.bdg{width:10vh;height:10vh;object-fit:contain;filter:drop-shadow(0 0 1.2vh rgba(0,0,0,.6))}
.tn{flex:1;min-width:0}.tn b{display:block;font-family:var(--title);font-size:4.4vh;line-height:1.1;color:var(--c);letter-spacing:.15vh}
.tn span{display:block;color:var(--dim);font-size:1.9vh;margin-top:.5vh;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.tn em{font-style:normal;font-family:var(--mono);font-size:1.5vh;letter-spacing:.2vh;color:var(--dim)}
.score{font-family:var(--title);font-size:6.4vh;color:var(--cyan);min-width:10vw;text-align:right}
.bump .score{animation:bump 1.2s ease}
.log{display:flex;flex-direction:column;min-height:0;background:rgba(11,22,38,.6);border:1px solid var(--line);border-radius:.6vh;padding:2vh 1.6vw}
.feed{flex:1;overflow:hidden;display:flex;flex-direction:column;gap:1.2vh}
.ev{display:flex;gap:1.2vw;padding:1.3vh 1vw;border-left:.4vh solid var(--k);background:rgba(5,11,20,.55);border-radius:.3vh;animation:slide .6s ease}
.ev .ic{font-family:var(--title);font-size:3vh;color:var(--k);width:2.4vw;text-align:center}
.ev .bd{flex:1;min-width:0}.ev .hd{font-size:2vh}.ev .hd b{font-family:var(--title);letter-spacing:.1vh}
.ev .ms{color:var(--dim);font-size:1.75vh;margin:.5vh 0;font-style:italic}
.ev .ft{font-family:var(--mono);font-size:1.45vh;letter-spacing:.15vh;color:var(--k)}
.ev .tm{font-family:var(--mono);color:var(--dim);font-size:1.5vh}
.empty{color:var(--dim);font-family:var(--mono);letter-spacing:.3vh;text-align:center;margin-top:10vh}
.toast{position:fixed;left:50%;top:15vh;transform:translate(-50%,-4vh);opacity:0;pointer-events:none;background:rgba(5,11,20,.94);border:.3vh solid var(--k);border-radius:.8vh;padding:3vh 5vw;text-align:center;box-shadow:0 0 6vh var(--k);transition:all .5s}
.toast.on{opacity:1;transform:translate(-50%,0)}
.toast small{display:block;font-family:var(--mono);letter-spacing:.6vh;color:var(--k);font-size:2vh}
.toast b{display:block;font-family:var(--title);font-size:6vh;margin:1vh 0}.toast span{font-size:2.6vh;color:var(--dim)}
.cover{position:fixed;inset:0;display:none;flex-direction:column;align-items:center;justify-content:safe center;overflow-y:auto;padding:4vh 3vw;background:radial-gradient(ellipse at 50% 40%,#10284a 0%,#060d18 70%);z-index:5;text-align:center}
.cover.on{display:flex}
.cover small{font-family:var(--mono);letter-spacing:.8vh;color:var(--cyan);font-size:2.2vh}
.cover .wb{height:16vh;margin-top:1.5vh;filter:drop-shadow(0 0 3vh var(--wc));animation:pop 1s ease}
.final img{height:6.5vh;display:block;margin:0 auto .6vh}
@keyframes pop{from{transform:scale(.3);opacity:0}}
.cover h1{font-family:var(--title);font-size:9vh;margin:1vh 0 0;letter-spacing:.3vh;line-height:1}
.cover .win{font-family:var(--title);font-size:7vh;margin:1vh 0 1vh;text-shadow:0 0 4vh currentColor;animation:glow 2s infinite alternate}
.cover .sub{font-size:2.6vh;color:var(--dim)}
.final{display:flex;gap:1.6vw;margin-top:3vh;flex-wrap:wrap;justify-content:center}
.final div{background:rgba(11,22,38,.9);border:1px solid var(--line);border-radius:.6vh;padding:1.4vh 2vw;min-width:14vw}
.final b{display:block;font-family:var(--title);font-size:3.2vh}.final span{display:block;font-family:var(--title);font-size:5vh;color:var(--cyan)}
.final em{font-style:normal;font-family:var(--mono);font-size:1.5vh;color:var(--dim)}
.awards{margin-top:2.5vh;font-family:var(--mono);letter-spacing:.3vh;color:var(--dim);font-size:1.9vh;line-height:1.6}
.awards b{color:var(--text)}
.hint{margin-top:3vh;font-family:var(--mono);color:#56708f;font-size:1.4vh;letter-spacing:.2vh}
.nextbtn{display:inline-block;margin-top:3vh;padding:1.4vh 2.4vw;border:2px solid var(--cyan);border-radius:.6vh;color:var(--cyan);text-decoration:none;font-family:var(--mono);font-weight:700;letter-spacing:.4vh;font-size:1.9vh}
.setlink{font-family:var(--mono);font-size:1.5vh;letter-spacing:.3vh;color:var(--dim);text-decoration:none;border:1px solid var(--line);border-radius:.4vh;padding:.6vh 1vw}
.setlink:hover{color:var(--cyan);border-color:var(--cyan)}
/* Phones, tablets and narrow windows: one column that scrolls */
@media (max-width:900px),(max-aspect-ratio:1/1){
html,body{height:auto;overflow:auto}body{font-size:15px}body:before{background-size:32px 32px}
.app{height:auto;min-height:100%;padding:14px}
header{flex-wrap:wrap;gap:10px 14px;padding-bottom:12px}
.logo{font-size:22px;letter-spacing:4px;gap:10px}.dia{width:16px;height:16px;border-width:2px}.dia:after{inset:3px}
.mid{display:none}.status{font-size:12px;margin-left:auto}.setlink{font-size:12px;padding:5px 10px}
.clock{width:100%;text-align:left}.clock small{font-size:11px;letter-spacing:3px}.clock b{font-size:40px}
main{display:block;padding-top:16px}section{margin-bottom:18px}
h2{font-size:13px;letter-spacing:3px;margin-bottom:10px}
.teams{gap:10px}.team{padding:12px;gap:12px}.rank{font-size:22px;width:auto}.bdg{width:52px;height:52px}
.tn b{font-size:22px}.tn span{font-size:13px;white-space:normal}.tn em{font-size:11px;letter-spacing:1px}
.score{font-size:32px;min-width:0}.team .bar{height:3px}
.log{padding:12px}.feed{overflow:visible;gap:8px}
.ev{gap:10px;padding:10px;border-left-width:3px}.ev .ic{font-size:20px;width:22px}.ev .hd{font-size:14px}.ev .ms{font-size:13px;margin:4px 0}
.ev .ft{font-size:11px;letter-spacing:1px}.ev .tm{font-size:11px}.empty{font-size:12px;margin-top:20px}
.toast{top:70px;padding:16px 20px;width:90vw;border-width:2px}.toast small{font-size:12px;letter-spacing:4px}.toast b{font-size:30px;margin:6px 0}.toast span{font-size:15px}
.cover{padding:30px 16px}.cover small{font-size:13px;letter-spacing:4px}.cover h1{font-size:40px}
.cover .win{font-size:30px}.cover .sub{font-size:16px}.cover .wb{height:110px}
.final{gap:10px;margin-top:20px}.final div{min-width:42%;padding:10px}.final b{font-size:18px}.final span{font-size:28px}.final em{font-size:11px}.final img{height:44px}
.awards{font-size:13px;letter-spacing:1px}.hint{font-size:11px;margin-top:18px}
.nextbtn{font-size:14px;padding:12px 20px;letter-spacing:3px;margin-top:20px}
.wait .agents{max-width:100%}.wait .agents span{font-size:16px;padding:6px 12px}.cover a{font-size:13px!important}
.conf{width:8px;height:14px}
}
.conf{position:fixed;top:-3vh;width:1.2vh;height:2vh;z-index:6;pointer-events:none;animation:fall linear forwards}
.wait .agents{display:flex;flex-wrap:wrap;gap:1vh;justify-content:center;max-width:70vw;margin-top:4vh}
.wait .agents span{border:1px solid var(--line);border-radius:.4vh;padding:1vh 1.6vw;font-family:var(--title);font-size:2.4vh}
@keyframes blink{50%{opacity:.35}}@keyframes slide{from{opacity:0;transform:translateX(3vw)}}
@keyframes bump{0%{transform:scale(1)}20%{transform:scale(1.35);color:#fff}100%{transform:scale(1)}}
@keyframes glow{to{text-shadow:0 0 8vh currentColor}}@keyframes fall{to{transform:translateY(110vh) rotate(720deg)}}
</style></head><body><div class="app">
<header><div class="logo"><div class="dia"></div>SPYGAME</div><div class="mid">MISSION CONTROL // LIVE FEED</div>
<a class="setlink" href="/setup">SETUP</a><div class="status" id="st"><i></i><span>ONLINE</span></div><div class="clock" id="clk"><small>TIME REMAINING</small><b id="time">--:--</b><small id="ends" class="ends"></small></div></header>
<main><section><h2>TEAM STANDINGS</h2><div class="teams" id="teams"></div></section>
<section class="log"><h2>MISSION LOG</h2><div class="feed" id="feed"><div class="empty">AWAITING FIRST REPORT...</div></div></section></main></div>
<div class="toast" id="toast"><small id="tk"></small><b id="tt"></b><span id="ts"></span></div>
<div class="cover wait" id="wait"><small>STAND BY</small><h1>AWAITING DEPLOYMENT</h1><div class="sub" id="wsub">Agents are being registered at Mission Control</div><a href="/setup" style="margin-top:2vh;font-family:var(--mono);letter-spacing:.4vh;color:var(--cyan);font-size:1.8vh">GAME SETUP &rarr;</a><div class="agents" id="wag"></div></div>
<div class="cover" id="over"><small>OPERATION COMPLETE</small><h1>MISSION OVER</h1><img class="wb" id="winb" alt=""><div class="win" id="win"></div><div class="sub" id="wsc"></div>
<div class="final" id="final"></div><div class="awards" id="awards"></div><a class="nextbtn" href="/setup">SET UP NEXT GAME &rarr;</a><div class="hint">TAP ANYWHERE ELSE TO SEE THE MISSION LOG</div></div>
<script>
var lastRev=null,lastN=-1,prevScore={},hideOver=false,confettiDone=false,toastT=0;
function $(i){return document.getElementById(i)}
function esc(s){return String(s==null?'':s).replace(/[&<>"]/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]})}
function p2(n){return(n<10?'0':'')+n}
function fmt(s){s=Math.max(0,s|0);var d=Math.floor(s/86400),h=Math.floor(s/3600)%24,m=Math.floor(s/60)%60,x=s%60;
 return (d?'<span class="d">'+d+'D</span> ':'')+p2(h)+':'+p2(m)+':'+p2(x)}
var TZ='Europe/London';
function tod(ep,withDay){var o={timeZone:TZ,hour:'2-digit',minute:'2-digit',hour12:false};if(withDay)o.weekday='short';
 try{return new Date(ep*1000).toLocaleString('en-GB',o)}catch(e){return ''}}
function endsLabel(ep){try{return 'ENDS '+new Date(ep*1000).toLocaleString('en-GB',{timeZone:TZ,weekday:'short',day:'numeric',month:'short',hour:'2-digit',minute:'2-digit',hour12:false}).toUpperCase().replace(',','')}catch(e){return ''}}
function teamName(d,i){return i>=0&&d.teams[i]?d.teams[i].name:''}
function teamCol(d,i){return i>=0&&d.teams[i]?d.teams[i].color:'#8fa8c8'}
function evHtml(d,e){var k,ic,hd,ft;var tn=esc(teamName(d,e.team)),tc=teamCol(d,e.team);
 if(e.type==1){k='#69f0ae';ic='&#10003;';hd='<b style="color:'+tc+'">'+esc(e.agent)+'</b> completed a mission for <b style="color:'+tc+'">'+tn+'</b>';
  ft=(e.other?'CONFIRMED BY '+esc(e.other).toUpperCase()+' &middot; ':'')+'+'+e.pts+' TO '+tn}
 else if(e.type==2){k='#ff6e6e';ic='&#10005;';var sc=teamCol(d,e.spot),sn=esc(teamName(d,e.spot));
  hd='<b style="color:'+tc+'">'+esc(e.agent)+'</b> was spotted by <b style="color:'+sc+'">TEAM '+sn+'</b>';ft='MISSION FAILED &middot; +'+e.pts+' TO '+sn}
 else if(e.type==5){k='#56c8f5';ic='&#9733;';var neg=e.pts<0;
  return '<div class="ev" style="--k:'+k+'"><div class="ic">'+ic+'</div><div class="bd"><div class="hd">Game master '+(neg?'docked':'awarded')+' points: <b style="color:'+tc+'">'+tn+'</b></div><div class="ft">'+(neg?'&minus;'+(-e.pts)+' FROM ':'+'+e.pts+' TO ')+tn+'</div></div><div class="tm">'+tod(e.t,d.multiDay)+'</div></div>'}
 else if(e.type==4){k='#ffc857';ic='&#9888;';var vc=teamCol(d,e.vteam),vn=esc(teamName(d,e.vteam));
  hd='<b style="color:'+tc+'">'+esc(e.agent)+'</b> compromised <b style="color:'+vc+'">'+esc(e.victim)+'</b>';
  return '<div class="ev" style="--k:'+k+'"><div class="ic">'+ic+'</div><div class="bd"><div class="hd">'+hd+'</div><div class="ft">AGENT COMPROMISED &middot; +'+e.pts+' TO '+tn+' &middot; &minus;'+e.pts+' FROM '+vn+'</div></div><div class="tm">'+tod(e.t,d.multiDay)+'</div></div>'}
 else{k='#8fa8c8';ic='&ndash;';hd='<b style="color:'+tc+'">'+esc(e.agent)+'</b> abandoned a mission';ft='MISSION ABANDONED &middot; &minus;'+e.pts+' FROM '+tn}
 return '<div class="ev" style="--k:'+k+'"><div class="ic">'+ic+'</div><div class="bd"><div class="hd">'+hd+'</div><div class="ms">&ldquo;'+esc(e.mission)+'&rdquo; <span style="font-style:normal">('+esc(e.diff)+')</span></div><div class="ft">'+ft+'</div></div><div class="tm">'+tod(e.t,d.multiDay)+'</div></div>'}
function toast(d,e){var tn=teamName(d,e.team);
 if(e.type==1){$('toast').style.setProperty('--k','#69f0ae');$('tk').textContent='MISSION COMPLETE';$('tt').textContent='TEAM '+tn+' +'+e.pts;$('tt').style.color=teamCol(d,e.team);$('ts').textContent=e.agent+(e.other?' & '+e.other:'')+' pulled it off'}
 else if(e.type==2){var sn=teamName(d,e.spot);$('toast').style.setProperty('--k','#ff6e6e');$('tk').textContent='COVER BLOWN';$('tt').textContent='TEAM '+sn+' +'+e.pts;$('tt').style.color=teamCol(d,e.spot);$('ts').textContent='They caught '+e.agent+' from Team '+tn}
 else if(e.type==4){$('toast').style.setProperty('--k','#ffc857');$('tk').textContent='AGENT COMPROMISED';$('tt').textContent='TEAM '+tn+' +'+e.pts;$('tt').style.color=teamCol(d,e.team);$('ts').textContent=e.agent+' got hold of '+e.victim+'\'s card! Team '+teamName(d,e.vteam)+' loses '+e.pts}
 else return;
 $('toast').classList.add('on');clearTimeout(toastT);toastT=setTimeout(function(){$('toast').classList.remove('on')},6000)}
function ranked(d){return d.teams.slice().sort(function(a,b){return b.score-a.score})}
function renderTeams(d){var r=ranked(d),top=Math.max(1,r[0]?r[0].score:1),h='';
 r.forEach(function(t,i){var bump=prevScore[t.name]!=null&&prevScore[t.name]!=t.score;
  h+='<div class="team'+(i==0&&t.score>0?' lead':'')+(bump?' bump':'')+'" style="--c:'+t.color+'"><div class="rank">'+(i+1)+'</div><img class="bdg" src="/badge/'+t.badge+'.webp" alt=""><div class="tn"><b>TEAM '+esc(t.name)+'</b><span>'+t.agents.map(esc).join(' &middot; ')+'</span><em>'+t.done+' COMPLETED &middot; '+t.failed+' FAILED</em></div><div class="score">'+t.score+'</div><div class="bar" style="width:'+(100*t.score/top)+'%"></div></div>';
  prevScore[t.name]=t.score});
 $('teams').innerHTML=h}
function renderOver(d){var r=ranked(d);if(!r.length)return;var top=r[0].score,tied=r.filter(function(t){return t.score==top});
 $('winb').style.display=tied.length>1?'none':'block';
 if(tied.length>1){$('win').textContent="IT'S A TIE!";$('win').style.color='#56c8f5';$('wsc').textContent=tied.map(function(t){return 'Team '+t.name}).join(' & ')+' with '+top+' points'}
 else{$('winb').src='/badge/'+r[0].badge+'.webp';$('winb').style.setProperty('--wc',r[0].color);$('win').textContent='TEAM '+r[0].name+' WINS';$('win').style.color=r[0].color;$('wsc').textContent=top+' points  \u00b7  '+r[0].agents.join(', ')}
 $('final').innerHTML=r.map(function(t,i){return '<div><img src="/badge/'+t.badge+'.webp" alt=""><em>#'+(i+1)+'</em><b style="color:'+t.color+'">'+esc(t.name)+'</b><span>'+t.score+'</span><em>'+t.done+' DONE \u00b7 '+t.failed+' FAILED</em></div>'}).join('');
 var cnt={},spot={};d.events.forEach(function(e){if(e.type==1){cnt[e.agent]=(cnt[e.agent]||0)+1}if(e.type==2){var n=teamName(d,e.spot);spot[n]=(spot[n]||0)+1}});
 var best=null;for(var a in cnt)if(!best||cnt[a]>cnt[best])best=a;var eye=null;for(var s in spot)if(!eye||spot[s]>spot[eye])eye=s;var aw='';
 if(best)aw+='TOP AGENT: <b>'+esc(best).toUpperCase()+'</b> ('+cnt[best]+' MISSION'+(cnt[best]>1?'S':'')+')<br>';
 if(eye)aw+='SHARPEST EYES: <b>TEAM '+esc(eye)+'</b> ('+spot[eye]+' SPY'+(spot[eye]>1?'S':'')+' CAUGHT)<br>';
 aw+='MISSIONS COMPLETED: <b>'+d.events.filter(function(e){return e.type==1}).length+'</b>';$('awards').innerHTML=aw;
 if(!confettiDone){confettiDone=true;var c=r[0].color;for(var i=0;i<120;i++){var p=document.createElement('div');p.className='conf';p.style.left=Math.random()*100+'vw';
  p.style.background=[c,'#56c8f5','#eaf4ff'][i%3];p.style.animationDuration=(3+Math.random()*4)+'s';p.style.animationDelay=Math.random()*3+'s';document.body.appendChild(p);setTimeout(function(x){x.remove()}.bind(null,p),11000)}}}
function render(d){
 $('wait').classList.toggle('on',d.phase==0);
 if(d.phase==0){var ag=[];d.teams.forEach(function(t){t.agents.forEach(function(a){ag.push('<span style="color:'+t.color+'">'+esc(a)+'</span>')})});
  d.unassigned.forEach(function(a){ag.push('<span>'+esc(a)+'</span>')});$('wag').innerHTML=ag.join('');
  $('wsub').textContent=ag.length?ag.length+' agent'+(ag.length>1?'s':'')+' registered so far':'Agents are being registered at Mission Control';confettiDone=false;hideOver=false;lastN=-1;return}
 $('over').classList.toggle('on',d.phase==2&&!hideOver);if(d.phase!=2){hideOver=false;confettiDone=false}
 $('time').innerHTML=d.phase==2?'00:00:00':d.paused?'PAUSED':d.clock==0?'--:--':fmt(d.timeLeft);$('clk').classList.toggle('low',d.phase==1&&!d.paused&&d.timeLeft<=300);
 $('ends').textContent=d.phase==1&&d.endEpoch?endsLabel(d.endEpoch)+(d.clock==1?' (CLOCK ESTIMATED)':''):'';
 d.multiDay=d.events.length>0&&(d.events[d.events.length-1].t-d.events[0].t>43200||new Date(d.events[0].t*1000).toDateString()!=new Date(d.now*1000).toDateString());
 renderTeams(d);
 if(d.eventCount!=lastN||d.rev!==lastRev){lastRev=d.rev;var h='';for(var i=d.events.length-1;i>=0;i--)h+=evHtml(d,d.events[i]);$('feed').innerHTML=h||'<div class="empty">AWAITING FIRST REPORT...</div>';
  if(lastN>=0&&d.eventCount>lastN&&d.events.length)toast(d,d.events[d.events.length-1]);lastN=d.eventCount}
 if(d.phase==2)renderOver(d)}
async function poll(){try{var r=await fetch('/api',{cache:'no-store'});var d=await r.json();$('st').classList.remove('lost');$('st').lastChild.textContent='ONLINE';render(d)}
 catch(e){$('st').classList.add('lost');$('st').lastChild.textContent='SIGNAL LOST'}}
$('over').onclick=function(e){if(e.target.closest('a'))return;hideOver=true;$('over').classList.remove('on')};
poll();setInterval(poll,2000);
</script></body></html>)SPYHTML";
