#pragma once
// Reading mode: the page's own article, alone, in Fae's colours. Nothing is fetched and nothing leaves the
// machine: a script picks the element that holds the most running text, copies its paragraphs, titles, lists, quotes,
// pictures and tables (tags made again one by one: no attribute, style or script of the page comes along) into a closed
// shadow root over the page. The page underneath is left as it was. src/fae-tools.h drives it.
#include <string>
#include "design-system.h"

namespace Reader {
// Answers « on », « off » or « none » (too little text to read). `c`: the colours and the words, a JSON object.
inline const wchar_t* const Script = LR"JS(((C)=>{const K=Symbol.for('fae.lecture');if(window[K]){window[K]();return 'off'}
const bad='nav,aside,footer,form,script,style,noscript,template,iframe,object,button,input,select,textarea,svg,canvas,video,audio,[role=navigation],[role=complementary],[role=search],[aria-hidden=true],.infobox,.infobox_v2,.infobox_v3,.navbox,.toc,.mw-editsection,.reference,.hatnote,.bandeau-container,.homonymie,.noprint';
const own=new Map();let all=0;for(const p of [...document.querySelectorAll('p')].slice(0,5000)){if(p.closest(bad)||!p.getClientRects().length)continue;const n=p.textContent.trim().length;if(n<40)continue;all+=n;let e=p.parentElement,w=n;for(let i=0;e&&i<8;i++,e=e.parentElement){own.set(e,(own.get(e)||0)+n)}}
if(all<500)return 'none';let best=null;for(const [e,n] of own)if(e!==document.documentElement&&n>=all*.6&&(!best||best.contains(e)))best=e;best=best||document.body;
const keep={A:1,B:1,STRONG:1,I:1,EM:1,CODE:1,SUB:1,SUP:1,BR:1,LI:1,UL:1,OL:1,DL:1,DT:1,DD:1,P:1,BLOCKQUOTE:1,PRE:1,H2:1,H3:1,H4:1,FIGURE:1,FIGCAPTION:1,Q:1,CITE:1,MARK:1,TABLE:1,THEAD:1,TBODY:1,TR:1,TD:1,TH:1,CAPTION:1},pix=new Set();
const safe=u=>{try{const x=new URL(u,document.baseURI);return /^https?:$/.test(x.protocol)?x.href:''}catch(_){return ''}};
const picture=(e,to)=>{const u=safe(e.currentSrc||e.src);if(!u||pix.has(u)||e.naturalWidth<120||e.naturalHeight<80)return;pix.add(u);const i=document.createElement('img');i.src=u;i.alt=e.alt||'';i.decoding='async';to.append(i)};
const copy=(from,to,deep)=>{for(const n of from.childNodes){if(n.nodeType===3){if(n.nodeValue.trim()||deep)to.append(n.nodeValue);continue}if(n.nodeType!==1||n.matches(bad)||(!n.getClientRects().length&&n.tagName!=='BR'))continue;let t=n.tagName;if(t==='IMG'){picture(n,to);continue}if(t==='H1')t='H2';if(t==='H5'||t==='H6')t='H4';
if(!keep[t]){const block=!deep&&[...n.childNodes].some(c=>c.nodeType===3&&c.nodeValue.trim().length>30)&&!n.querySelector('p,div,ul,section');if(block){const p=document.createElement('p');copy(n,p,true);to.append(p)}else copy(n,to,deep);continue}
const x=document.createElement(t);if(t==='A'){const u=safe(n.href);if(u)x.href=u}if(t==='TD'||t==='TH'){if(n.colSpan>1)x.colSpan=n.colSpan;if(n.rowSpan>1)x.rowSpan=n.rowSpan}copy(n,x,true);if(t==='BR'||x.childNodes.length)to.append(x)}};
const body=document.createElement('div');copy(best,body,false);
const h1=[...document.querySelectorAll('h1')].find(h=>h.textContent.trim()&&h.getClientRects().length),title=(h1?h1.textContent:document.title).trim(),words=body.textContent.trim().split(/\s+/).length;
const first=body.querySelector('h2');if(first&&first.textContent.trim()===title)first.remove();
const host=document.createElement('div');host.setAttribute('popover','manual');host.style.cssText='all:initial;position:fixed;inset:0;width:100vw;height:100vh;max-width:none;max-height:none;margin:0;padding:0;border:0;z-index:2147483647;overflow:hidden;background:'+C.piece;
const root=host.attachShadow({mode:'closed'}),css=new CSSStyleSheet();
css.replaceSync(`*{box-sizing:border-box}.p{position:absolute;inset:0;overflow:auto;background:${C.piece};color:${C.text};font:var(--s,19px)/1.65 FaeLecture,Geist,"Segoe UI",sans-serif;scrollbar-color:${C.press} transparent;outline:none}
.t{position:sticky;top:0;display:flex;justify-content:flex-end;gap:8px;padding:14px 16px;pointer-events:none;height:0;z-index:2}.t button{pointer-events:auto;height:34px;min-width:34px;padding:0 12px;border:0;border-radius:${C.rc};background:${C.hollow};color:${C.text};font:500 14px/34px FaeLecture,Geist,"Segoe UI",sans-serif;cursor:pointer}.t button:hover{background:${C.hover}}.t button:active{background:${C.press}}.t button:focus-visible,a:focus-visible{outline:2px solid ${C.lavender};outline-offset:2px}
article{max-width:680px;margin:0 auto;padding:72px 24px 120px;overflow-wrap:break-word}h1{font:400 clamp(34px,5vw,52px)/1.08 FaeTitre,"Instrument Serif",Georgia,serif;margin:0 0 10px;text-wrap:balance}.i{color:${C.label};font-size:14px;margin:0 0 36px}
h2,h3,h4{line-height:1.3;margin:1.8em 0 .5em;font-weight:600}h2{font:400 1.6em/1.2 FaeTitre,"Instrument Serif",Georgia,serif}b,strong,th{font-weight:600}h3{font-size:1.1em}h4{font-size:1em}p,ul,ol,dl{margin:0 0 1.1em}li{margin:.3em 0}a{color:${C.lavender};text-decoration-thickness:1px;text-underline-offset:3px}
blockquote{margin:1.4em 0;padding:14px 18px;border-radius:${C.rf};background:${C.hollow}}blockquote>:last-child{margin-bottom:0}pre{overflow:auto;padding:14px 16px;border-radius:${C.rf};background:${C.hollow};font:14px/1.5 Consolas,monospace}code{font:.88em Consolas,monospace}figure{margin:1.6em 0}img{display:block;max-width:100%;height:auto;margin:0 auto;border-radius:${C.rf}}p img{margin:1em auto}figcaption,caption{color:${C.label};font-size:14px;line-height:1.45;margin-top:8px;text-align:left}
table{display:block;overflow-x:auto;border-collapse:collapse;font-size:.85em;margin:0 0 1.2em}td,th{padding:6px 10px;border-bottom:1px solid ${C.line};text-align:left;vertical-align:top}`);root.adoptedStyleSheets=[css];
const page=document.createElement('div');page.className='p';page.tabIndex=-1;page.setAttribute('role','document');page.setAttribute('aria-label',C.name);const bar=document.createElement('div');bar.className='t';
let size=19;const button=(s,label,f)=>{const b=document.createElement('button');b.textContent=s;b.setAttribute('aria-label',label);b.title=label;b.onclick=f;bar.append(b)},zoom=d=>{size=Math.min(27,Math.max(15,size+d));page.style.setProperty('--s',size+'px')};
button('A\u2212',C.smaller,()=>zoom(-2));button('A+',C.larger,()=>zoom(2));button(C.leave,C.leave,()=>close());
const article=document.createElement('article'),h=document.createElement('h1'),info=document.createElement('p');article.lang=document.documentElement.lang;h.textContent=title;info.className='i';info.textContent=location.hostname.replace(/^www\./,'')+', '+C.minutes.replace('{0}',Math.max(1,Math.round(words/220)));article.append(h,info,...body.childNodes);page.append(bar,article);root.append(page);
const fonts=[];for(const [name,data,weight] of [['FaeLecture',C.sans,'400'],['FaeLecture',C.bold,'600'],['FaeTitre',C.serif,'400']])if(data)try{const s=atob(data.slice(data.indexOf(',')+1)),b=new Uint8Array(s.length);for(let i=0;i<s.length;i++)b[i]=s.charCodeAt(i);const f=new FontFace(name,b,{weight});document.fonts.add(f);fonts.push(f)}catch(_){}
const was=document.activeElement,scroll=document.documentElement.style.overflow,keys=e=>{if(e.key==='Escape'){e.preventDefault();e.stopImmediatePropagation();close()}};
function close(){delete window[K];removeEventListener('keydown',keys,true);host.remove();document.documentElement.style.overflow=scroll;fonts.forEach(f=>document.fonts.delete(f));try{was&&was.focus({preventScroll:true})}catch(_){}}
Object.defineProperty(window,K,{configurable:true,value:close});document.documentElement.append(host);document.documentElement.style.overflow='hidden';try{host.showPopover()}catch(_){}addEventListener('keydown',keys,true);page.focus({preventScroll:true});return 'on'}))JS";
inline std::wstring Css(NativeChrome::Design::Rgb c) { wchar_t b[8]; swprintf(b, 8, L"#%02X%02X%02X", static_cast<int>(std::lround(c.r * 255)), static_cast<int>(std::lround(c.g * 255)), static_cast<int>(std::lround(c.b * 255))); return b; }
}  // namespace Reader
