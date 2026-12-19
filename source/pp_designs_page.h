// ============================================================================
// ACNH Power Pockets - the page that makes a custom design, served by the console on the
// local network while "Receive a design" is open (pp::ReceiveServer::setPage).
//
// Draw (32x32, 15 colours + transparent, the game's colour sliders), open an .acnh / .nhd
// file (680 bytes, the game's own layout) or a New Leaf .acnl, read a QR code from a
// photo (jsQR, stored on the SD card as jsQR.txt, served as /jsqr.js, loaded only then), or turn a picture
// into a design. It posts the 680 bytes in base64 to /send with the code. It knows
// nothing of the save: the console checks the design and keeps it in its designs folder.
// The New Leaf palette table comes from ACPatterns (Thulinma/ACNLPatternTool, WTFPL).
// ============================================================================
#pragma once

#include "pp_page_style.h"

namespace pp {

static const char* const DESIGN_PAGE = R"DPAGE(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="color-scheme" content="light dark">
<title>Send a design · Power Pockets</title>
<style>
)DPAGE" PP_PAGE_CSS R"DPAGE(.src{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin:0 0 14px}
.src button,.tools button,.ghost2{padding:10px 8px;border:2px solid var(--ink2);border-radius:10px;background:var(--alt);cursor:pointer;font-size:15px;color:var(--strong)}
.src button:active,.tools button:active{background:var(--sunk)}
.ed{display:flex;flex-direction:column;align-items:center;gap:10px}
#cv{width:100%;max-width:384px;aspect-ratio:1;touch-action:none;image-rendering:pixelated;border:3px solid var(--edge);border-radius:6px;background:#fff;cursor:crosshair}
.tools{display:flex;flex-wrap:wrap;gap:6px;justify-content:center}
.tools button{padding:7px 10px;font-size:14px}
.tools button[aria-pressed=true]{background:var(--btn);border-color:var(--btn);color:var(--btnink)}
.pal{display:grid;grid-template-columns:repeat(8,1fr);gap:6px;width:100%;max-width:384px}
.pal button{aspect-ratio:1;border:2px solid var(--edge);border-radius:8px;cursor:pointer;padding:0}
.pal button[aria-pressed=true]{outline:3px solid var(--amber);outline-offset:2px}
.clear,.chk{background:repeating-conic-gradient(#ccc 0 25%,#fff 0 50%) 0 0/12px 12px}
.ce{width:100%;max-width:384px;padding:12px;border-radius:12px;background:var(--alt)}
.ce label{display:flex;align-items:center;gap:8px;font-size:14px;margin:4px 0}
.ce label span{width:84px;flex:none}
.ce input[type=range]{flex:1}
.ce output{width:28px;text-align:right;font-variant-numeric:tabular-nums}
#hex{width:7.5em;padding:6px 8px;background:var(--field);border:2px solid var(--ink2);border-radius:8px;font-size:15px;color:var(--strong)}
#nm{width:100%;max-width:384px;padding:11px 12px;background:var(--field);border:2px solid var(--ink2);border-radius:10px;font-size:16px;color:var(--strong)}
.pv{display:flex;align-items:center;gap:12px;width:100%;max-width:384px;font-size:14px;color:var(--ink2)}
#pv{width:64px;height:64px;image-rendering:pixelated;border:2px solid var(--edge);border-radius:4px}
.row2{display:flex;gap:8px;margin-top:10px}
.row2 .ghost2{flex:1}
</style></head><body>
<main>
<header><img src="/icon.png" alt="" onerror="this.remove()"><div><h1>Send a design</h1><p>to Power Pockets on your Switch</p></div></header>
<div class="in">
<p class="lead">Draw a custom design, or bring one, then put it on your island flag or in My Designs from the console.</p>
<ol>
<li><h2><label for="code">Type the code shown on the console</label></h2>
<input id="code" inputmode="numeric" autocomplete="one-time-code" maxlength="4" placeholder="····" aria-describedby="codehint">
<p class="hint" id="codehint">4 digits, on the Receive screen.</p></li>
<li><h2>Make the design</h2>
<div class="src">
<button type="button" id="bnew">New design</button>
<button type="button" id="bqr">Scan a QR code</button>
<button type="button" id="bfile">Open a file</button>
<button type="button" id="bimg">From a picture</button>
</div>
<input class="sr" id="fqr" type="file" accept="image/*" tabindex="-1" aria-hidden="true">
<input class="sr" id="ffile" type="file" accept=".acnh,.nhd,.acnl,application/octet-stream" tabindex="-1" aria-hidden="true">
<input class="sr" id="fimg" type="file" accept="image/*" tabindex="-1" aria-hidden="true">
<div class="ed">
<canvas id="cv" width="384" height="384" aria-label="Design, 32 by 32 pixels"></canvas>
<div class="tools" role="toolbar" aria-label="Tools">
<button type="button" id="tpen" aria-pressed="true">Pen</button>
<button type="button" id="tfill" aria-pressed="false">Fill</button>
<button type="button" id="tpick" aria-pressed="false">Pick</button>
<button type="button" id="tmir" aria-pressed="false">Mirror</button>
<button type="button" id="tundo">Undo</button>
<button type="button" id="tredo">Redo</button>
<button type="button" id="tgrid" aria-pressed="true">Grid</button>
</div>
<div class="pal" id="pal" role="group" aria-label="Colours"></div>
<div class="ce" id="ce">
<label><span>Hue</span><input type="range" id="sh" min="0" max="29"><output id="oh"></output></label>
<label><span>Vividness</span><input type="range" id="ss" min="0" max="14"><output id="os"></output></label>
<label><span>Brightness</span><input type="range" id="sv" min="0" max="14"><output id="ov"></output></label>
<label><span>Colour</span><input id="hex" maxlength="7" spellcheck="false" autocomplete="off"></label>
<p class="hint">The sliders are the game's own (30 hues, 15 vividness, 15 brightness).</p>
</div>
<input id="nm" maxlength="20" placeholder="Design name" aria-label="Design name" autocomplete="off">
<div class="pv"><canvas id="pv" width="32" height="32"></canvas><span>Real size. The last swatch is transparent: on the flag it shows the cloth.</span></div>
</div></li>
<li><h2>Send it</h2><button id="send" type="button">Send to the console</button>
<div class="row2"><button class="ghost2" id="dl" type="button">Save as .acnh</button></div></li>
</ol>
<div id="out" role="status" aria-live="polite" hidden><i></i><div><b id="otitle"></b><p id="omsg"></p></div></div>
<p class="safe"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><path d="M12 3 4 6v6c0 4.5 3.4 8 8 9 4.6-1 8-4.5 8-9V6z"/><path d="m8.5 12 2.5 2.5 4.5-5"/></svg><span>This page comes from your Switch, on your own network. Nothing goes through the internet. The design waits on the console: nothing changes in your save until you put it somewhere and apply.</span></p>
</div>
</main>
<footer><img src="/author.png" alt="" width="48" height="48" onerror="this.outerHTML='<span class=av aria-hidden=true>C</span>'">
<p>Made by chatelp · <a class="gh" href="https://github.com/chatelp/ACNH-Power-Pockets">ACNH Power Pockets</a>
<small>Find it useful? A star on GitHub is always appreciated.</small></p></footer>
<script>
'use strict';
const $=s=>document.getElementById(s),code=$('code'),cv=$('cv'),cx=cv.getContext('2d'),pv=$('pv'),px2=pv.getContext('2d'),out=$('out'),btn=$('send');
const W=32,N=1024,CLR=15,SZ=680;
// ACNL palette (159 used entries of 256), from ACPatterns (WTFPL): QR codes made for New Leaf.
const ACNL='FFEEFFFF99AAEE5599FF66AAFF0066BB4477CC0055990033552233FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFBBCCFF7777DD3210FF5544FF0000CC6666BB4444BB0000882222FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFEEEEEEDDCDBBFFCD66DD6622FFAA22FF6600BB8855DD4400BB4400663210FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFDDDDDDFFEEDDFFDDCCFFCDAAFFBB88FFAA88DD8866BB6644995533884422FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFCCCDCCFFCDFFEE88FFCC66DDBB88CCCC00FF9966998800AA550077330044FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFBBBBBBFFBBFFFF99FFDD22BBFF55EEFF00CC885577BB0099880066550044FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFAAAAAADDBB99CCAA77774433AA7744993200773222552200331000221000FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF999999FFFFCCFFFF77DDDD22FFFF00FFDD00CCAA00999900887700555500FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF888888DDBBFFBB99EE6632CC9955FF6600FF554488440099220066221033FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF777777BBBBFF8899FF3332AA3355EE0000FF3332880000AA101066000022FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF66666699EEBB66CD7722661044AA33008833557755225500103222002210FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF555555DDFFBBCCFF8888AA55AADD8888FF00AABB9966BB00559900336600FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF444444BBDDFF77CDFF3355996699FF1077FF4477AA224477002277001044FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF333233AAFFFF55FFFF0088BB55BBCC00CDFF4499AA006688004455002233FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF222222CCFFEEAAEEDD33CDAA55EEBB00FFCC77AAAA00AA99008877004433FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF000000AAFFAA77FF7766DD4400FF0022DD2255BB5500BB00008800224422FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF';
let px=new Uint8Array(N).fill(CLR),pal=[],cur=0,tool='pen',mirror=false,grid=true,tmpl=null,undo=[],redo=[];
// The game's colour sliders, as ACPatterns measured them: hue 0-29, vividness and brightness 0-14.
function sl2rgb(h,s,v){s=6.68*s/100;v=(7.843+5.85*v)/100;const C=v*s,hh=h/5,X=C*(1-Math.abs(hh%2-1));let r,g,b;r=g=b=v-C;
 if(hh<1){r+=C;g+=X}else if(hh<2){r+=X;g+=C}else if(hh<3){g+=C;b+=X}else if(hh<4){g+=X;b+=C}else if(hh<5){r+=X;b+=C}else{r+=C;b+=X}
 return [r,g,b].map(x=>Math.round(x*255));}
function rgb2sl(r,g,b){r/=255;g/=255;b/=255;const M=Math.max(r,g,b),m=Math.min(r,g,b),C=M-m;let h=0;
 if(C){h=M==r?((g-b)/C)%6:M==g?(b-r)/C+2:(r-g)/C+4;if(h<0)h+=6}
 const s=M?C/M*100:0,v=M*100,k=(x,a,b)=>Math.max(a,Math.min(b,Math.round(x)));
 return [k(h*5,0,29),k(s/6.68,0,14),k((v-7.843)/5.85,0,14)];}
const hex=c=>'#'+c.map(x=>x.toString(16).padStart(2,'0')).join('').toUpperCase();
function defaults(){pal=[];const H=[0,0,2,4,6,9,13,17,20,23,26,0,0,0,0],S=[0,14,14,14,14,14,14,14,14,14,14,0,0,0,7],V=[14,10,12,13,14,12,11,12,12,10,11,10,6,0,9];
 for(let i=0;i<15;i++)pal.push(sl2rgb(H[i],S[i],V[i]));}
function show(ok,msg,focus){out.className=ok?'ok':'err';$('otitle').textContent=ok?'Sent':'Not sent';$('omsg').textContent=msg;out.hidden=false;
 if(focus)focus.focus();else out.scrollIntoView({block:'nearest',behavior:'smooth'});}
function note(ok,title,msg){show(ok,msg);$('otitle').textContent=title;}
// ---- drawing ----
function draw(){const c=cv.width/W;
 for(let y=0;y<W;y++)for(let x=0;x<W;x++){const v=px[y*W+x];
  if(v==CLR){cx.fillStyle=((x+y)&1)?'#ddd':'#fff';cx.fillRect(x*c,y*c,c,c)}else{cx.fillStyle=hex(pal[v]);cx.fillRect(x*c,y*c,c,c)}}
 if(grid){cx.strokeStyle='rgba(0,0,0,.18)';cx.lineWidth=1;cx.beginPath();for(let i=1;i<W;i++){cx.moveTo(i*c+.5,0);cx.lineTo(i*c+.5,cv.height);cx.moveTo(0,i*c+.5);cx.lineTo(cv.width,i*c+.5)}cx.stroke();
  cx.strokeStyle='rgba(0,0,0,.35)';cx.beginPath();cx.moveTo(16*c+.5,0);cx.lineTo(16*c+.5,cv.height);cx.moveTo(0,16*c+.5);cx.lineTo(cv.width,16*c+.5);cx.stroke();}
 const im=px2.createImageData(W,W);for(let i=0;i<N;i++){const v=px[i];if(v==CLR)continue;const p=pal[v];im.data.set([p[0],p[1],p[2],255],i*4)}px2.clearRect(0,0,W,W);px2.putImageData(im,0,0);}
function paintPal(){const el=$('pal');el.innerHTML='';
 for(let i=0;i<16;i++){const b=document.createElement('button');b.type='button';b.setAttribute('aria-pressed',i==cur);
  if(i==CLR){b.className='clear';b.setAttribute('aria-label','Transparent')}else{b.style.background=hex(pal[i]);b.setAttribute('aria-label','Colour '+(i+1))}
  b.onclick=()=>{cur=i;paintPal();editor()};el.appendChild(b);}}
function editor(){const ce=$('ce');ce.hidden=cur==CLR;if(cur==CLR)return;const s=rgb2sl(...pal[cur]);
 $('sh').value=s[0];$('ss').value=s[1];$('sv').value=s[2];$('oh').value=s[0]+1;$('os').value=s[1]+1;$('ov').value=s[2]+1;$('hex').value=hex(pal[cur]);}
function save(){undo.push([px.slice(),pal.map(c=>c.slice())]);if(undo.length>60)undo.shift();redo=[];}
function restore(a,b){b.push([px.slice(),pal.map(c=>c.slice())]);const s=a.pop();px=s[0];pal=s[1];paintPal();editor();draw();}
function slide(){if(cur==CLR)return;const h=+$('sh').value,s=+$('ss').value,v=+$('sv').value;pal[cur]=sl2rgb(h,s,v);
 $('oh').value=h+1;$('os').value=s+1;$('ov').value=v+1;$('hex').value=hex(pal[cur]);paintPal();draw();}
let sliding=false;['sh','ss','sv'].forEach(id=>{$(id).addEventListener('pointerdown',()=>{if(!sliding){save();sliding=true}});$(id).addEventListener('change',()=>{sliding=false});$(id).oninput=()=>{if(!sliding){save();sliding=true}slide()}});
$('hex').onchange=()=>{const m=/^#?([0-9a-f]{6})$/i.exec($('hex').value.trim());if(!m||cur==CLR){editor();return}save();const n=parseInt(m[1],16);pal[cur]=[n>>16,(n>>8)&255,n&255];paintPal();editor();draw();};
function setPx(x,y,v){if(x<0||y<0||x>=W||y>=W)return;px[y*W+x]=v;if(mirror)px[y*W+(W-1-x)]=v;}
function fill(x,y,v){const t=px[y*W+x];if(t==v)return;const st=[[x,y]];while(st.length){const[a,b]=st.pop();if(a<0||b<0||a>=W||b>=W||px[b*W+a]!=t)continue;px[b*W+a]=v;st.push([a+1,b],[a-1,b],[a,b+1],[a,b-1])}}
function cell(e){const r=cv.getBoundingClientRect();return[Math.floor((e.clientX-r.left)/r.width*W),Math.floor((e.clientY-r.top)/r.height*W)];}
let down=false,last=null;
function line(a,b,v){let[x0,y0]=a;const[x1,y1]=b,dx=Math.abs(x1-x0),dy=-Math.abs(y1-y0),sx=x0<x1?1:-1,sy=y0<y1?1:-1;let er=dx+dy;
 for(;;){setPx(x0,y0,v);if(x0==x1&&y0==y1)break;const e2=2*er;if(e2>=dy){er+=dy;x0+=sx}if(e2<=dx){er+=dx;y0+=sy}}}
cv.addEventListener('pointerdown',e=>{e.preventDefault();cv.setPointerCapture(e.pointerId);const c=cell(e);
 if(tool=='pick'){cur=px[c[1]*W+c[0]];paintPal();editor();setTool('pen');return}
 save();if(tool=='fill'){fill(c[0],c[1],cur);if(mirror)fill(W-1-c[0],c[1],cur);draw();return}
 down=true;last=c;setPx(c[0],c[1],cur);draw();});
cv.addEventListener('pointermove',e=>{if(!down)return;const c=cell(e);line(last,c,cur);last=c;draw();});
['pointerup','pointercancel'].forEach(t=>cv.addEventListener(t,()=>{down=false}));
function setTool(t){tool=t;[['tpen','pen'],['tfill','fill'],['tpick','pick']].forEach(([id,n])=>$(id).setAttribute('aria-pressed',n==t));}
$('tpen').onclick=()=>setTool('pen');$('tfill').onclick=()=>setTool('fill');$('tpick').onclick=()=>setTool('pick');
$('tmir').onclick=()=>{mirror=!mirror;$('tmir').setAttribute('aria-pressed',mirror)};
$('tgrid').onclick=()=>{grid=!grid;$('tgrid').setAttribute('aria-pressed',grid);draw()};
$('tundo').onclick=()=>{if(undo.length)restore(undo,redo)};$('tredo').onclick=()=>{if(redo.length)restore(redo,undo)};
// ---- the 680 bytes (.acnh, NHSE .nhd: the game's own layout) ----
const u16=(b,o,n)=>{let s='';for(let i=0;i<n;i++){const c=b[o+2*i]|b[o+2*i+1]<<8;if(!c)break;s+=String.fromCharCode(c)}return s};
function load(b){tmpl=b.slice();$('nm').value=u16(b,0x10,20);pal=[];for(let i=0;i<15;i++)pal.push([b[0x78+i*3],b[0x79+i*3],b[0x7A+i*3]]);
 for(let i=0;i<N;i++){const v=b[0xA5+(i>>1)];px[i]=i&1?v>>4:v&15}undo=[];redo=[];cur=0;paintPal();editor();draw();}
function bytes(){const b=tmpl?tmpl.slice():new Uint8Array(SZ);if(!tmpl)b[4]=9;
 const nm=$('nm').value.slice(0,20);for(let i=0;i<40;i++)b[0x10+i]=0;for(let i=0;i<nm.length;i++){const c=nm.charCodeAt(i);b[0x10+2*i]=c&255;b[0x11+2*i]=c>>8}
 for(let i=0;i<15;i++)b.set(pal[i],0x78+i*3);
 for(let i=0;i<N;i+=2)b[0xA5+(i>>1)]=(px[i]&15)|(px[i+1]&15)<<4;
 const clear=px.includes(CLR);b[0x70]=clear?2:0;b[0x71]=0xEE;b[0x72]=0;b[0x73]=0;b[0x2A5]=b[0x2A6]=b[0x2A7]=0;return b;}
// New Leaf designs (QR codes, .acnl): 620 bytes, palette indexes into its 256-entry table.
function fromAcnl(a){const b=new Uint8Array(SZ);b[4]=9;
 for(let i=0;i<40;i++)b[0x10+i]=a[i];
 for(let i=0;i<15;i++){const k=a[0x58+i],h=ACNL.substr(k*6,6);b[0x78+i*3]=parseInt(h.substr(0,2),16);b[0x79+i*3]=parseInt(h.substr(2,2),16);b[0x7A+i*3]=parseInt(h.substr(4,2),16)}
 b.set(a.subarray(0x6C,0x6C+512),0xA5);return b;}
function take(a,what){
 if(a.length==SZ){load(a);return true}
 if(a.length==620){load(fromAcnl(a));return true}
 if(a.length==2216||a.length==2160)return note(false,'Not loaded','This is a PRO design. Only normal designs (32×32) can be sent for now.'),false;
 if(a.length==540)return note(false,'Not loaded','This QR code is one of the four of a PRO design. Only normal designs (one QR code) can be sent for now.'),false;
 note(false,'Not loaded',what=='qr'?'This QR code is not a design.':'This file is not a design: a design file is an .acnh or .nhd file of 680 bytes.');return false;}
// ---- sources ----
$('bnew').onclick=()=>{if(undo.length&&!confirm('Start a new design? The current one is lost.'))return;tmpl=null;defaults();px.fill(CLR);$('nm').value='';undo=[];redo=[];cur=0;paintPal();editor();draw();out.hidden=true;};
$('bfile').onclick=()=>$('ffile').click();$('bqr').onclick=()=>$('fqr').click();$('bimg').onclick=()=>$('fimg').click();
$('ffile').onchange=async()=>{const f=$('ffile').files[0];$('ffile').value='';if(!f)return;if(f.size>4096)return note(false,'Not loaded','This file is not a design: a design file is an .acnh or .nhd file of 680 bytes.');
 if(take(new Uint8Array(await f.arrayBuffer()),'file')){out.hidden=true;if(!$('nm').value)$('nm').value=f.name.replace(/\.[^.]*$/,'').slice(0,20)}};
function image(f){return new Promise((ok,ko)=>{const u=URL.createObjectURL(f),i=new Image();i.onload=()=>{URL.revokeObjectURL(u);ok(i)};i.onerror=()=>{URL.revokeObjectURL(u);ko()};i.src=u})}
let qrLib=null;
function jsqr(){return qrLib||(qrLib=new Promise((ok,ko)=>{const s=document.createElement('script');s.src='/jsqr.js';s.onload=()=>window.jsQR?ok(window.jsQR):ko();s.onerror=()=>{qrLib=null;ko()};document.head.appendChild(s)}))}
$('fqr').onchange=async()=>{const f=$('fqr').files[0];$('fqr').value='';if(!f)return;let dec,img;
 try{dec=await jsqr()}catch(_){return note(false,'Not loaded','The QR code reader is missing on the console: copy jsQR.txt from the release zip into the app folder of the SD card.')}
 try{img=await image(f)}catch(_){return note(false,'Not loaded','This picture can\'t be opened.')}
 const c=document.createElement('canvas'),g=c.getContext('2d',{willReadFrequently:true});let r=null;
 for(const max of [1000,1600,600,2400]){const k=Math.min(1,max/Math.max(img.width,img.height));c.width=Math.round(img.width*k);c.height=Math.round(img.height*k);g.drawImage(img,0,0,c.width,c.height);
  const d=g.getImageData(0,0,c.width,c.height);r=dec(d.data,c.width,c.height,{inversionAttempts:'attemptBoth'});if(r&&r.binaryData&&r.binaryData.length)break;r=null}
 if(!r)return note(false,'Not loaded','No QR code found in this picture. Take it again closer, straight on and sharp.');
 if(take(Uint8Array.from(r.binaryData),'qr'))note(true,'QR code read','"'+($('nm').value||'Design')+'" is in the editor. Check it, then send it.');};
// A picture: centred square, 32×32, at most 15 colours (median cut), transparency kept.
function quant(rgb,k){let boxes=[rgb];while(boxes.length<k){let bi=-1,bw=0,bc=0;
  boxes.forEach((b,i)=>{if(b.length<2)return;for(let c=0;c<3;c++){let lo=255,hi=0;for(const p of b){lo=Math.min(lo,p[c]);hi=Math.max(hi,p[c])}if(hi-lo>bw){bw=hi-lo;bi=i;bc=c}}});
  if(bi<0||bw==0)break;const b=boxes[bi].sort((p,q)=>p[bc]-q[bc]),m=b.length>>1;boxes.splice(bi,1,b.slice(0,m),b.slice(m));}
 return boxes.map(b=>{const s=[0,0,0];for(const p of b)for(let c=0;c<3;c++)s[c]+=p[c];return s.map(x=>Math.round(x/b.length))});}
$('fimg').onchange=async()=>{const f=$('fimg').files[0];$('fimg').value='';if(!f)return;let img;
 try{img=await image(f)}catch(_){return note(false,'Not loaded','This picture can\'t be opened.')}
 const c=document.createElement('canvas');c.width=c.height=W;const g=c.getContext('2d',{willReadFrequently:true}),s=Math.min(img.width,img.height);
 g.imageSmoothingQuality='high';g.drawImage(img,(img.width-s)/2,(img.height-s)/2,s,s,0,0,W,W);const d=g.getImageData(0,0,W,W).data,op=[];
 for(let i=0;i<N;i++)if(d[i*4+3]>=128)op.push([d[i*4],d[i*4+1],d[i*4+2]]);
 save();const p=op.length?quant(op,15):[];pal=[];for(let i=0;i<15;i++)pal.push(p[i]||[255,255,255]);
 for(let i=0;i<N;i++){if(d[i*4+3]<128){px[i]=CLR;continue}let bi=0,bd=1e9;for(let j=0;j<p.length;j++){const e=(d[i*4]-p[j][0])**2+(d[i*4+1]-p[j][1])**2+(d[i*4+2]-p[j][2])**2;if(e<bd){bd=e;bi=j}}px[i]=bi}
 tmpl=null;if(!$('nm').value)$('nm').value=f.name.replace(/\.[^.]*$/,'').slice(0,20);cur=0;paintPal();editor();draw();out.hidden=true;};
// ---- send / save ----
code.oninput=()=>{code.value=code.value.replace(/\D/g,'').slice(0,4)};
function b64(b){let s='';for(const x of b)s+=String.fromCharCode(x);return btoa(s)}
btn.onclick=async()=>{const c=code.value;
 if(!/^\d{4}$/.test(c))return show(false,'Type the 4-digit code shown on the console.',code);
 if(!$('nm').value.trim())return show(false,'Give the design a name.',$('nm'));
 btn.disabled=true;btn.textContent='Sending…';
 try{const r=await fetch('/send',{method:'POST',headers:{'X-Code':c,'Content-Type':'text/plain'},body:b64(bytes())});
  let j;try{j=await r.json()}catch(_){j={ok:false,message:'The console sent an unexpected answer ('+r.status+').'}}
  show(!!j.ok,String(j.message||''));
 }catch(_){show(false,'The console did not answer. Check that the Receive screen is still open.')}
 btn.disabled=false;btn.textContent='Send to the console';};
$('dl').onclick=()=>{const a=document.createElement('a'),u=URL.createObjectURL(new Blob([bytes()],{type:'application/octet-stream'}));
 a.href=u;a.download=($('nm').value.trim().replace(/[\\/:*?"<>|]/g,'')||'design')+'.acnh';document.body.appendChild(a);a.click();a.remove();setTimeout(()=>URL.revokeObjectURL(u),1000);};
defaults();paintPal();editor();draw();
</script></body></html>
)DPAGE";

} // namespace pp
