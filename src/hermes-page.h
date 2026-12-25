#pragma once
// « Pont Hermès »: what runs in the pages Hermès drives, in an isolated world of its own (the page's
// scripts neither see nor change it), and in the empty page that runs its scripts. Written for Fae.
//
// HermesPageLib evaluates to an object kept for the document's life:
//   read({from,max})      the page as compact text; what can be acted on carries a mark « @N »
//   aim(target)           where to click it (brought into view, checked not to be covered)
//   fill(target, value)   sets a field, a list, a box
//   focus(target)         gives it the page's focus (before a key)
//   check({text,gone,selector,url})   the conditions of `wait`
// A mark belongs to one element: the same one keeps its number from a reading to the next, and a number is never given
// again (`base`: the first number this document may use, kept by the host across documents). A target is a mark, or the
// visible name of the thing (« Envoyer »).
const wchar_t* const HermesPageLib=LR"JS((()=>{
const ids=new WeakMap(),els=new Map();let next=1;
const tag=e=>e.localName||'';
// Only Fae writes « [@ » : the page's own is changed to « (@ » (whatever it hides between the two). Fae's is a private
// sign (`O`) until the text leaves (`seal`), so a name that holds « [@12 … » passes for no mark.
const O='\ue0fa',own=s=>s.replaceAll(O,'').replace(/[[\uff3b\u27e6\u3010\u2045](?=[\s\p{Cf}\p{Mn}]*[@\uff20\ufe6b])/gu,'('),seal=s=>own(s.replaceAll(O+'@','\ue0fb')).replaceAll('\ue0fb','[@');
const clean=s=>own(String(s??'').toWellFormed().replace(/[\ue0fa\ue0fb]/g,'').replace(/[\s\u200b\ufeff]+/g,' ').trim());
const cut=(s,n)=>s.length>n?s.slice(0,n-1).toWellFormed()+'…':s;
const fold=s=>clean(s).normalize('NFD').replace(/[\u0300-\u036f]/g,'').replace(/[’]/g,"'").toLowerCase();
const css=e=>getComputedStyle(e);
const shown=e=>e.checkVisibility()?css(e).visibility==='visible':false;
const clear=e=>!e.checkVisibility({opacityProperty:true}); // there, but at opacity 0: nobody reads it
const mark=e=>{let n=ids.get(e);if(!n){n=next++;ids.set(e,n);els.set(n,new WeakRef(e))}return n};
const kidsOf=e=>{if(e.shadowRoot)return e.shadowRoot.childNodes;if(tag(e)==='slot'){const a=e.assignedNodes();if(a.length)return a}return e.childNodes};
const frameDoc=e=>{try{return e.contentDocument}catch{return null}};
const fields=['checkbox','radio','switch'],textRoles=['textbox','searchbox','combobox','spinbutton'];
const kind=(e,cursor)=>{
  const t=tag(e),r=(e.getAttribute('role')||'').split(' ')[0];
  if(t==='input'){const y=e.type;return y==='hidden'?'':y==='checkbox'?'case':y==='radio'?'option':y==='file'?'fichier':['submit','button','reset','image'].includes(y)?'bouton':'champ'}
  if(t==='textarea')return'champ';if(t==='select')return'liste';if(t==='button'||t==='summary')return'bouton';
  if(e.isContentEditable&&!(e.parentElement&&e.parentElement.isContentEditable))return'champ';
  if(r==='checkbox'||r==='switch')return'case';if(r==='radio')return'option';if(textRoles.includes(r)&&t!=='div')return'champ';
  if(r==='button')return'bouton';if((t==='a'||t==='area')&&e.hasAttribute('href')||r==='link')return'lien';
  if(['tab','menuitem','menuitemcheckbox','menuitemradio','option','treeitem','combobox'].includes(r))return'choix';
  if(e.hasAttribute('onclick')||cursor)return'cliquable';return''};
const control=e=>['input','select','textarea','button'].includes(tag(e));
const words=(n,skip)=>{ // the visible text of a node, without its controls
  if(n.nodeType===3)return n.parentElement&&css(n.parentElement).visibility!=='visible'?'':n.data;if(n.nodeType!==1&&n.nodeType!==11)return'';
  if(n.nodeType===1){const t=tag(n);if(['script','style','noscript','template','option'].includes(t)||skip&&n!==skip&&control(n))return'';
    const s=css(n);if(s.display==='none'||n!==skip&&s.opacity==='0')return'';if(t==='img')return' '+(n.alt||'')+' ';if(t==='svg'){const s=n.querySelector('title');return s?' '+s.textContent+' ':''}if(n.getAttribute('aria-label')&&n!==skip)return' '+n.getAttribute('aria-label')+' '}
  let s='';for(const c of n.nodeType===1?kidsOf(n):n.childNodes)s+=words(c,skip);return n.nodeType===1&&!css(n).display.startsWith('inline')?' '+s+' ':s};
const nameOf=e=>{
  const by=e.getAttribute('aria-labelledby');if(by){const root=e.getRootNode();const s=clean(by.split(/\s+/).map(i=>root.getElementById?.(i)?.textContent||'').join(' '));if(s)return s}
  const a=clean(e.getAttribute('aria-label'));if(a)return a;
  if(e.labels&&e.labels.length&&tag(e)!=='button'){const s=clean([...e.labels].map(l=>words(l,l)).join(' '));if(s)return s}
  const t=tag(e);if(t==='input'&&['submit','button','reset'].includes(e.type))return clean(e.value)||(e.type==='submit'?'Envoyer':'');
  if(t==='input'&&e.type==='image')return clean(e.alt);
  if(!['input','select','textarea'].includes(t)&&!e.isContentEditable){const s=clean(words(e,e));if(s)return s}
  return clean(e.getAttribute('placeholder')||e.getAttribute('title')||e.getAttribute('name')||e.id||'')};
// A field is secret once it was seen as a password (the page's « eye » turns it into text), by what it says it holds,
// or by its name.
const hush=new WeakSet(),look=e=>{if(tag(e)==='input'&&e.type==='password')hush.add(e)};
const secret=e=>{look(e);return hush.has(e)||['input','textarea'].includes(tag(e))&&((e.getAttribute('autocomplete')||'').toLowerCase().split(/\s+/).some(w=>/^(cc-number|cc-csc|cc-exp|cc-exp-month|cc-exp-year|one-time-code|current-password|new-password)$/.test(w))||
  /passw|mot.?de.?passe|(^|[^a-z])(mdp|pwd|cvv2?|cvc2?|csc|otp|iban)([^a-z]|$)|card.?num|num.{0,6}carte/i.test(`${e.name||''} ${e.id}`))};
const describe=(e,k)=>{
  const t=tag(e),n=cut(nameOf(e),200);let s=`${O}@${mark(e)} ${k}`;
  if(k==='champ'&&t==='input'&&e.type!=='text')s+=' '+(e.type==='password'?'mot de passe':e.type);
  if(n)s+=` « ${n} »`;
  if(k==='case'||k==='option')s+=(t==='input'?e.checked:e.getAttribute('aria-checked')==='true')?' [x]':' [ ]';
  if(k==='champ'){const v=e.isContentEditable?clean(e.innerText):t==='input'||t==='textarea'?e.value:clean(e.innerText);if(v)s+=secret(e)?' = ••••':` = « ${cut(clean(v),300)} »`}
  if(k==='liste'){const o=[...e.options].map(x=>clean(x.label||x.text)),c=[...e.selectedOptions].map(x=>clean(x.label||x.text)).join(', ');s+=` = « ${c} » (${o.slice(0,12).join(' | ')}${o.length>12?` | … ${o.length} choix`:''})`}
  if(k==='fichier')s+=' (à passer à l’utilisateur)';
  if(e.required||e.getAttribute('aria-required')==='true')s+=' requis';
  if(e.getAttribute('aria-invalid')==='true')s+=' invalide';
  if(e.matches(':disabled')||e.getAttribute('aria-disabled')==='true')s+=' désactivé';else if(e.readOnly)s+=' lecture seule';
  const x=e.getAttribute('aria-expanded');if(x)s+=x==='true'?' ouvert':' fermé';
  if(e.getAttribute('aria-selected')==='true')s+=' choisi';if(clear(e))s+=' transparent';
  return s+']'};
const acts='a[href],button,input,select,textarea,summary,[role=button],[role=link],[contenteditable]';
const pointer=(e,s)=>s.cursor==='pointer'&&e.parentElement&&css(e.parentElement).cursor!=='pointer'&&!e.closest('label');
const text=()=>{
  const out=[];let line='';
  const flush=()=>{const s=line.replace(/[\s\u200b\ufeff]+/g,' ').replace(/^( ?\|)+ | (\| ?)+$/g,'').trim();line='';if(s&&!/^([-|#]| )+$/.test(s))out.push(seal(s.toWellFormed()))};
  let dim=false; // under something transparent: its controls are said (a styled box often hides the real one), its text is not
  const walk=n=>{
    if(n.nodeType===3){if(!dim)line+=n.data.replace(/[\ue0fa\ue0fb]/g,'');return}if(n.nodeType!==1)return;
    const t=tag(n);if(['script','style','noscript','template','svg','head','option'].includes(t))return;
    const s=css(n),through=s.display==='contents'||t==='slot';if(s.display==='none'||!through&&!n.checkVisibility())return;
    if(t==='br'){flush();return}
    if(!dim&&!through&&clear(n)){dim=true;try{walk(n)}finally{dim=false}return}
    const hidden=s.visibility!=='visible';
    if(t==='iframe'||t==='frame'){const d=frameDoc(n);flush();if(d&&d.body){out.push('--- cadre');walk(d.body);flush();out.push('--- fin du cadre')}
      else{const r=n.getBoundingClientRect();if(r.width>30&&r.height>30&&!hidden){let h='';try{h=new URL(n.src).host}catch{}out.push(`[cadre d’un autre site${h?' : '+h:''}, illisible d’ici]`)}}return}
    if(hidden){for(const c of kidsOf(n))if(c.nodeType===1)walk(c);return}
    if(t==='img'){if(dim)return;const a=clean(n.alt);if(a)line+=` (image : ${cut(a,120)}) `;return}
    if(t==='label'&&n.control&&n.control.checkVisibility()){for(const c of n.querySelectorAll(acts))walk(c);return}
    const k=kind(n,pointer(n,s));
    if(k){const own=['champ','liste','case','option','fichier'].includes(k)||t==='button';
      if(own||clean(words(n,n)).length<=160&&!n.querySelector(acts)){const block=!s.display.startsWith('inline');if(block)flush();line+=' '+describe(n,k)+' ';if(block)flush();return}
      flush();line+=`${O}@${mark(n)} ${k}] `}
    const block=!through&&!s.display.startsWith('inline')&&!['table-cell'].includes(s.display);
    if(block)flush();
    if(n.getAttribute('role')==='dialog'||t==='dialog')out.push('--- fenêtre'+(n.getAttribute('aria-label')?' : '+clean(n.getAttribute('aria-label')):''));
    const h=/^h([1-6])$/.exec(t);if(dim);else if(h)line+='#'.repeat(+h[1])+' ';else if(t==='li')line+='- ';
    for(const c of kidsOf(n))walk(c);
    if(!dim&&(t==='td'||t==='th'))line+=' | ';else if(block)flush()};
  for(const e of document.querySelectorAll('input[type=password]'))look(e);if(document.body)walk(document.body);flush();return out};
const every=()=>{const all=[];const go=n=>{for(const c of kidsOf(n)){if(c.nodeType!==1)continue;const t=tag(c);if(t==='iframe'){const d=frameDoc(c);if(d&&d.body)go(d.body);continue}
  if(['script','style','svg','template'].includes(t))continue;const s=css(c);if(s.display==='none')continue;const k=shown(c)?kind(c,pointer(c,s)):'';if(k)all.push([c,k]);go(c)}};if(document.body)go(document.body);return all};
const stop=(code,error)=>{throw{code,error:seal(error)}};
const find=(target,fill)=>{
  const m=/^@?(\d+)$/.exec(String(target).trim());
  if(m){const e=els.get(+m[1])?.deref();if(!e||!e.isConnected)stop('repere_perime',`Le repère @${m[1]} n'est plus dans la page : relis-la (read).`);if(!shown(e)&&!(e.labels&&[...e.labels].some(shown)))stop('invisible',`@${m[1]} n'est pas visible.`);return e}
  const want=fold(target);if(!want)stop('cible','Il manque la cible : un repère « @N » ou le nom visible.');
  const can=['champ','liste','case','option'],all=every().filter(([,k])=>!fill||can.includes(k)).map(([e,k])=>[e,k,fold(nameOf(e))]);
  for(const test of [n=>n===want,n=>n.replace(/[\s*:]+$/,'')===want,n=>n.startsWith(want),n=>n.includes(want)]){const hit=all.filter(a=>test(a[2]));
    if(hit.length===1)return hit[0][0];if(hit.length>1)stop('ambigu',`Plusieurs « ${clean(target)} » : `+hit.slice(0,8).map(([e,k])=>describe(e,k)).join(' '))}
  stop('introuvable',`Rien ne s'appelle « ${clean(target)} » dans la page : relis-la (read).`)};
const box=e=>{let r=[...e.getClientRects()].find(r=>r.width>0&&r.height>0);if(!r&&e.labels)for(const l of e.labels){r=[...l.getClientRects()].find(r=>r.width>0&&r.height>0);if(r)return[l,r]}return[e,r]};
const spot=e=>{const[at,r]=box(e);if(!r)return null;const w=e.ownerDocument.defaultView;
  const x0=Math.max(r.left,0),x1=Math.min(r.right,w.innerWidth),y0=Math.max(r.top,0),y1=Math.min(r.bottom,w.innerHeight);let x=(r.left+r.right)/2,y=(r.top+r.bottom)/2;
  const inside=x1-x0>1&&y1-y0>1;if(inside){x=(x0+x1)/2;y=(y0+y1)/2}
  const hit=inside?at.getRootNode().elementFromPoint(x,y):null;const ok=!!hit&&(at.contains(hit)||e.contains(hit)||hit.closest('label')?.control===e);
  let px=x,py=y;for(let v=w;v!==window&&v.frameElement;v=v.parent){const f=v.frameElement,b=f.getBoundingClientRect();px+=b.left+f.clientLeft;py+=b.top+f.clientTop}
  return{x:px,y:py,ok,hit}};
const place=e=>{let p=spot(e);if(!p||!p.ok){e.scrollIntoView({block:'center',inline:'nearest',behavior:'instant'});p=spot(e)}return p};
const info=(e,p)=>({x:p?.x??-1,y:p?.y??-1,mark:mark(e),name:cut(nameOf(e),80)});
const free=e=>{if(e.matches(':disabled')||e.getAttribute('aria-disabled')==='true')stop('desactive',`« ${cut(nameOf(e),80)} » est désactivé.`)};
const fire=(e,type,o)=>e.dispatchEvent(type==='input'?new InputEvent('input',{bubbles:true,composed:true,inputType:'insertText',...o}):new Event(type,{bubbles:true}));
const native=(e,v)=>Object.getOwnPropertyDescriptor(tag(e)==='textarea'?HTMLTextAreaElement.prototype:HTMLInputElement.prototype,'value').set.call(e,v);
const api={
  where(){return{title:clean(document.title),url:location.href}},
  read({from=0,max=40000}={}){const l=text();let s='',i=from;for(;i<l.length;i++){if(s&&s.length+l[i].length>max)break;s+=l[i]+'\n'}
    return{title:clean(document.title),url:location.href,text:s,next:i<l.length?i:null,lines:l.length}},
  aim(target){const e=find(target,false);free(e);const t=tag(e);
    if(t==='select')stop('utilise_fill','Une liste se règle avec fill, pas avec click.');
    if(t==='input'&&['file','color'].includes(e.type))stop('utilise_handoff','Ce champ ouvre une fenêtre de Windows : passe la main à l’utilisateur (handOff).');
    const p=place(e);if(!p)stop('invisible',`« ${cut(nameOf(e),80)} » n'a pas de place dans la page.`);
    if(!p.ok){const h=p.hit;stop('couvert',`« ${cut(nameOf(e),80)} » est couvert par ${h?`${tag(h)} « ${cut(clean(words(h,h)),80)} »`:'autre chose'} : ferme-le d'abord, puis relis la page.`)}
    return info(e,p)},
  focus(target){const e=find(target,false);free(e);const p=place(e);e.focus({preventScroll:true});return info(e,p)},
  fill(target,value){const e=find(target,true);free(e);const t=tag(e),k=kind(e,false),p=place(e);let now;
    if(k==='case'||k==='option'){const on=!(value===false||/^(non|no|false|0|)$/i.test(String(value))),is=()=>t==='input'?e.checked:e.getAttribute('aria-checked')==='true';if(is()!==on)e.click();now=is();if(now!==on)stop('refuse',`La page a gardé « ${cut(nameOf(e),80)} » ${now?'coché':'décoché'}.`)}
    else if(t==='select'){const w=fold(value),o=[...e.options];const x=o.find(o=>o.value===String(value))||o.find(o=>fold(o.label||o.text)===w)||o.find(o=>fold(o.label||o.text).includes(w)&&w);
      if(!x)stop('choix',`Pas de choix « ${clean(value)} » : ${o.slice(0,30).map(o=>clean(o.label||o.text)).join(' | ')}`);if(x.disabled)stop('desactive',`Le choix « ${clean(x.text)} » est désactivé.`);
      e.focus({preventScroll:true});x.selected=true;fire(e,'input');fire(e,'change');now=clean(x.label||x.text)}
    else if(t==='input'||t==='textarea'){if(e.type==='file')stop('utilise_handoff','Un fichier se choisit avec l’utilisateur (handOff).');if(e.readOnly)stop('lecture_seule',`« ${cut(nameOf(e),80)} » est en lecture seule.`);
      const v=String(value);e.focus({preventScroll:true});native(e,v);fire(e,'input',{data:v});fire(e,'change');now=e.value;if(v&&!now)stop('format',`Le champ (${e.type}) refuse « ${secret(e)?'••••':v} » : vérifie le format (date : AAAA-MM-JJ).`)}
    else if(e.isContentEditable){e.focus({preventScroll:true});const d=e.ownerDocument,s=d.getSelection();s.selectAllChildren(e);String(value)?d.execCommand('insertText',false,String(value)):d.execCommand('delete');now=clean(e.innerText)}
    else stop('cible',`« ${cut(nameOf(e),80)} » ne se remplit pas.`);
    return{...info(e,p),value:secret(e)?(now?'••••':''):typeof now==='string'?cut(now,300):now}},
  check({text:want,gone,selector,url}){
    const page=()=>{let s='';const go=d=>{s+=' '+(d.body?d.body.innerText:'');for(const f of d.querySelectorAll('iframe')){const x=frameDoc(f);if(x)go(x)}};go(document);return fold(s)};let p;
    const has=t=>{const m=/^@(\d+)$/.exec(t);if(m){const e=els.get(+m[1])?.deref();return!!e&&e.isConnected&&shown(e)}p??=page();return p.includes(fold(t))};
    if(want!=null&&!has(String(want)))return{met:false};if(gone!=null&&has(String(gone)))return{met:false};
    if(selector!=null){let l;try{l=[...document.querySelectorAll(selector)]}catch{stop('selecteur',`Sélecteur invalide : ${clean(selector)}`)}if(!l.some(shown))return{met:false}}
    if(url!=null&&!location.href.includes(String(url)))return{met:false};return{met:true}}};
return(base,op,...args)=>{next=Math.max(next,base);let r;try{r={ok:true,value:api[op](...args)}}catch(e){r=e&&e.code&&e.error?{ok:false,code:e.code,error:e.error}:{ok:false,code:'page',error:cut(clean(e&&e.message||e),300)}}r.next=next;return r}
})())JS";

// The empty page that runs a script of Hermès: no network, no address, and one way out, a message to Fae per action.
const wchar_t* const HermesScriptPage=L"<!doctype html><meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'\"><title>Hermes</title>";
// The policy above stops fetch and sockets, not peer connections (its « webrtc » directive changes nothing in WebView2, tried): their
// constructors go, in every frame the script may make.
const wchar_t* const HermesScriptShut=L"for(const k of ['RTCPeerConnection','webkitRTCPeerConnection'])delete globalThis[k]";
const wchar_t* const HermesScriptLib=LR"JS(const {__run,...fae}=(()=>{
let n=0;const wait=new Map(),log=[],post=m=>chrome.webview.postMessage(m);
chrome.webview.addEventListener('message',e=>{const m=e.data,p=wait.get(m.id);if(!p)return;wait.delete(m.id);m.ok?p[0](m.result):p[1](Object.assign(new Error(m.error),{code:m.code}))});
const call=(op,a)=>new Promise((yes,no)=>{const id=++n;wait.set(id,[yes,no]);post({id,op,args:a})});
const plain=v=>{const s=JSON.stringify(v);return s===undefined?null:JSON.parse(s)};
return{call,
 tabs:()=>call('tabs',{}),open:(url,o)=>call('open',{...o,url}),goto:(url,o)=>call('goto',{...o,url}),close:page=>call('close',{page}),
 read:o=>call('read',{...o}).then(r=>r.text),
 fill:async(t,v,o)=>{if(t&&typeof t==='object'){const r={};for(const[k,x]of Object.entries(t))r[k]=(await call('fill',{...v,target:k,value:x})).value;return r}return(await call('fill',{...o,target:t,value:v})).value},
 click:(target,o)=>call('click',{...o,target}),press:(key,o)=>call('press',{...o,key}),wait:(c,o)=>call('wait',{...o,...typeof c==='string'?{text:c}:c}),
 handOff:(reason,o)=>call('handOff',{...o,reason}),waitForControl:o=>call('waitForControl',{...o}),
 log:(...a)=>{if(log.length<200)log.push(a.map(x=>typeof x==='string'?x:JSON.stringify(x)).join(' '))},
 __run:f=>f().then(v=>post({end:true,ok:true,value:plain(v),log}),e=>post({end:true,ok:false,code:e&&e.code||'script',error:String(e&&e.message||e),log}))}})();
const {call,tabs,open,goto,close,read,fill,click,press,wait,handOff,waitForControl,log}=fae;
)JS";
