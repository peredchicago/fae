#pragma once
// A link opened with the middle button, or with Ctrl, opens behind the page (with Shift too: in front); everything else a
// click opens (target=_blank, window.open) comes in front, as in the other browsers. The engine does not say which it is
// (NewWindowRequested has no disposition), and the middle button is up again when it asks: the press is remembered.
//  - The page's own document says it (PressScript, trusted events only), before the click it belongs to.
//  - A press in a frame of the page, whose messages do not reach the tab: WM_PARENTNOTIFY, which Windows sends for every
//    press in a child window. The keys are read then, and again when the engine asks.
// Not known: a press made by the keyboard inside a frame, other than with Ctrl still held. Included once by main.cpp.
struct PagePress{ULONGLONG at=0;bool middle=false,ctrl=false,shift=false;};
PagePress pagePress;
constexpr ULONGLONG PagePressMs=5000;   // a busy page may ask long after the press
// Top document only. Flags: 1 middle button, 2 Ctrl, 4 Shift. A plain press is told only after one that was not.
const wchar_t* const PressScript=LR"JS((()=>{try{if(window!==top)return;const w=window.chrome&&window.chrome.webview;if(!w||!w.postMessage)return;const post=w.postMessage.bind(w);let last=0;
const say=(e,middle)=>{if(!e.isTrusted)return;const now=(middle?1:0)|(e.ctrlKey?2:0)|(e.shiftKey?4:0);if(now||last){last=now;post('fae-press:'+now)}};
addEventListener('mousedown',e=>say(e,e.button===1),true);addEventListener('keydown',e=>{if(e.key==='Enter')say(e,false)},true)}catch(_){}})())JS";
bool KeyDownNow(int key){return GetAsyncKeyState(key)<0;}
bool PagePressMessage(const std::wstring& message){
    if(message.size()!=11||message.rfind(L"fae-press:",0)!=0)return false;
    const int flags=message[10]-L'0';pagePress={GetTickCount64(),(flags&1)!=0,(flags&2)!=0,(flags&4)!=0};return true;
}
void PagePressed(UINT button){pagePress={GetTickCount64(),button==WM_MBUTTONDOWN,KeyDownNow(VK_CONTROL),KeyDownNow(VK_SHIFT)};}
// `sized`: a window the site gives a size to is one the person looks at.
bool OpensBehind(bool user,bool sized){
    if(!user||sized)return false;const bool known=pagePress.at&&GetTickCount64()-pagePress.at<PagePressMs;
    return ((known&&(pagePress.middle||pagePress.ctrl))||KeyDownNow(VK_CONTROL))&&!((known&&pagePress.shift)||KeyDownNow(VK_SHIFT));
}
