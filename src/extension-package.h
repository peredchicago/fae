#pragma once
// Chrome extensions and themes as files: no UI, no engine. Header only, any thread.
//   - the Chrome Web Store: the extension id in a store page address, the CRX download address;
//   - a .crx (CRX2 or CRX3): its zip and its public key, the id the key gives (the store's id);
//   - the zip unpacked into a folder: stored and deflated entries, every path checked (no "..", no drive, no device
//     name, no absolute path), sizes bounded, each entry's CRC checked; `_metadata/` (the store's signature files) is
//     left out, as Chrome itself refuses to load an unpacked folder that has it;
//   - manifest.json: name, version, popup, options page, icon, theme; `__MSG_x__` texts read from _locales;
//   - the public key written into the unpacked manifest ("key"), so the engine gives the folder the store's id.
// The CRX signature is not verified: the store's file comes over HTTPS from Google, a .crx on disk is the person's choice.
#include "inflate.h"   // Deflate::Inflate / Crc32
#include "strict-json.h"
#include <windows.h>
#include <bcrypt.h>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace ExtensionPackage {
// ---- ids ----------------------------------------------------------------------------------------------------------
inline bool IsId(std::wstring_view s){if(s.size()!=32)return false;for(wchar_t c:s)if(c<L'a'||c>L'p')return false;return true;}
inline bool IsId(std::string_view s){if(s.size()!=32)return false;for(char c:s)if(c<'a'||c>'p')return false;return true;}
// https://chromewebstore.google.com/detail/<slug>/<id>[...] or /detail/<id>, and the former
// https://chrome.google.com/webstore/detail/<slug>/<id>: the id, else empty.
inline std::wstring StoreIdFromUrl(const std::wstring& url){
    auto lower=url;for(auto& c:lower)if(c>=L'A'&&c<=L'Z')c=wchar_t(c-L'A'+L'a');
    size_t at=std::wstring::npos;
    for(const wchar_t* p:{L"https://chromewebstore.google.com/detail/",L"https://chrome.google.com/webstore/detail/"})
        if(lower.rfind(p,0)==0){at=wcslen(p);break;}
    if(at==std::wstring::npos)return {};
    const size_t end=lower.find_first_of(L"?#",at);const std::wstring path=lower.substr(at,end==std::wstring::npos?std::wstring::npos:end-at);
    size_t start=0;while(start<=path.size()){size_t slash=path.find(L'/',start);if(slash==std::wstring::npos)slash=path.size();
        const std::wstring part=path.substr(start,slash-start);if(IsId(part))return part;start=slash+1;}
    return {};
}
// The store's CRX for `id`, as Chrome asks for it (`prodversion`: the engine's Chromium version, "a.b.c.d").
inline std::wstring CrxUrl(const std::wstring& id,const std::wstring& prodversion){
    return L"https://clients2.google.com/service/update2/crx?response=redirect&prodversion="+prodversion+L"&acceptformat=crx2,crx3&x=id%3D"+id+L"%26uc";
}
inline std::string Sha256(const void* data,size_t size){
    std::string out;BCRYPT_ALG_HANDLE alg=nullptr;if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)!=0)return out;
    BCRYPT_HASH_HANDLE h=nullptr;unsigned char digest[32];
    if(BCryptCreateHash(alg,&h,nullptr,0,nullptr,0,0)==0){if(BCryptHashData(h,(PUCHAR)data,(ULONG)size,0)==0&&BCryptFinishHash(h,digest,32,0)==0)out.assign((const char*)digest,32);BCryptDestroyHash(h);}
    BCryptCloseAlgorithmProvider(alg,0);return out;
}
// Chrome's id: the first 16 bytes of SHA-256(key), each nibble written a..p.
inline std::string IdFromHash(std::string_view first16){std::string id;for(size_t i=0;i<16&&i<first16.size();++i){const unsigned char b=(unsigned char)first16[i];id+=char('a'+(b>>4));id+=char('a'+(b&15));}return id;}
inline std::string IdFromKey(const std::string& der){const auto h=Sha256(der.data(),der.size());return h.size()==32?IdFromHash(std::string_view(h).substr(0,16)):std::string();}
inline std::string Base64(const std::string& in){
    static const char* t="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";std::string out;size_t i=0;
    for(;i+2<in.size();i+=3){const unsigned v=((unsigned char)in[i]<<16)|((unsigned char)in[i+1]<<8)|(unsigned char)in[i+2];out+=t[v>>18];out+=t[(v>>12)&63];out+=t[(v>>6)&63];out+=t[v&63];}
    if(i<in.size()){unsigned v=(unsigned char)in[i]<<16;if(i+1<in.size())v|=(unsigned char)in[i+1]<<8;out+=t[v>>18];out+=t[(v>>12)&63];out+=i+1<in.size()?t[(v>>6)&63]:'=';out+='=';}
    return out;
}
// ---- CRX ----------------------------------------------------------------------------------------------------------
inline std::uint32_t Le32(const unsigned char* p){return p[0]|(p[1]<<8)|(p[2]<<16)|((std::uint32_t)p[3]<<24);}
inline unsigned Le16(const unsigned char* p){return p[0]|(p[1]<<8);}
struct Crx{size_t zip=0;std::string key,id;};   // where the zip starts, the public key (DER), its id
namespace detail {
// Protobuf, length-delimited fields only (what CrxFileHeader uses); false on anything malformed.
inline bool Varint(std::string_view s,size_t& at,std::uint64_t& v){v=0;for(int shift=0;shift<64;shift+=7){if(at>=s.size())return false;const unsigned char b=(unsigned char)s[at++];v|=std::uint64_t(b&127)<<shift;if(!(b&128))return true;}return false;}
template<class F> bool Fields(std::string_view s,F&& each){size_t at=0;while(at<s.size()){std::uint64_t tag=0,len=0;if(!Varint(s,at,tag))return false;const unsigned wire=unsigned(tag&7);
    if(wire==0){if(!Varint(s,at,len))return false;continue;}if(wire==5){at+=4;continue;}if(wire==1){at+=8;continue;}if(wire!=2||!Varint(s,at,len)||len>s.size()-at)return false;
    each(tag>>3,s.substr(at,(size_t)len));at+=(size_t)len;}return at==s.size();}
}
// CRX2 (« Cr24 », 2, key length, signature length, key, signature, zip) and CRX3 (« Cr24 », 3, header length, a
// CrxFileHeader: proofs 2 (RSA) / 3 (ECDSA) = {1: public key, 2: signature}, 10000 = SignedData {1: crx_id}, zip).
// CRX3: the key is the proof whose hash gives crx_id.
inline bool ParseCrx(std::string_view bytes,Crx& out,std::string& error){
    out={};const auto* p=(const unsigned char*)bytes.data();
    if(bytes.size()<16||bytes.substr(0,4)!="Cr24"){error="not_a_crx";return false;}
    const std::uint32_t version=Le32(p+4);
    if(version==2){const std::uint32_t k=Le32(p+8),sig=Le32(p+12);if(k>bytes.size()||sig>bytes.size()||16ull+k+sig>bytes.size()){error="crx2_header";return false;}
        out.key.assign(bytes.data()+16,k);out.id=IdFromKey(out.key);out.zip=16+k+sig;return !out.id.empty();}
    if(version!=3){error="crx_version";return false;}
    const std::uint32_t h=Le32(p+8);if(12ull+h>bytes.size()){error="crx3_header";return false;}
    const std::string_view header=bytes.substr(12,h);std::string crxId;std::vector<std::string> keys;
    const bool ok=detail::Fields(header,[&](std::uint64_t field,std::string_view v){
        if(field==2||field==3)detail::Fields(v,[&](std::uint64_t f,std::string_view k){if(f==1)keys.emplace_back(k);});
        else if(field==10000)detail::Fields(v,[&](std::uint64_t f,std::string_view id){if(f==1)crxId.assign(id);});});
    if(!ok||crxId.size()!=16){error="crx3_header";return false;}
    for(const auto& k:keys){const auto hash=Sha256(k.data(),k.size());if(hash.size()==32&&hash.compare(0,16,crxId)==0){out.key=k;break;}}
    if(out.key.empty()){error="crx3_no_key";return false;}
    out.id=IdFromHash(crxId);out.zip=12+h;return true;
}
// ---- zip ----------------------------------------------------------------------------------------------------------
inline std::wstring Widen(std::string_view s){if(s.empty())return {};const int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0);std::wstring w(n,L'\0');MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),w.data(),n);return w;}
inline std::string Narrow(std::wstring_view w){if(w.empty())return {};const int n=WideCharToMultiByte(CP_UTF8,0,w.data(),(int)w.size(),nullptr,0,nullptr,nullptr);std::string s(n,'\0');WideCharToMultiByte(CP_UTF8,0,w.data(),(int)w.size(),s.data(),n,nullptr,nullptr);return s;}
// One path component, safe to create on Windows (no traversal, no device, no stream, no trailing dot or space).
inline bool SafeComponent(std::string_view c){
    if(c.empty()||c=="."||c==".."||c.size()>200||c.back()==' '||c.back()=='.')return false;
    for(char ch:c){const unsigned char u=(unsigned char)ch;if(u<0x20||ch==':'||ch=='\\'||ch=='*'||ch=='?'||ch=='"'||ch=='<'||ch=='>'||ch=='|')return false;}
    std::string stem(c.substr(0,c.find('.')));for(auto& ch:stem)if(ch>='a'&&ch<='z')ch=char(ch-'a'+'A');
    if(stem=="CON"||stem=="PRN"||stem=="AUX"||stem=="NUL")return false;
    if(stem.size()==4&&(stem.compare(0,3,"COM")==0||stem.compare(0,3,"LPT")==0)&&stem[3]>='0'&&stem[3]<='9')return false;
    return StrictJson::ValidUtf8(c);
}
// "a/b/c" (or "a\b\c") -> L"a\\b\\c", every component safe; a trailing slash (a directory entry) is dropped.
inline bool SafeRelative(std::string_view path,std::wstring& out){
    out.clear();if(path.empty()||path[0]=='/'||path[0]=='\\')return false;size_t start=0;
    while(start<=path.size()){size_t end=path.find_first_of("/\\",start);if(end==std::string_view::npos)end=path.size();
        const auto part=path.substr(start,end-start);start=end+1;if(part.empty()&&end==path.size())break;if(!SafeComponent(part))return false;
        if(!out.empty())out+=L'\\';out+=Widen(part);}
    return !out.empty();
}
struct Limits{size_t entries=20000;std::uint64_t total=512ull<<20,entry=256ull<<20;};
// Unpacks the zip at bytes[from..] into `folder` (created). `_metadata/` is skipped.
inline bool ExtractZip(std::string_view all,size_t from,const std::wstring& folder,std::string& error,const Limits& limits=Limits()){
    const auto fail=[&](const char* why){error=why;return false;};
    if(from>all.size())return fail("zip_offset");
    const std::string_view zip=all.substr(from);const auto* d=(const unsigned char*)zip.data();const size_t size=zip.size();
    if(size<22)return fail("zip_short");
    size_t eocd=size;for(size_t i=size-22,tries=0;tries<=65535;--i,++tries){if(Le32(d+i)==0x06054b50u){eocd=i;break;}if(!i)break;}
    if(eocd==size)return fail("zip_no_directory");
    const size_t entries=Le16(d+eocd+10),dirSize=Le32(d+eocd+12),dir=Le32(d+eocd+16);
    if(entries==0xFFFF||dir>size||dirSize>size-dir)return fail("zip64");
    if(entries>limits.entries)return fail("zip_too_many_entries");
    if(!CreateDirectoryW(folder.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return fail("create_folder");
    std::uint64_t total=0;size_t at=dir;
    for(size_t n=0;n<entries;++n){
        if(at+46>dir+dirSize||Le32(d+at)!=0x02014b50u)return fail("zip_directory_entry");
        const unsigned flags=Le16(d+at+8),method=Le16(d+at+10);const std::uint32_t crc=Le32(d+at+16),packed=Le32(d+at+20),length=Le32(d+at+24);
        const size_t nameLength=Le16(d+at+28),extraLength=Le16(d+at+30),commentLength=Le16(d+at+32),local=Le32(d+at+42);
        if(at+46+nameLength>dir+dirSize)return fail("zip_directory_entry");
        const std::string_view name(zip.data()+at+46,nameLength);at+=46+nameLength+extraLength+commentLength;
        if(name.rfind("_metadata/",0)==0||name=="_metadata")continue;
        std::wstring relative;if(!SafeRelative(name,relative))return fail("zip_unsafe_path");
        const bool directory=name.back()=='/'||name.back()=='\\';
        // Folders on the way (an archive may list a file before, or without, its folder).
        for(size_t s=relative.find(L'\\');s!=std::wstring::npos;s=relative.find(L'\\',s+1))CreateDirectoryW((folder+L"\\"+relative.substr(0,s)).c_str(),nullptr);
        if(directory){CreateDirectoryW((folder+L"\\"+relative).c_str(),nullptr);continue;}
        if((flags&1)||(method!=0&&method!=8)||packed==0xFFFFFFFFu||length==0xFFFFFFFFu)return fail("zip_unsupported_entry");
        if(length>limits.entry||(total+=length)>limits.total)return fail("zip_too_large");
        if(local+30>size||Le32(d+local)!=0x04034b50u)return fail("zip_local_header");
        const size_t dataAt=local+30+Le16(d+local+26)+Le16(d+local+28);if(dataAt>size||packed>size-dataAt)return fail("zip_entry_data");
        std::string body;
        if(method==0){if(packed!=length)return fail("zip_entry_data");body.assign(zip.data()+dataAt,packed);}
        else if(!Deflate::Inflate(d+dataAt,packed,body,length))return fail("zip_inflate");
        if(body.size()!=length||Deflate::Crc32(body.data(),body.size())!=crc)return fail("zip_checksum");
        std::ofstream f(std::filesystem::path(folder+L"\\"+relative),std::ios::binary|std::ios::trunc);f.write(body.data(),(std::streamsize)body.size());if(!f)return fail("zip_write");
    }
    return true;
}
// ---- manifest -----------------------------------------------------------------------------------------------------
inline bool ReadFile(const std::wstring& path,std::string& out,size_t most=8u<<20){
    std::ifstream in(std::filesystem::path(path),std::ios::binary);if(!in)return false;out.assign(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());return out.size()<=most;}
// JSON with // and /* */ comments (Chrome accepts them in manifest.json; fae-theme.json is commented): comments become
// spaces, strings are kept as they are. A UTF-8 BOM is dropped.
inline std::string StripComments(std::string_view s){
    if(s.size()>=3&&(unsigned char)s[0]==0xEF&&(unsigned char)s[1]==0xBB&&(unsigned char)s[2]==0xBF)s.remove_prefix(3);
    std::string out;out.reserve(s.size());bool str=false;
    for(size_t i=0;i<s.size();++i){const char c=s[i];
        if(str){out+=c;if(c=='\\'&&i+1<s.size())out+=s[++i];else if(c=='"')str=false;continue;}
        if(c=='"'){str=true;out+=c;continue;}
        if(c=='/'&&i+1<s.size()&&s[i+1]=='/'){while(i<s.size()&&s[i]!='\n')++i;out+='\n';continue;}
        if(c=='/'&&i+1<s.size()&&s[i+1]=='*'){i+=2;while(i+1<s.size()&&!(s[i]=='*'&&s[i+1]=='/'))++i;++i;out+=' ';continue;}
        out+=c;}
    // Trailing commas (« , }» / « , ] »), also accepted by Chrome: dropped.
    std::string clean;clean.reserve(out.size());str=false;
    for(size_t i=0;i<out.size();++i){const char c=out[i];
        if(str){clean+=c;if(c=='\\'&&i+1<out.size())clean+=out[++i];else if(c=='"')str=false;continue;}
        if(c=='"'){str=true;clean+=c;continue;}
        if(c==','){size_t j=i+1;while(j<out.size()&&(out[j]==' '||out[j]=='\t'||out[j]=='\r'||out[j]=='\n'))++j;if(j<out.size()&&(out[j]=='}'||out[j]==']'))continue;}
        clean+=c;}
    return clean;
}
inline bool ParseJsonc(std::string_view text,StrictJson::Value& v,std::string* error=nullptr){StrictJson::Limits l;l.maxBytes=8u<<20;l.allowBom=true;return StrictJson::Parse(StripComments(text),v,error,l);}
inline std::string Str(const StrictJson::Value* v){return v&&v->IsString()?v->string:std::string();}
struct Manifest{
    StrictJson::Value json;int manifestVersion=0;
    std::string name,version,description,defaultLocale,popup,title,options,icon,sidePanel;   // icon: a path inside the folder, the largest up to 128
    bool theme=false,hasKey=false;
};
// The best icon of an `icons`-like object ({"16":"a.png","48":"b.png"}) or a single path: the smallest >= 32, else the largest.
inline std::string BestIcon(const StrictJson::Value* icons){
    if(!icons)return {};if(icons->IsString())return icons->string;if(!icons->IsObject())return {};
    std::string best;int bestSize=0;
    for(const auto& [k,v]:icons->members){if(!v.IsString())continue;const int s=atoi(k.c_str());if(s<=0)continue;
        const bool better=best.empty()||(bestSize<32?s>bestSize:(s>=32&&s<bestSize));if(better){best=v.string;bestSize=s;}}
    return best;
}
inline std::string Clean(std::string p){while(!p.empty()&&(p[0]=='/'||p[0]=='\\'))p.erase(0,1);return p;}
inline bool ReadManifest(const std::wstring& folder,Manifest& m,std::string& error){
    m={};std::string text;if(!ReadFile(folder+L"\\manifest.json",text,1u<<20)){error="manifest_missing";return false;}
    if(!ParseJsonc(text,m.json,&error)||!m.json.IsObject()){if(error.empty())error="manifest_invalid";return false;}
    const auto& j=m.json;if(const auto* v=j.Get("manifest_version");v&&v->IsNumber())m.manifestVersion=(int)v->number;
    m.name=Str(j.Get("name"));m.version=Str(j.Get("version"));m.description=Str(j.Get("description"));m.defaultLocale=Str(j.Get("default_locale"));
    m.theme=j.Get("theme")&&j.Get("theme")->IsObject();m.hasKey=j.Get("key")!=nullptr;
    for(const char* a:{"action","browser_action","page_action"})if(const auto* act=j.Get(a);act&&act->IsObject()){
        if(m.popup.empty())m.popup=Clean(Str(act->Get("default_popup")));if(m.title.empty())m.title=Str(act->Get("default_title"));if(m.icon.empty())m.icon=Clean(BestIcon(act->Get("default_icon")));}
    if(m.icon.empty())m.icon=Clean(BestIcon(j.Get("icons")));
    if(const auto* o=j.Get("options_ui");o&&o->IsObject())m.options=Clean(Str(o->Get("page")));if(m.options.empty())m.options=Clean(Str(j.Get("options_page")));
    if(const auto* p=j.Get("side_panel");p&&p->IsObject())m.sidePanel=Clean(Str(p->Get("default_path")));
    // Claude names its panel only at run time (chrome.sidePanel.setOptions, which WebView2 lacks): its page has the usual name.
    if(const auto* p=j.Get("permissions");m.sidePanel.empty()&&p&&p->IsArray())for(const auto& v:p->items)
        if(Str(&v)=="sidePanel"&&GetFileAttributesW((folder+L"\\sidepanel.html").c_str())!=INVALID_FILE_ATTRIBUTES)m.sidePanel="sidepanel.html";
    if(m.name.empty()){error="manifest_no_name";return false;}
    return true;
}
// « __MSG_name__ » from _locales/<lang>/messages.json: the interface language ("fr" then its region-less form), then
// the extension's default locale, then "en". Any other text comes back unchanged.
inline std::string Localized(const std::wstring& folder,const Manifest& m,const std::string& uiLanguage,const std::string& text){
    if(text.size()<9||text.rfind("__MSG_",0)!=0||text.compare(text.size()-2,2,"__")!=0)return text;
    std::string key=text.substr(6,text.size()-8);for(auto& c:key)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
    std::vector<std::string> tries{uiLanguage};if(const auto dash=uiLanguage.find_first_of("-_");dash!=std::string::npos)tries.push_back(uiLanguage.substr(0,dash));
    tries.push_back(m.defaultLocale);tries.push_back("en");tries.push_back("en_US");
    for(const auto& lang:tries){if(lang.empty())continue;std::string body;StrictJson::Value v;
        if(!ReadFile(folder+L"\\_locales\\"+Widen(lang)+L"\\messages.json",body,4u<<20)||!ParseJsonc(body,v)||!v.IsObject())continue;
        for(const auto& [k,entry]:v.members){std::string lower=k;for(auto& c:lower)if(c>='A'&&c<='Z')c=char(c-'A'+'a');if(lower==key){const auto msg=Str(entry.Get("message"));if(!msg.empty())return msg;}}}
    return text;
}
// Writes "key": <base64 DER> right after the manifest's opening brace (nothing else of the file changes). The engine
// then gives the unpacked folder the store's id, as Chrome does when it unpacks a CRX.
inline bool AddKey(const std::wstring& folder,const std::string& der){
    std::string text;if(!ReadFile(folder+L"\\manifest.json",text,1u<<20))return false;
    Manifest m;std::string error;if(!ReadManifest(folder,m,error))return false;if(m.hasKey)return true;
    const size_t brace=text.find('{');if(brace==std::string::npos)return false;
    text.insert(brace+1,"\n  \"key\": \""+Base64(der)+"\",");
    std::ofstream out(std::filesystem::path(folder+L"\\manifest.json"),std::ios::binary|std::ios::trunc);out<<text;return (bool)out;
}
// WebView2 gives every tab an engine window of its own: in a service worker, « the active tab of the current window » is
// the first tab ever opened (measured, engine 159). The worker is started through a file of ours that points that query
// at the tab on screen. Any doubt: the package stays as it came.
// The tab on screen is the last one shown, but a tab made behind it counts as shown when it is made (measured: a
// password manager then filled that one). When the engine's last focused window disagrees, the page itself says whether
// it is visible; an extension that may not ask it follows the focus.
// An extension that closes a window holding a web tab takes the whole engine down (engine 159): only windows of its
// own pages may be removed.
// Every window of the engine is a « popup » to it: an extension that looks for a normal one (NordVPN, before it opens its
// sign-in tab) found none and gave up. They are said to be normal.
// And tabs.create / windows.create open the tab but answer undefined (measured, engine 159): the tab born meanwhile is
// given instead, one request at a time. NordVPN follows its sign-in by that id.
#define FAE_WINDOW_GUARD "(()=>{const W=globalThis.chrome&&chrome.windows;if(!W||!W.remove)return;const rm=W.remove.bind(W),mine='chrome-extension://'+chrome.runtime.id+'/';" \
    "W.remove=(id,cb)=>{const p=W.get(id,{populate:true}).then(w=>(w.tabs||[]).every(t=>(t.url||t.pendingUrl||'').startsWith(mine))?rm(id):undefined);" \
    "if(typeof cb==='function'){p.then(()=>cb(),()=>cb());return}return p};" \
    "const plain=w=>{if(w&&w.type==='popup')w.type='normal';return w},all=l=>Array.isArray(l)?l.map(plain):plain(l);" \
    "for(const k of ['getAll','get','getCurrent','getLastFocused']){const own=W[k]&&W[k].bind(W);if(!own)continue;W[k]=(...a)=>{const cb=typeof a[a.length-1]==='function'?a.pop():null;" \
    "a=a.map(q=>{if(!q||!q.windowTypes)return q;const r={...q,windowTypes:q.windowTypes.includes('normal')?[...new Set([...q.windowTypes,'popup'])]:q.windowTypes};return r});" \
    "const p=own(...a).then(all);if(cb){p.then(cb,()=>cb());return}return p}}" \
    "const T=chrome.tabs;if(!T||!T.create||!T.onCreated)return;let turn=Promise.resolve();" \
    "const made=(own,find)=>(...a)=>{const cb=typeof a[a.length-1]==='function'?a.pop():null;" \
    "const p=turn.then(async()=>{let hear;const born=new Promise(r=>{hear=t=>{if(!(t.url||t.pendingUrl||'').startsWith(mine+'manifest.json'))r(t)};T.onCreated.addListener(hear)});" \
    "try{const r=await own(...a);if(r)return r;const t=await Promise.race([born,new Promise(r=>setTimeout(r,3000))]);return t?await find(t):undefined}finally{T.onCreated.removeListener(hear)}});" \
    "turn=p.catch(()=>{});if(cb){p.then(cb,()=>cb());return}return p};" \
    "T.create=made(T.create.bind(T),t=>T.get(t.id).catch(()=>t));if(W.create)W.create=made(W.create.bind(W),t=>W.get(t.windowId,{populate:true}))})();\n"
// chrome.action's changes (icon, badge, title) are told on a channel of the extension's own: its page in
// src/extension-icons.h hears them. The icon itself is kept, as the engine has no way to read it back.
#define FAE_ACTION_TOLD "(()=>{const A=globalThis.chrome&&chrome.action;if(!A||!globalThis.BroadcastChannel)return;const C=new BroadcastChannel('fae-action'),icons=new Map,here=location.href;" \
    "const url=p=>new URL(p,here).href,urls=p=>typeof p==='string'?url(p):Object.fromEntries(Object.entries(p).map(([k,v])=>[k,url(v)]));" \
    "const note={setIcon:d=>{const at=d.tabId||0,icon=d.imageData?{image:d.imageData}:d.path?{path:urls(d.path)}:null;if(!icon)return;icons.delete(at);icons.set(at,icon);if(icons.size>64)icons.delete([...icons.keys()].find(k=>k));C.postMessage({at,icon})}};" \
    "for(const k of ['setIcon','setBadgeText','setBadgeBackgroundColor','setBadgeTextColor','setTitle']){const own=A[k]&&A[k].bind(A);if(!own)continue;" \
    "const told=d=>{try{(note[k]||(()=>C.postMessage({})))(d||{})}catch(_){}};" \
    "A[k]=(d,cb)=>{if(typeof cb==='function')return own(d,(...r)=>{told(d);cb(...r)});const p=own(d);if(p&&p.then)p.then(()=>told(d),()=>{});return p}}" \
    "C.onmessage=e=>{if(e.data&&e.data.hello)for(const [at,icon] of icons)C.postMessage({at,icon})}})();\n"
// The tab on screen, for the worker and for the extension's page of src/extension-icons.h; `own` asks the engine. That
// page (of any extension) is on its manifest.json and is no tab of the person's.
#define FAE_ACTIVE_TAB "globalThis.__faeRelay=t=>{const u=t.url||t.pendingUrl||'';return u.startsWith('chrome-extension://')&&u.endsWith('/manifest.json')};" \
    "globalThis.__faeActive=async own=>{const mine='chrome-extension://'+chrome.runtime.id+'/',all=(await own({active:true})).filter(t=>!(t.url||t.pendingUrl||'').startsWith(mine)&&!__faeRelay(t)).sort((a,b)=>(b.lastAccessed||0)-(a.lastAccessed||0));" \
    "if(all.length<2)return all[0];const w=await chrome.windows.getLastFocused().catch(()=>null),f=w&&all.find(t=>t.windowId===w.id);if(f===all[0])return f;" \
    "const seen=id=>Promise.race([new Promise(r=>setTimeout(r,400,false)),(async()=>(await chrome.scripting.executeScript({target:{tabId:id},injectImmediately:true,func:()=>document.visibilityState}))[0].result==='visible')().catch(()=>false)]);" \
    "const on=(await Promise.all(all.slice(0,8).map(t=>seen(t.id)))).indexOf(true);return on<0?f||all[0]:all[on]};\n"
// When the extension's shared settings (storage.sync) last changed here, in a database of Fae's own: a change made while no
// button page listens is still known to be the newest (src/extension-icons.h).
#define FAE_SYNC_STAMP "globalThis.__faeStamp=v=>new Promise(done=>{try{const o=indexedDB.open('fae-settings',1);o.onupgradeneeded=()=>o.result.createObjectStore('s');o.onerror=()=>done(0);" \
    "o.onsuccess=()=>{const d=o.result,t=d.transaction('s',v?'readwrite':'readonly'),s=t.objectStore('s'),r=v?s.put(v,'at'):s.get('at');t.oncomplete=()=>{d.close();done(v||r.result||0)};t.onabort=()=>{d.close();done(0)}}}catch(_){done(0)}});\n"
inline constexpr const char* WorkerTabs=FAE_WINDOW_GUARD FAE_ACTION_TOLD FAE_ACTIVE_TAB FAE_SYNC_STAMP R"JS((()=>{const S=globalThis.chrome&&chrome.storage;if(S&&S.sync&&S.onChanged)S.onChanged.addListener((c,area)=>{if(area==='sync')__faeStamp(Date.now())})})();
(()=>{const T=globalThis.chrome&&chrome.tabs;if(!T||!T.query)return;const own=q=>T0(q).then(l=>l.filter(t=>!__faeRelay(t))),T0=T.query.bind(T);
const pick=async q=>{if(!q||!q.active||!(q.currentWindow||q.lastFocusedWindow||q.windowId===-2))return own(q);
const r={...q};delete r.currentWindow;delete r.lastFocusedWindow;if(r.windowId===-2)delete r.windowId;
const at=await __faeActive(own);return at?(await own(r)).filter(t=>t.id===at.id):own(q)};
T.query=(q,cb)=>{const p=pick(q);if(typeof cb==='function'){p.then(cb,()=>cb([]));return}return p}})();
(()=>{const R=globalThis.chrome&&chrome.runtime;if(!R||!R.onInstalled)return;let known=null,until=0;
R.onInstalled.addListener(d=>{const fresh=d&&d.reason==='install';if(!fresh&&(!d||d.reason!=='update'))return;until=Date.now()+60000;
known=fetch(R.getURL('fae-known.txt')).then(async r=>r.ok&&(fresh||(await r.text()).trim()===R.getManifest().version),()=>false)});
const hush=(o,k,none)=>{if(!o||!o[k])return;const own=o[k].bind(o);o[k]=(...a)=>{if(!known||Date.now()>until)return own(...a);
const cb=typeof a[a.length-1]==='function'?a.pop():null,p=known.then(y=>y?none:own(...a));if(cb){p.then(cb,()=>cb());return}return p}};
// Its popup speaks: a person is there, what it opens now is asked for (« Log in » right after an install).
const asked=s=>{if(s&&!s.tab&&s.id===R.id&&(s.url||'').startsWith(R.getURL('')))known=null};
if(R.onMessage)R.onMessage.addListener((m,s)=>{asked(s)});if(R.onConnect)R.onConnect.addListener(p=>asked(p.sender));
hush(chrome.tabs,'create',{id:-1,windowId:-1,index:-1});hush(chrome.windows,'create',{id:-1,tabs:[]});hush(R,'openOptionsPage')})();
)JS";
// The end of WorkerTabs: a container installs the person's extensions again, and each would show its welcome page (or
// « what's new »). `fae-known.txt` says the profile itself has had them: there (WorkerKnown), and its version (WorkerSettled).
// The engine keeps the worker it has registered, `fae-tabs.js` included, across starts (measured, engine 159): a new
// WorkerTabs is only run once the extension is added again over itself, its data kept. `fae-engine.txt` says which one the
// profile's engine has (WorkerStale, WorkerLoaded); a container's mark carries it too (src/container-extensions.h).
inline const std::string& WorkerTag(){static const std::string tag=[]{std::uint32_t h=2166136261u;for(const char* p=WorkerTabs;*p;++p)h=(h^(unsigned char)*p)*16777619u;return std::to_string(h);}();return tag;}
inline std::wstring WorkerTagFile(const std::wstring& folder){return folder+L"\\fae-engine.txt";}
inline void WorkerLoaded(const std::wstring& folder){std::ofstream(std::filesystem::path(WorkerTagFile(folder)),std::ios::binary|std::ios::trunc)<<WorkerTag();}
inline bool WorkerWrapped(const std::wstring& folder){
    Manifest m;std::string error;if(!ReadManifest(folder,m,error))return false;const auto* b=m.json.Get("background");
    const std::string w=b&&b->IsObject()?Str(b->Get("service_worker")):std::string(),n="fae-worker.js";return w.size()>=n.size()&&w.compare(w.size()-n.size(),n.size(),n)==0;
}
inline bool WorkerStale(const std::wstring& folder){std::string has;return WorkerWrapped(folder)&&(!ReadFile(WorkerTagFile(folder),has,64)||has!=WorkerTag());}
inline void WrapWorker(const std::wstring& folder){
    Manifest m;std::string error,text;if(!ReadManifest(folder,m,error)||!ReadFile(folder+L"\\manifest.json",text,1u<<20))return;
    const auto* b=m.json.Get("background");if(!b||!b->IsObject())return;const std::string worker=Str(b->Get("service_worker")),clean=Clean(worker);std::wstring rel;
    if(clean.empty()||clean.find_first_of("\"\\'?#")!=std::string::npos||!SafeRelative(clean,rel))return;
    const size_t slash=clean.rfind('/');const std::string dir=slash==std::string::npos?"":clean.substr(0,slash+1),name=clean.substr(dir.size());
    const size_t key=text.find("\"service_worker\""),at=key==std::string::npos?key:text.find("\""+worker+"\"",key+16);if(at==std::string::npos||text.find("\"service_worker\"",key+1)!=std::string::npos)return;
    text.replace(at+1,worker.size(),dir+"fae-worker.js");StrictJson::Value v;if(!ParseJsonc(text,v)||!v.Get("background")||Str(v.Get("background")->Get("service_worker"))!=dir+"fae-worker.js")return;
    const std::wstring base=folder+L"\\"+rel.substr(0,rel.size()-Widen(name).size());
    auto write=[](const std::wstring& p,const std::string& s){std::ofstream out(std::filesystem::path(p),std::ios::binary|std::ios::trunc);out<<s;out.close();return (bool)out;};
    const bool module=Str(b->Get("type"))=="module";
    if(write(base+L"fae-tabs.js",WorkerTabs)&&write(base+L"fae-worker.js",module?"import './fae-tabs.js';\nimport './"+name+"';\n":"importScripts('fae-tabs.js','"+name+"');\n")&&write(folder+L"\\manifest.json",text))WorkerLoaded(folder);   // a new copy: the engine reads it as it is
}
// An extension the person already has: wrapped if an older Fae installed it, Fae's worker file up to date, marked known.
inline void WorkerKnown(const std::wstring& folder){
    if(GetFileAttributesW((folder+L"\\fae-known.txt").c_str())==INVALID_FILE_ATTRIBUTES)std::ofstream(std::filesystem::path(folder+L"\\fae-known.txt"),std::ios::binary)<<"1";
    auto worker=[&]{Manifest m;std::string error;if(!ReadManifest(folder,m,error))return std::string();const auto* b=m.json.Get("background");return b&&b->IsObject()?Str(b->Get("service_worker")):std::string();};
    auto wrapped=[](const std::string& w){const std::string n="fae-worker.js";return w.size()>=n.size()&&w.compare(w.size()-n.size(),n.size(),n)==0;};
    std::string w=worker();if(w.empty())return;if(!wrapped(w)){WrapWorker(folder);DeleteFileW(WorkerTagFile(folder).c_str());w=worker();if(!wrapped(w))return;}
    std::wstring rel;if(!SafeRelative(w,rel))return;const std::wstring tabs=folder+L"\\"+rel.substr(0,rel.size()-13)+L"fae-tabs.js";
    auto put=[](const std::wstring& p,const std::string& want){std::string has;if(ReadFile(p,has,1u<<20)&&has==want)return;std::ofstream(std::filesystem::path(p),std::ios::binary|std::ios::trunc)<<want;};
    put(tabs,WorkerTabs);
}
inline bool IsKnown(const std::wstring& folder){return GetFileAttributesW((folder+L"\\fae-known.txt").c_str())!=INVALID_FILE_ATTRIBUTES;}
// Once the profile's own copy has run: its welcome, or this version's page, is behind it. True when it was not known yet.
inline bool WorkerSettled(const std::wstring& folder){
    const bool fresh=!IsKnown(folder);Manifest m;std::string error,had;if(!ReadManifest(folder,m,error))return false;
    WorkerKnown(folder);const std::wstring file=folder+L"\\fae-known.txt";
    if(!m.version.empty()&&(!ReadFile(file,had,4096)||had!=m.version))std::ofstream(std::filesystem::path(file),std::ios::binary|std::ios::trunc)<<m.version;
    return fresh;
}
}
