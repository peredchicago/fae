#pragma once
// YouTube never decodes more than its player shows. Pure text; tools/dev/m131youtube.py tries it for real.
// « Auto » already follows the player's size most of the time: the script leaves it alone, and only steps in when the
// quality being played is above what the player can show. 4K and more: full screen, on a screen that has the pixels.
// The quality someone picks in YouTube's menu is kept by YouTube in localStorage (« yt-player-quality »), and carried to
// the next videos. While there is one, nothing is touched. Limiting the quality writes the same entry: it is put back
// as it was at once, so it always means « picked by hand ». Storage that cannot be read: nothing is touched either.
// Only a fixed quality is really applied by the player (a range just changes what its menu says): it is let go, back to
// « Auto », as soon as the player can show more or the network stalls, and not fixed again for a minute after a stall.
// Events only, no timer while nothing changes. Other sites: one test of the host, nothing else.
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
})())JS";

} // namespace YouTubeCap
