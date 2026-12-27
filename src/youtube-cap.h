#pragma once
// A video never decodes more than its player shows: YouTube, and the common players of other sites (below). Pure text; tools/dev/m131youtube.py tries it for real.
// « Auto » already follows the player's size most of the time: the script leaves it alone, and only steps in when the
// quality being played is above what the player can show. 4K and more: full screen, on a screen that has the pixels.
// The quality someone picks in YouTube's menu is kept by YouTube in localStorage (« yt-player-quality »), and carried to
// the next videos. While there is one, nothing is touched. Limiting the quality writes the same entry: it is put back
// as it was at once, so it always means « picked by hand ». Storage that cannot be read: nothing is touched either.
// Only a fixed quality is really applied by the player (a range just changes what its menu says): it is let go, back to
// « Auto », as soon as the player can show more or the network stalls, and not fixed again for a minute after a stall.
// Events only, no timer while nothing changes. YouTube's own frames in other sites are covered too.
namespace YouTubeCap {

inline const wchar_t* const Script = LR"JS((()=>{
if(!/(^|\.)youtube(-nocookie)?\.com$/.test(location.hostname)||window.__faeCap)return;
const LEVEL={tiny:144,small:240,medium:360,large:480,hd720:720,hd1080:1080,hd1440:1440,hd2160:2160,hd2880:2880,highres:4320},KEY='yt-player-quality',held=new WeakMap(),seen=new WeakSet();
let on=true,timer=0,calm=0;
const picked=()=>{try{const raw=localStorage.getItem(KEY);if(!raw)return false;const e=JSON.parse(raw);return !(e.expiration<Date.now())&&JSON.parse(e.data).quality>0}catch(_){return true}};
const limit=v=>{const d=devicePixelRatio||1,w=v.clientWidth*d,h=v.clientHeight*d,need=.98*(w<h?Math.max(w,h*9/16):Math.max(h,w*9/16)),
 top=document.fullscreenElement&&Math.min(screen.width,screen.height)*d>=2160*.98?4320:1440,names=Object.keys(LEVEL).filter(q=>LEVEL[q]<=top);
 return need<1?null:names.find(q=>LEVEL[q]>=need)||names[names.length-1]};
const set=(p,q)=>{const raw=localStorage.getItem(KEY);p.setPlaybackQualityRange(q,q);if(raw===null)localStorage.removeItem(KEY);else localStorage.setItem(KEY,raw)};
const check=()=>{timer=0;for(const v of document.querySelectorAll('.html5-video-player video')){
 const p=v.closest('.html5-video-player');if(!p.setPlaybackQualityRange||!p.getPlaybackQuality||!v.videoWidth)continue;
 if(!seen.has(p)){seen.add(p);size.observe(p)}
 if(picked()){held.delete(p);continue}
 const most=on&&limit(v),now=held.get(p);
 if(now&&(!on||most&&LEVEL[most]>LEVEL[now])){held.delete(p);set(p,'auto');continue}
 if(!most||now===most||Date.now()<calm)continue;
 if(now||LEVEL[p.getPlaybackQuality()]>LEVEL[most]){held.set(p,most);set(p,most)}}};
const stalled=e=>{const p=e.target.closest&&e.target.closest('.html5-video-player');if(p&&held.get(p)&&!e.target.seeking&&!picked()){held.delete(p);calm=Date.now()+60000;set(p,'auto')}};
const soon=()=>{if(!timer)timer=setTimeout(check,400)},size=new ResizeObserver(soon);
for(const e of['loadedmetadata','resize','playing'])document.addEventListener(e,soon,true);
document.addEventListener('waiting',stalled,true);
document.addEventListener('fullscreenchange',soon);
window.__faeCap=v=>{on=v;soon()};
})())JS"
// ---- The players of other sites -----------------------------------------------------------------------------------------
// hls.js, dash.js and Shaka each have an option that follows the player's size, the screen's density and full screen, and
// leaves a quality picked by hand alone; it is off unless the site asks. It is turned on as soon as the library's own
// <script> has run (its load event comes before the next script), and what the site sets itself comes after, so it wins.
// Video.js already does it by default. A library packed inside the site's own code is out of reach: nothing changes there.
// dash.js keeps up to a minute ahead once at the best quality it may play, and only thinks again when that is used up: a
// player made larger stayed blurred that long. Limited, it keeps what it keeps at any other quality.
// dash.js alone refuses a quality picked by hand above the limit: the limit goes as soon as one is picked.
// Turned off in Fae: pages opened before keep it until they load again. No timer, one test per script loaded.
LR"JS(;(()=>{
if(window.__faeCap)return;let on=true;const done=new WeakSet();window.__faeCap=v=>{on=v};
const dash=p=>{const own=p.getSettings().streaming.buffer,top=own.bufferTimeAtTopQuality,long=own.bufferTimeAtTopQualityLongForm,usual=own.stableBufferTime||own.bufferTimeDefault||12,
 abr=v=>({streaming:{buffer:{bufferTimeAtTopQuality:v?Math.min(top,usual):top,bufferTimeAtTopQualityLongForm:v?Math.min(long,usual):long},abr:{limitBitrateByPortal:v,usePixelRatioInLimitBitrateByPortal:v}}}),set=p.updateSettings.bind(p);set(abr(true));let free=false;
 const byHand=()=>{if(!free){free=true;set(abr(false))}};
 p.updateSettings=s=>{const auto=s&&s.streaming&&s.streaming.abr&&s.streaming.abr.autoSwitchBitrate;if(auto&&auto.video===false)byHand();const r=set(s);if(auto&&auto.video===true&&free){free=false;set(abr(true))}return r};
 for(const n of['setQualityFor','setRepresentationForTypeByIndex','setRepresentationForTypeById']){const f=p[n];if(typeof f==='function')p[n]=function(type,...a){if(type==='video')byHand();return f.call(this,type,...a)}}};
const shaka=p=>{const c=p.getConfiguration();if(c.abr&&'restrictToElementSize' in c.abr)p.configure({abr:{restrictToElementSize:true}})};
const safe=(f,p)=>{if(on)try{f(p)}catch(_){}return p};
const look=()=>{if(!on)return;
 try{const H=window.Hls;if(H&&H.DefaultConfig&&!done.has(H)){done.add(H);H.DefaultConfig.capLevelToPlayerSize=true}}catch(_){}
 try{const s=window.shaka;if(s&&s.Player&&!done.has(s)){done.add(s);s.Player=new Proxy(s.Player,{construct:(P,a,n)=>safe(shaka,Reflect.construct(P,a,n))})}}catch(_){}
 try{const d=window.dashjs;if(d&&d.MediaPlayer&&!done.has(d)){done.add(d);
  const M=new Proxy(d.MediaPlayer,{apply:(F,self,a)=>{const f=Reflect.apply(F,self,a),make=f.create;if(typeof make==='function')f.create=function(...b){return safe(dash,make.apply(this,b))};return f}});
  const own=Object.getOwnPropertyDescriptor(d,'MediaPlayer');if(own&&(own.writable||own.set))d.MediaPlayer=M;else{const e=Object.create(d,{MediaPlayer:{value:M,enumerable:true,configurable:true,writable:true}});done.add(e);window.dashjs=e}}}catch(_){}};
document.addEventListener('load',e=>{if(e.target&&e.target.tagName==='SCRIPT')look()},true);document.addEventListener('DOMContentLoaded',look);
})())JS";

} // namespace YouTubeCap
