#pragma once
#include <pgmspace.h>

static const char kPage[] PROGMEM = R"html(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>RC display settings</title>
<style>
:root{color-scheme:light dark}
body{font:16px system-ui,sans-serif;max-width:34rem;margin:0 auto;padding:1rem}
h1{font-size:1.4rem}h2{font-size:1.1rem;margin-top:2rem}
label{display:block;margin:.8rem 0}
input,select{font:inherit;box-sizing:border-box;width:100%;padding:.5rem;margin-top:.2rem}
input[type=checkbox]{width:auto;margin:0 .5rem 0 0}
button{font:inherit;padding:.5rem .9rem;margin:.2rem .3rem .2rem 0}
small{display:block;opacity:.7}
.row{display:flex;gap:.5rem;align-items:center;margin:.4rem 0}.row span{flex:1}
#bar{position:sticky;bottom:0;padding:.8rem 0;background:Canvas}
#clubs{max-height:40vh;overflow:auto}
#pics img{width:96px;height:72px;object-fit:contain;background:#000}#pics .row{flex-wrap:wrap}#pics .row span{min-width:10rem}
#preview{display:block;width:320px;max-width:100%;border:1px solid;box-sizing:border-box}
#clubs button{display:block;width:100%;margin:.2rem 0;text-align:left}
[hidden]{display:none}
</style></head><body>
<h1>RC display settings</h1>
<label>Profile<select id="active"></select></label>
<button id="add">Add a copy</button><button id="del">Delete</button>
<div id="profile">
<label>Name<input data-k="name" maxlength="30"></label>
<label>Race data from<select data-k="source"><option value="rc-results">RC-Results</option><option value="rctc">RCTC</option></select></label>
<div data-for="rc-results">
<div id="pick"><label>Club<input id="club" type="search" placeholder="Type part of its name" autocomplete="off"></label>
<small id="clubnote" role="status"></small><div id="clubs"></div></div>
<details><summary>Advanced</summary>
<label>Club number<input data-k="venueId" type="number" min="0"><small>The number after venueId= in the club's address on rc-results.com, for when the list of clubs can't be read</small></label>
<label>Meeting number<input data-k="meetingId" type="number" min="0"><small>0 finds today's meeting</small></label>
<label>Test address<input data-k="siteUrl" placeholder="Empty for the real site" autocapitalize="off"><small>Only for trying the display with a mock race day</small></label></details>
</div>
<div data-for="rctc">
<label>RCTC address<input data-k="rctcUrl" placeholder="http://192.168.1.50:8080" autocapitalize="off"><small>Shown on RCTC's About page</small></label>
<details><summary>Advanced</summary>
<label>Event number<input data-k="eventId" type="number" min="0"><small>0 follows the event that is on</small></label></details>
</div>
<h2>Screens</h2><div id="views"></div>
<label><input data-k="followRace" type="checkbox">Go to the live race while one is on</label>
<label><input data-k="logoInBreaks" type="checkbox">Show the logo in breaks<small>logo.jpg from the microSD card, and logo2.jpg to logo4.jpg in turn, when no race is on or about to start. Tap it to see your races</small></label>
<label>Seconds on each screen<input data-k="dwellSec" type="number" min="3" max="600"></label>
<label>Drivers listed<input data-k="rows" type="number" min="0" max="30"><small>0 shows as many as fit. Qualifying turns a page after this many</small></label>
</div>
<h2>Display</h2>
<label>Your name<input data-g="racer" maxlength="40" autocomplete="off"><small>Your full name, as the race lists show it. My races uses it to find when you race next</small></label>
<label>Your transponder numbers<input data-g="transponders" maxlength="80" autocomplete="off"><small>With a comma between them. My races warns you if the race lists have another one for you. RC-Results only</small></label>
<p><small id="log" role="status"></small></p>
<div data-for="rc-results"><button id="find">Find me in the heat lists</button><div id="found" role="status"></div></div>
<label>Brightness<input data-g="brightness" type="range" min="5" max="100"></label>
<label>Race light<input data-g="led" type="range" min="0" max="100"><small>The LED on the back: amber with one race before yours, red when you're next, green while you race. All the way left is off</small></label>
<label><input data-g="invertColours" type="checkbox">Invert the colours<small>Tick this if the screen looks like a photo negative</small></label>
<label><input data-g="upsideDown" type="checkbox">Turn the picture upside down</label>
<label><input data-g="analogueClock" type="checkbox">Analogue clock<small>The Clock screen shows a dial</small></label>
<label><input data-g="twelveHour" type="checkbox">12-hour time<small>Such as 8:41 pm, on every screen</small></label>
<label>Time zone<select data-g="timeZone"></select></label><p><small id="time"></small></p>
<h2>Pictures</h2>
<small>On the microSD card in the display. These are changed at once, without Save. Any photo or logo will do: it is made to fit first</small>
<div id="pics"><p>Looking at the card</p></div><button id="again" hidden>Look again</button><input id="photo" type="file" accept="image/*" hidden>
<div id="editor"><div id="edit" hidden>
<canvas id="preview" width="320" height="240" role="img" aria-label="How it will look on the display"></canvas>
<label>Size<select id="fit"><option value="above">Whole, above any messages</option><option value="all">Whole, as large as it goes</option><option value="fill">Fill the screen, cutting the edges</option></select></label>
<label>Background<select id="back"><option value="#000">Black</option><option value="#fff">White</option></select></label>
<button id="send">Send to the display</button><button id="drop">Cancel</button></div>
<small id="picmsg" role="status"></small></div>
<h2>This page</h2>
<label>The display's name<input data-g="hostName" maxlength="24" autocapitalize="off" autocomplete="off"><small>This page is at http://<span id="host"></span>.local. Give each display its own name if there are several on the same WiFi</small></label>
<label>PIN for changing settings<input id="pin" inputmode="numeric" maxlength="8" autocomplete="off" placeholder="4 to 8 digits"><small id="pinnote"></small></label>
<button id="nopin">Remove the PIN</button>
<h2>WiFi networks</h2><div id="nets"></div>
<div class="row"><input id="ssid" placeholder="Network name" autocapitalize="off"><input id="pass" type="password" placeholder="Password"><button id="addnet">Add</button></div>
<h2>Backup</h2>
<button id="export">Download settings</button><button id="import">Load settings</button><input id="file" type="file" accept=".json" hidden>
<small>The download leaves out WiFi passwords and the PIN.</small>
<div id="bar"><label id="ask" hidden>PIN<input id="given" type="password" inputmode="numeric" maxlength="8" autocomplete="off"></label><button id="save">Save</button> <span id="msg" role="status"></span></div>
<script>
const $=s=>document.querySelector(s),all=s=>[...document.querySelectorAll(s)];
const NAMES={'my-races':'My races','now-next':'Now and next','live':'Live race','last-result':'Last result','qualifying':'Qualifying','next-drivers':'Next drivers','clock':'Clock','weather':'Weather','picture':'Picture'};
// As in lib/core/src/config.cpp.
const ZONES={'Europe/London':'UK, Ireland, Portugal','Europe/Berlin':'Germany, France, Spain, Italy and the rest of Central Europe','Europe/Helsinki':'Finland, Greece, Romania and the rest of Eastern Europe'};
const WEATHER='Temperature with a graph, humidity and pressure, from a sensor on the stand. Skipped without one';
const PICTURE='picture.jpg from the microSD card, or logo.jpg. Skipped without one';
// The screens each source has the data for, as in lib/core/src/config.cpp, and what they show with it.
const SHOWS={
  'rc-results':{'my-races':'When you race next, the race on now and those listed after it',live:'Laps, best laps, gaps and time raced','now-next':'Class and round on track, time raced, number of the next race. Between races, the next class and a countdown',
    'last-result':'Laps, best laps and gaps',qualifying:'Points and best runs, after each race',
    'next-drivers':'Who is in the next race, with car numbers',clock:'Time and date',weather:WEATHER,picture:PICTURE},
  rctc:{'my-races':'Whether you are in this race or the next one. The later races too if RCTC\'s public data API is on',live:'Laps, last laps, gaps and time left, and when the race is stopped','now-next':'Class and round on track and next, time left',
    'last-result':'Laps, best laps and gaps',qualifying:'Points and best laps, live during a heat if ranked on points',
    'next-drivers':'Who is in the next race, in grid order',clock:'Time and date',weather:WEATHER,picture:PICTURE}};
// What a settings file may leave out. The same as in lib/core/src/config.h.
const PROFILE={name:'New profile',source:'rc-results',venueId:0,meetingId:0,siteUrl:'',rctcUrl:'',eventId:0,
  views:['now-next','last-result','clock'],followRace:true,logoInBreaks:true,dwellSec:10,rows:0};
let c,seen;
// Fills in the gaps, and brings a file from before the settings had a version up to date.
function complete(n){
  if(!Array.isArray(n?.profiles)||!n.profiles.length)throw Error('no profiles');
  const active=n.profiles[n.active]?n.active:0;
  const {racer='',transponders,brightness=n.profiles[active].brightness??80,led=50,upsideDown=!!n.upsideDown,invertColours=!!n.invertColours,analogueClock=false,twelveHour=false,timeZone,hostName='rc-display',pin,pinSet}=n.display??{};
  return {version:2,display:{racer,transponders:String(transponders??''),brightness,led,upsideDown,invertColours,analogueClock,twelveHour,timeZone:ZONES[timeZone]?timeZone:'Europe/London',hostName,...(pin!==undefined&&{pin}),...(pinSet&&{pinSet})},networks:n.networks??[],active,
    profiles:n.profiles.map(q=>{const r={...structuredClone(PROFILE),...q};delete r.brightness;
      if(!SHOWS[r.source])r.source=PROFILE.source;
      r.views=Array.isArray(r.views)?r.views.filter(v=>NAMES[v]):[];if(!r.views.length)r.views=[...PROFILE.views];return r})};
}
const p=()=>c.profiles[c.active];
const el=(tag,text,click)=>{const e=document.createElement(tag);e.textContent=text;if(click)e.onclick=click;return e};
function row(box,text,...buttons){const r=el('div','');r.className='row';r.append(el('span',text),...buttons);box.append(r);return r}
const show=(i,v)=>i.type=='checkbox'?i.checked=v:i.value=v;
const read=i=>i.type=='checkbox'?i.checked:i.type=='number'||i.type=='range'?+i.value:i.value;
function labels(){
  $('#active').replaceChildren(...c.profiles.map((q,i)=>new Option(q.name,i,false,i==c.active)));
  all('[data-for]').forEach(d=>d.hidden=d.dataset.for!=p().source);
  closeClubs();
}
function pinNote(){
  const {pin:chosen,pinSet}=c.display;
  $('#pinnote').textContent=(chosen?'Press Save to use it':chosen===''?'Press Save to remove it':pinSet?'There is one. Type another to change it':'Without one, anyone on this WiFi can change the settings')+'. The touch menu never asks for it';
  $('#nopin').hidden=!pinSet||chosen==='';
}
// Not called after typing in a field: that would replace a button in the lists while it is being clicked.
function draw(){
  labels();
  $('#del').disabled=c.profiles.length<2;
  all('[data-k]').forEach(i=>show(i,p()[i.dataset.k]));
  all('[data-g]').forEach(i=>show(i,c.display[i.dataset.g]));
  // What is hidden there should not come as a surprise.
  all('details').forEach(d=>{if([...d.querySelectorAll('input:not([data-k=venueId])')].some(i=>i.value!=''&&i.value!='0'))d.open=true});
  $('#host').textContent=c.display.hostName;
  $('#pin').value=c.display.pin??'';pinNote();
  // Screens this source can't show stay in the profile, unseen, for when the source is changed back.
  const box=$('#views'),on=p().views,can=SHOWS[p().source],shown=[...on.keys()].filter(k=>can[on[k]]);box.replaceChildren();
  const add=(v,text,...buttons)=>row(box,text,...buttons).firstChild.append(el('small',can[v]));
  shown.forEach((k,i)=>{const v=on[k];
    const up=el('button','Up',()=>{on.splice(shown[i-1],0,...on.splice(k,1));draw()});up.disabled=!i;
    const off=el('button','Remove',()=>{on.splice(k,1);draw()});off.disabled=shown.length<2;add(v,(i+1)+'. '+NAMES[v],up,off)});
  Object.keys(can).filter(v=>!on.includes(v)).forEach(v=>add(v,NAMES[v],el('button','Add',()=>{on.push(v);draw()})));
  const nets=$('#nets');nets.replaceChildren();
  c.networks.forEach((n,i)=>row(nets,n.ssid,el('button','Forget',()=>{c.networks.splice(i,1);draw()})));
}
all('[data-k]').forEach(i=>i.onchange=()=>{p()[i.dataset.k]=read(i);i.dataset.k=='source'?draw():labels()});
all('[data-g]').forEach(i=>i.onchange=()=>c.display[i.dataset.g]=read(i));
$('[data-g=timeZone]').append(...Object.entries(ZONES).map(([id,name])=>new Option(name,id)));
$('#pin').onchange=e=>{const v=e.target.value.trim();v?c.display.pin=v:delete c.display.pin;pinNote()};
$('#nopin').onclick=()=>{c.display.pin='';draw()};
// The display looks things up on RC-Results for the page. It is asked again until it has the answer.
async function answer(ask){for(let i=0;;i++){
  const r=await ask();if(!r.ok)throw Error(await r.text());
  const a=await r.json();if(a.done)return a;
  if(i>60)throw Error('RC-Results is taking too long. Try again later');
  await new Promise(f=>setTimeout(f,700))}}
let clubs=[],lookup,loading=false,tried=false,shown='';  // shown: the Club box when nobody is typing in it
const clubName=id=>clubs.find(o=>o.id==id)?.name;
const plain=t=>t.normalize('NFD').replace(/[\u0300-\u036f]/g,'').toLowerCase();
// Shows the profile's club, dropping whatever was typed to look for another.
function closeClubs(){
  const id=p().venueId;$('#clubs').replaceChildren();
  $('#club').placeholder='Type part of its name';$('#club').value=shown=clubName(id)??(id>0?'Club number '+id:'');
  if(clubs.length)$('#clubnote').textContent=id>0&&!clubName(id)?'That number is not in the list on RC-Results':'';
  if(p().source=='rc-results'&&!tried)lookup=loadClubs();
}
async function loadClubs(){
  if(loading)return;
  loading=tried=true;$('#clubnote').textContent='Getting the list of clubs';
  try{const a=await answer(()=>fetch('/api/clubs'));if(a.problem)throw Error(a.problem);
    clubs=a.clubs.sort((a,b)=>a.name.localeCompare(b.name));
    document.activeElement==$('#club')?listClubs():closeClubs()}
  catch(e){$('#clubnote').textContent='No list of clubs: '+e.message+'. Tap Club to try again, or use its number under Advanced';$('[data-for=rc-results] details').open=true}
  loading=false;
}
function listClubs(){
  if(!clubs.length)return;
  const words=plain($('#club').value).split(/\s+/),found=clubs.filter(o=>words.every(w=>plain(o.name).includes(w)));
  $('#clubnote').textContent=found.length?'Tap your club, then press Save':'No club with that name on RC-Results';
  $('#clubs').replaceChildren(...found.map(o=>el('button',o.name,()=>pickClub(o))));
}
function pickClub(o){
  const q=p(),old=clubName(q.venueId);
  // A name nobody has chosen follows the club, and the meeting that was set is another club's.
  if([PROFILE.name,old,old+' copy'].includes(q.name))q.name=o.name;
  if(q.venueId!=o.id)q.meetingId=0;
  q.venueId=o.id;clearFound();draw();
}
// Emptied, so that typing doesn't add to the name in it. Also on a click, as it can keep the focus after a choice.
$('#club').onfocus=$('#club').onclick=()=>{const i=$('#club');
  if(i.value&&i.value==shown){i.value='';i.placeholder=shown}
  clubs.length?listClubs():loadClubs()};
$('#club').oninput=()=>listClubs();
$('#club').onkeydown=e=>{const b=$('#clubs').children;if(e.key=='Enter'&&b.length==1)b[0].click()};
const leaveClubs=to=>{if($('#clubs').children.length||document.activeElement==$('#club'))$('#pick').contains(to)||closeClubs()};
document.addEventListener('click',e=>leaveClubs(e.target),true);
$('#pick').addEventListener('focusout',e=>e.relatedTarget&&leaveClubs(e.relatedTarget));
// The racer's own numbers, to tick in the heat lists of the club's last meetings.
const numbers=()=>c.display.transponders.match(/\d+/g)??[];
// The words of a name in any order, as sameName in lib/core/src/text.cpp has them.
const key=n=>n.normalize('NFD').replace(/['\u0300-\u036f]/g,'').toLowerCase().split(/[^a-z0-9]+/).filter(w=>w).sort().join(' ');
const clearFound=()=>$('#found').replaceChildren();
function choices(drivers,note){
  $('#found').replaceChildren(el('small',drivers.length?'Tick the ones that are you, then press Save':'Nobody with that name in the last heat lists. Try just your surname'),...(note?[el('small',note)]:[]),...drivers.map(d=>{
    const box=el('input',''),l=el('label',''),n=''+d.transponder;box.type='checkbox';
    box.checked=key(d.name)==key(c.display.racer)&&(!d.transponder||numbers().includes(n));
    box.onchange=()=>{
      const g=c.display;  // another one after a save
      // Numbers ticked for somebody with another name aren't this racer's.
      const others=box.checked&&key(d.name)!=key(g.racer)?drivers.filter(o=>key(o.name)!=key(d.name)).map(o=>''+o.transponder):[];
      const left=numbers().filter(o=>o!=n&&!others.includes(o));
      if(box.checked){g.racer=d.name;if(d.transponder)left.push(n)}
      g.transponders=left.join(', ');draw();choices(drivers,note)};
    l.append(box,d.name+', '+(d.transponder?'transponder '+n:'no transponder listed'),el('small',d.class));return l}));
}
$('#find').onclick=async()=>{
  const say=t=>$('#found').replaceChildren(el('small',t)),name=c.display.racer.trim(),q=new URLSearchParams({name,venue:p().venueId,meeting:p().meetingId});
  if(!name)return say('Type your name first');
  $('#find').disabled=true;say('Looking through the last heat lists');
  try{const a=await answer(()=>fetch('/api/drivers?'+q));a.problem?say(a.problem):choices(a.drivers,a.note)}
  catch(e){say(e.message)}
  $('#find').disabled=false};
$('#active').onchange=e=>{c.active=+e.target.value;clearFound();draw()};
$('#add').onclick=()=>{c.profiles.push({...structuredClone(p()),name:p().name+' copy'});c.active=c.profiles.length-1;draw()};
$('#del').onclick=()=>{c.profiles.splice(c.active,1);c.active=0;draw()};
$('#addnet').onclick=()=>{const s=$('#ssid').value;if(!s)return;c.networks=c.networks.filter(n=>n.ssid!=s);
  c.networks.push({ssid:s,password:$('#pass').value});$('#ssid').value=$('#pass').value='';draw()};
$('#export').onclick=()=>{const a=el('a','');const copy=structuredClone(c);copy.networks.forEach(n=>delete n.password);delete copy.display.pin;delete copy.display.pinSet;
  a.href=URL.createObjectURL(new Blob([JSON.stringify(copy,null,2)],{type:'application/json'}));a.download='rc-display.json';a.click()};
$('#import').onclick=()=>$('#file').click();
$('#file').onchange=async e=>{try{const file=JSON.parse(await e.target.files[0].text()),n=complete(file),g=c.display;
  // A downloaded file has no WiFi passwords, so keep this display's networks and take only ones that can work.
  const extra=n.networks.filter(w=>w.password!==undefined);
  // The name and PIN are this display's own, and an older file has no time zone.
  delete n.display.pin;delete n.display.pinSet;
  Object.assign(n.display,{hostName:g.hostName},g.pin!==undefined&&{pin:g.pin},g.pinSet&&{pinSet:true},!file.display?.timeZone&&{timeZone:g.timeZone});
  n.networks=[...c.networks.filter(k=>!extra.some(w=>w.ssid==k.ssid)),...extra];c=n;clearFound();draw();$('#msg').textContent='Loaded. Press Save to use it.'}catch{$('#msg').textContent="That isn't a settings file"}e.target.value=''};
async function current(){const r=await fetch('/api/config');if(!r.ok)throw Error('the display did not answer');return r.text()}
let pin='';  // the one to change settings with
function use(text){seen=text;c=complete(JSON.parse(text));draw()}
// Asks for the PIN when the display wants it.
async function change(url,method,type,body){
  if($('#given').value)pin=$('#given').value;
  const r=await fetch(url,{method,headers:{...(type&&{'Content-Type':type}),...(pin&&{'X-Pin':pin})},body});
  if(r.status==401){pin=$('#given').value='';$('#ask').hidden=false;$('#given').focus()}
  if(!r.ok)throw Error(await r.text());
  $('#given').value='';$('#ask').hidden=true;return r.text()}
$('#save').onclick=async()=>{const old=JSON.parse(seen??'{}').display?.hostName;$('#msg').textContent='Saving';try{
  const next=c.display.pin;if(next&&!/^\d{4,8}$/.test(next))throw Error('the PIN needs 4 to 8 digits');
  const now=await current();
  if(now!=seen){seen=now;throw Error('the settings were changed on the display. Reload the page to see them, or press Save again to replace them.')}
  use(await change('/api/config','PUT','application/json',JSON.stringify(c)));
  if(next!==undefined)pin=next;
  const name=c.display.hostName;
  $('#msg').textContent=name==old?'Saved':'Saved. This page is now at http://'+name+'.local'}
  catch(e){$('#msg').textContent='Not saved: '+e.message}};
// The names the display looks for on the card, as in src/pictures.cpp.
const PICTURES={'logo.jpg':['Logo','At start-up and in breaks'],'logo2.jpg':['Second logo','In breaks, in turn'],'logo3.jpg':['Third logo','In breaks, in turn'],
  'logo4.jpg':['Fourth logo','In breaks, in turn'],'picture.jpg':['Picture','On the Picture screen, such as a track map. Without one it shows the logo']};
// drawn and picks tell the last list and the last chosen file from those before. thumbs: the small pictures, by name.
let photo,slot,working=false,drawn=0,picks=0,thumbs={};
const picSay=t=>$('#picmsg').textContent=t,wait=ms=>new Promise(f=>setTimeout(f,ms));
// One change at a time.
function work(on){working=on;all('#pics button,#edit button').forEach(b=>b.disabled=on)}
// The card is busy now and then, as when the display is short of memory for a moment.
async function patiently(ask){for(let i=0;;i++)try{return await ask()}catch(e){if(i>4||!e.message.startsWith('Busy'))throw e;await wait(1000)}}
async function listPictures(){
  const run=++drawn;$('#again').hidden=true;
  let a;try{a=await patiently(async()=>{const r=await fetch('/api/pictures');if(!r.ok)throw Error('The display did not answer');
    const a=await r.json();if(a.problem)throw Error(a.problem);return a})}
  catch(e){a={problem:e instanceof TypeError?'The display did not answer':e.message,pictures:[]}}
  if(run!=drawn)return;
  const box=$('#pics'),editor=$('#editor'),there=n=>a.pictures.find(q=>q.name==n);
  $('#again').hidden=!a.problem;$('#pics').after(editor);box.replaceChildren();
  if(a.problem){$('#edit').hidden=true;return box.append(el('p',a.problem))}
  // One empty place for a logo is enough.
  const names=Object.keys(PICTURES),free=names.find(n=>n!='picture.jpg'&&!there(n));
  for(const n of names.filter(n=>there(n)||n==free||n=='picture.jpg')){
    const [title,about]=PICTURES[n],has=there(n);
    const r=row(box,title,el('button',has?'Replace':'Choose',()=>{slot=n;$('#photo').value='';$('#photo').click()}),...(has?[el('button','Delete',()=>remove(n))]:[]));
    r.dataset.name=n;r.firstChild.append(el('small',about),el('small',has?n+', '+Math.ceil(has.size/1024)+' KB':'None yet'));
    if(n==slot)r.after(editor);
  }
  work(working);thumbnails(a.pictures,run);
}
async function thumbnails(pictures,run){
  // One at a time: the display answers one after the other. A large one was copied to the card by hand.
  for(const q of pictures.filter(q=>q.size<=1e6)){
    try{const jpg=await patiently(async()=>{const r=await fetch('/api/pictures/'+q.name);if(!r.ok)throw Error(await r.text());return r.blob()});
      if(run!=drawn)return;
      const i=new Image();i.alt='';URL.revokeObjectURL(thumbs[q.name]);i.src=thumbs[q.name]=URL.createObjectURL(jpg);
      $('#pics [data-name="'+q.name+'"]').prepend(i)}catch{}
    if(run!=drawn)return;
  }
}
async function remove(n){
  if(!confirm('Delete '+PICTURES[n][0].toLowerCase()+' from the card?'))return;
  slot=n;$('#edit').hidden=true;picSay('Deleting');work(true);
  try{await patiently(()=>change('/api/pictures/'+n,'DELETE'));await listPictures();picSay('Deleted')}catch(e){picSay('Not deleted: '+e.message)}
  work(false);
}
// Black or white, whichever suits what is see-through or what the picture has in its corners.
function background(){
  const g=Object.assign(document.createElement('canvas'),{width:64,height:48}).getContext('2d');g.drawImage(photo,0,0,64,48);
  const d=g.getImageData(0,0,64,48).data,light=i=>(d[i]*3+d[i+1]*6+d[i+2])/10;
  let clear=0,solid=0,sum=0;for(let i=0;i<d.length;i+=4)if(d[i+3]<128)clear++;else{solid++;sum+=light(i)}
  if(clear>30)return solid&&sum/solid<110?'#fff':'#000';
  return [0,63,47*64,48*64-1].every(i=>light(i*4)>235)?'#fff':'#000';
}
function preview(){
  const g=$('#preview').getContext('2d'),fit=$('#fit').value,W=320,H=fit=='above'?218:240;
  let from=photo,w=photo.naturalWidth||W,h=photo.naturalHeight||H;
  const zoom=(fit=='fill'?Math.max:Math.min)(W/w,H/h),tw=Math.round(w*zoom),th=Math.round(h*zoom);
  // By halves, as some browsers skip pixels when they shrink a photo a lot in one go.
  while(w>2*tw&&h>2*th){const half=document.createElement('canvas');half.width=w=Math.ceil(w/2);half.height=h=Math.ceil(h/2);
    half.getContext('2d').drawImage(from,0,0,w,h);from=half}
  g.fillStyle=$('#back').value;g.fillRect(0,0,W,240);g.imageSmoothingQuality='high';
  g.drawImage(from,Math.round((W-tw)/2),Math.round((H-th)/2),tw,th);
}
$('#photo').onchange=async e=>{
  const file=e.target.files[0],pick=++picks;if(!file)return;
  $('#edit').hidden=true;$('#pics [data-name="'+slot+'"]')?.after($('#editor'));picSay('Opening it');
  const i=new Image(),url=URL.createObjectURL(file);
  try{await new Promise((ok,no)=>{i.onload=ok;i.onerror=no;i.src=url});if(pick!=picks)return;photo=i;
    // One that is already the size of the screen was made for it.
    $('#fit').value=slot=='picture.jpg'||i.naturalWidth==320&&i.naturalHeight==240?'all':'above';$('#back').value=background();preview();$('#edit').hidden=false;picSay('')}
  catch{if(pick==picks)picSay("This browser can't open that file. Try a JPG or PNG")}
  finally{URL.revokeObjectURL(url)}};
$('#fit').onchange=$('#back').onchange=preview;
$('#drop').onclick=()=>{$('#edit').hidden=true;picSay('')};
$('#again').onclick=listPictures;
$('#send').onclick=async()=>{
  const n=slot;work(true);picSay('Sending');
  try{const jpg=await new Promise(f=>$('#preview').toBlob(f,'image/jpeg',.92));
    await patiently(()=>change('/api/pictures/'+n,'PUT','image/jpeg',jpg));$('#edit').hidden=true;await listPictures();picSay('Sent. It is on the card now')}
  catch(e){picSay('Not sent: '+e.message)}
  work(false)};
const showLog=()=>fetch('/api/race-log').then(async r=>{if(r.ok)$('#log').textContent=await r.text()}).catch(()=>{});
showLog();setInterval(showLog,30000);
// Gives the display this device's time, which it takes only if it has none, and says what it goes by.
const FROM={internet:'from the internet','race data':'from the race data',phone:"from a phone or computer with this page open, as it can't reach the internet"};
async function showTime(){let text='';
  try{const r=await fetch('/api/time',{method:'PUT',headers:{'Content-Type':'application/json'},body:JSON.stringify({time:Math.floor(Date.now()/1000)})});
    if(r.ok){const a=await r.json(),timeZone=JSON.parse(seen).display.timeZone;
      text=a.time?'It is '+new Date(a.time*1000).toLocaleTimeString('en-GB',{hour:'2-digit',minute:'2-digit',timeZone})+' on the display'+(FROM[a.from]?', '+FROM[a.from]:''):'The display has no time yet'}}catch{}
  $('#time').textContent=text;setTimeout(showTime,30000)}
// The card has to wait until the display has read the clubs, as it hasn't the memory for both.
current().then(use).then(()=>{showTime();Promise.race([lookup,wait(15000)]).then(listPictures)}).catch(()=>$('#msg').textContent='The display did not answer');
</script></body></html>
)html";
