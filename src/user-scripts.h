#pragma once
// User scripts. Tampermonkey installs, but WebView2 never gives an extension `chrome.userScripts` (measured,
// engine 159: the switch « Allow user scripts » has no page there), so its scripts cannot run. Fae runs simple ones
// itself: the metadata block, @match / @include / @exclude, @require (https), the usual GM_ functions. A script runs in
// the page once its document is read, main frame only. Pure C++17: tests/user_scripts_test.cpp.
#include <cstdint>
#include <cwctype>
#include <string>
#include <vector>

namespace UserScripts {
struct Script { std::wstring id, name, ns, source; std::vector<std::wstring> match, include, exclude, require; bool enabled = true; };

inline bool Glob(const std::wstring& p, const std::wstring& s) {   // « * » only, no backtracking blow-up
    size_t i = 0, j = 0, star = std::wstring::npos, mark = 0;
    while (j < s.size()) {
        if (i < p.size() && p[i] == L'*') { star = i++; mark = j; }
        else if (i < p.size() && p[i] == s[j]) { ++i; ++j; }
        else if (star != std::wstring::npos) { i = star + 1; j = ++mark; }
        else return false;
    }
    while (i < p.size() && p[i] == L'*') ++i;
    return i == p.size();
}
struct Address { std::wstring scheme, host, port, path; bool ok = false; };
inline Address Split(const std::wstring& url) {
    Address a; const size_t s = url.find(L"://"); if (s == std::wstring::npos) return a;
    a.scheme = url.substr(0, s); size_t end = url.find_first_of(L"/?#", s + 3); if (end == std::wstring::npos) end = url.size();
    a.host = url.substr(s + 3, end - s - 3); a.path = url.substr(end); if (a.path.empty() || a.path[0] != L'/') a.path = L"/" + a.path;
    if (const size_t h = a.path.find(L'#'); h != std::wstring::npos) a.path.resize(h);
    if (const size_t at = a.host.rfind(L'@'); at != std::wstring::npos) a.host.erase(0, at + 1);
    if (const size_t c = a.host.rfind(L':'); c != std::wstring::npos && a.host.find(L']', c) == std::wstring::npos) { a.port = a.host.substr(c + 1); a.host.resize(c); }
    for (auto& c : a.host) c = static_cast<wchar_t>(std::towlower(c));
    a.ok = true; return a;
}
// Chrome's match patterns: scheme://host/path.
inline bool Matches(const std::wstring& pattern, const std::wstring& url) {
    const Address u = Split(url); if (!u.ok || (u.scheme != L"http" && u.scheme != L"https")) return false;
    if (pattern == L"<all_urls>" || pattern == L"*") return true;
    const Address p = Split(pattern); if (!p.ok) return false;
    if (p.scheme != L"*" && p.scheme != L"http*" && p.scheme != u.scheme) return false;
    if (!p.port.empty() && p.port != L"*" && p.port != u.port) return false;
    if (p.host != L"*") {
        if (p.host.rfind(L"*.", 0) == 0) { const std::wstring base = p.host.substr(2); if (u.host != base && (u.host.size() <= base.size() || u.host.compare(u.host.size() - base.size() - 1, std::wstring::npos, L"." + base) != 0)) return false; }
        else if (p.host != u.host) return false;
    }
    return Glob(p.path, u.path);
}
inline bool Expression(const std::wstring& p) { return p.size() > 1 && p.front() == L'/' && p.back() == L'/'; }
inline bool Runs(const Script& s, const std::wstring& url) {
    const Address u = Split(url); if (!s.enabled || !u.ok || (u.scheme != L"http" && u.scheme != L"https")) return false;
    const std::wstring bare = url.substr(0, url.find(L'#'));
    for (const auto& x : s.exclude) if (Matches(x, url) || Glob(x, bare)) return false;
    for (const auto& m : s.match) if (Matches(m, url)) return true;
    for (const auto& i : s.include) if (Glob(i, bare)) return true;
    return false;
}
// The metadata block. « »: usable; else why not (« header », « name », « rules »: no @match nor plain @include; « exclude »:
// an excluded place written as a regular expression, which this reader does not follow: never run where it must not).
inline std::string Read(const std::wstring& text, Script& s) {
    s = {}; const size_t from = text.find(L"// ==UserScript=="), to = text.find(L"// ==/UserScript=="); if (from == std::wstring::npos || to == std::wstring::npos || to < from) return "header";
    size_t i = from; std::string bad;
    while (i < to) {
        size_t end = text.find(L'\n', i); if (end == std::wstring::npos) end = text.size();
        std::wstring line = text.substr(i, end - i); i = end + 1; const size_t at = line.find(L'@'); if (at == std::wstring::npos) continue;
        while (!line.empty() && std::iswspace(line.back())) line.pop_back();
        size_t k = at; while (k < line.size() && !std::iswspace(line[k])) ++k;
        const std::wstring key = line.substr(at + 1, k - at - 1); while (k < line.size() && std::iswspace(line[k])) ++k;
        const std::wstring v = line.substr(k); if (v.empty()) continue;
        if (key == L"name") s.name = v.substr(0, 80); else if (key == L"namespace") s.ns = v; else if (key == L"match") s.match.push_back(v);
        else if (key == L"include") { if (!Expression(v)) s.include.push_back(v); }
        else if (key == L"exclude" || key == L"exclude-match") { if (Expression(v)) bad = "exclude"; else s.exclude.push_back(v); }
        else if (key == L"require") s.require.push_back(v.substr(0, v.find(L'#')));
    }
    if (s.name.empty()) return "name";
    if (s.match.empty() && s.include.empty()) return "rules";
    if (!bad.empty()) return bad;
    uint64_t h = 1469598103934665603ull; for (wchar_t c : s.ns + L"\n" + s.name) { h ^= c; h *= 1099511628211ull; }
    static const wchar_t* hex = L"0123456789abcdef"; for (int b = 60; b >= 0; b -= 4) s.id += hex[(h >> b) & 15];
    s.source = text; return {};
}
// GM_addStyle: a constructed sheet, which a page's security policy does not refuse. What runs in the page. `json` quotes a string for JavaScript. Values are kept per site (the page's localStorage).
// `url`: the document it was chosen for. The script starts a moment later: a page that moved on meanwhile does not get it.
template <class Json> std::wstring Wrapped(const Script& s, Json json, const std::wstring& url = L"") {
    return L"(()=>{" + (url.empty() ? std::wstring() : L"if(location.href.split('#')[0]!==" + json(url.substr(0, url.find(L'#'))) + L")return;") + L"const N=" + json(s.name) + L",P=" + json(L"fae-gm:" + s.id + L":") + LR"JS(,L=localStorage,unsafeWindow=window;
const GM_info={script:{name:N},scriptHandler:'Fae'};
const GM_getValue=(k,d)=>{const v=L.getItem(P+k);try{return v===null?d:JSON.parse(v)}catch(_){return d}},GM_setValue=(k,v)=>{v===undefined?L.removeItem(P+k):L.setItem(P+k,JSON.stringify(v))},GM_deleteValue=k=>L.removeItem(P+k),GM_listValues=()=>Object.keys(L).filter(k=>k.startsWith(P)).map(k=>k.slice(P.length));
const GM_addStyle=c=>{const e=document.createElement('style'),s=new CSSStyleSheet;s.replaceSync(c);document.adoptedStyleSheets=[...document.adoptedStyleSheets,s];e.remove=()=>{document.adoptedStyleSheets=document.adoptedStyleSheets.filter(x=>x!==s)};return e},GM_openInTab=u=>window.open(u,'_blank'),GM_setClipboard=t=>navigator.clipboard.writeText(String(t)),GM_log=(...a)=>console.log(N,...a),GM_registerMenuCommand=()=>0;
const GM_xmlhttpRequest=o=>{const c=new AbortController;fetch(o.url,{method:o.method||'GET',headers:o.headers,body:o.data,signal:c.signal}).then(async r=>{const t=await r.text();let j=t;if(o.responseType==='json')try{j=JSON.parse(t)}catch(_){j=null}o.onload&&o.onload({status:r.status,statusText:r.statusText,finalUrl:r.url,responseText:t,response:j,readyState:4})}).catch(e=>o.onerror&&o.onerror({error:String(e)}));return{abort:()=>c.abort()}};
const GM={info:GM_info,getValue:async(k,d)=>GM_getValue(k,d),setValue:async(k,v)=>GM_setValue(k,v),deleteValue:async k=>GM_deleteValue(k),listValues:async()=>GM_listValues(),addStyle:async c=>GM_addStyle(c),openInTab:GM_openInTab,setClipboard:GM_setClipboard,xmlHttpRequest:GM_xmlhttpRequest};
(function(){
)JS" + s.source + L"\n}).call(window)})()";
}
}  // namespace UserScripts
