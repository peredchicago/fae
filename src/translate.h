#pragma once
// Page translation on demand. Nothing runs, and nothing is sent, before the person asks for it on a page:
// then the page's texts (visible ones first) go to Google Translate over https, as Chrome's and Brave's own translation
// do, and come back in the interface's language. This file: the page scripts and the request; src/fae-tools.h drives it.
#include <string>
#include <vector>
#include "import-icons.h"
#include "strict-json.h"

namespace Translate {
// Collects the next texts to translate, as a JSON array (empty: nothing left for now). Code, fields, editable areas and
// what the page marks « do not translate » are left out. A short round while something on screen waits (it shows in
// ~1.5 s), large ones for the rest (measured: 400 texts, 16 000 characters, 1.3 s). The originals are kept in the page for Undo.
inline const wchar_t* const CollectScript = LR"JS((()=>{let T=window.__faeTranslate;
if(!T)Object.defineProperty(window,'__faeTranslate',{configurable:true,value:T={seen:new WeakMap(),done:[],wait:[]}});
const skip='script,style,noscript,code,pre,kbd,samp,textarea,svg,math,.notranslate,[translate=no],[contenteditable=""],[contenteditable=true]';
const near=[],far=[],w=document.createTreeWalker(document.body||document.documentElement,NodeFilter.SHOW_TEXT);let n;
while(n=w.nextNode()){const v=n.nodeValue;if(!/\p{L}{2}/u.test(v)||T.seen.get(n)===v)continue;const p=n.parentElement;if(!p||p.closest(skip))continue;
if(far.length>5000)break;const r=p.getBoundingClientRect();(r.width&&r.bottom>=0&&r.top<=innerHeight?near:far).push(n)}
const[most,chars]=near.length?[100,6000]:[400,20000];T.wait=[];const out=[];let size=0;for(const x of near.concat(far)){const v=x.nodeValue.trim();if(out.length>=most||(size&&size+v.length>chars))break;size+=v.length;T.wait.push([x,x.nodeValue]);out.push(v)}
return out})())JS";
// `texts`: a JSON array, in the order of the last collection ("" keeps the original).
inline std::wstring ApplyScript(const std::wstring& texts) {
    return L"((A)=>{const T=window.__faeTranslate;if(!T)return;T.wait.forEach(([n,o],i)=>{if(n.nodeValue!==o)return;const t=A[i];"
           L"if(!t||t===o.trim()){T.seen.set(n,o);return}const v=o.match(/^\\s*/)[0]+t+o.match(/\\s*$/)[0];n.nodeValue=v;T.seen.set(n,v);T.done.push([n,o,v])});T.wait=[]})(" + texts + L")";
}
inline const wchar_t* const UndoScript = L"(()=>{const T=window.__faeTranslate;if(!T)return;for(const [n,o,v] of T.done)if(n.nodeValue===v)n.nodeValue=o;delete window.__faeTranslate})()";

inline std::string FormEncode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF"; std::string out;
    for (unsigned char c : s) { if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.') out += char(c); else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; } }
    return out;
}
struct Answer { bool ok = false; std::vector<std::string> texts; bool foreign = false; };   // foreign: a good part of the words was in another language (names and quotes alone are not)
// [["text","en"],…], or plain strings when the source language is given.
inline Answer ReadAnswer(const std::string& json, size_t expected, const std::string& target) {
    Answer a; size_t all = 0, other = 0; StrictJson::Value v; StrictJson::Limits l; l.maxBytes = 4u << 20;
    if (!StrictJson::Parse(json, v, nullptr, l) || v.items.size() != expected) return a;
    for (const auto& e : v.items) {
        const bool pair = !e.items.empty();
        a.texts.push_back(pair ? e.items[0].string : e.string);
        if (pair && e.items.size() > 1) { all += e.items[0].string.size(); if (e.items[1].string.compare(0, 2, target) != 0) other += e.items[0].string.size(); }
    }
    a.foreign = other * 4 > all; a.ok = true; return a;
}
// Worker thread. No cookie, no referrer, no page address: the texts only.
inline Answer Ask(const std::vector<std::string>& texts, const std::string& target) {
    const auto& h = ImportIcons::Http::Get(); HINTERNET s = ImportIcons::OpenSession(); if (!s) return {};
    std::string body; for (const auto& t : texts) body += (body.empty() ? "q=" : "&q=") + FormEncode(t);
    const std::wstring path = L"/translate_a/t?client=gtx&sl=auto&format=text&tl=" + std::wstring(target.begin(), target.end());
    std::string answer; HINTERNET c = h.Connect(s, L"translate.googleapis.com", 443, 0);
    HINTERNET r = c ? h.OpenRequest(c, L"POST", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    DWORD off = WINHTTP_DISABLE_COOKIES, status = 0, size = sizeof status;
    if (r) h.SetOption(r, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off);
    if (r && h.SendRequest(r, L"Content-Type: application/x-www-form-urlencoded;charset=utf-8", DWORD(-1), body.data(), DWORD(body.size()), DWORD(body.size()), 0) && h.ReceiveResponse(r, nullptr) &&
        h.QueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr) && status == 200) {
        char part[16384]; DWORD got = 0; while (answer.size() < (4u << 20) && h.ReadData(r, part, sizeof part, &got) && got) answer.append(part, got);
    }
    if (r) h.CloseHandle(r);
    if (c) h.CloseHandle(c);
    ImportIcons::CloseSession(s);
    return ReadAnswer(answer, texts.size(), target);
}
}  // namespace Translate
