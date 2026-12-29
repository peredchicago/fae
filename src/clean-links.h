#pragma once
// An address without its tracking parameters. Pure; tests/clean_links_test.cpp.
// Everywhere: parameters that only say where a click came from. Some sites: their own share marks (« si » is a share
// mark on YouTube and Spotify, and may mean anything elsewhere). Nothing else of the address changes: the other
// parameters keep their order and their exact spelling, the fragment stays.
#include <cwctype>
#include <initializer_list>
#include <string>

namespace CleanLinks {

inline std::wstring Lower(std::wstring s) { for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c)); return s; }
inline bool StartsWith(const std::wstring& s, const wchar_t* p) { return s.compare(0, std::char_traits<wchar_t>::length(p), p) == 0; }
inline bool In(const std::wstring& s, std::initializer_list<const wchar_t*> list) { for (auto* x : list) if (s == x) return true; return false; }
// `host` is `domain` or one of its subdomains.
inline bool On(const std::wstring& host, const std::wstring& domain) {
    return host == domain || (host.size() > domain.size() && host[host.size() - domain.size() - 1] == L'.' && host.compare(host.size() - domain.size(), domain.size(), domain) == 0);
}
inline bool Tracks(const std::wstring& host, const std::wstring& path, const std::wstring& name) {
    if (StartsWith(name, L"utm_") || StartsWith(name, L"__cft__") || StartsWith(name, L"hsa_")) return true;
    if (In(name, {L"fbclid", L"gclid", L"gclsrc", L"gbraid", L"wbraid", L"dclid", L"msclkid", L"yclid", L"ysclid", L"twclid", L"ttclid", L"igsh", L"igshid",
                  L"li_fat_id", L"mc_eid", L"mc_cid", L"_hsenc", L"_hsmi", L"__hssc", L"__hstc", L"__hsfp", L"hsctatracking", L"mkt_tok", L"vero_id", L"vero_conv",
                  L"oly_anon_id", L"oly_enc_id", L"rb_clickid", L"s_cid", L"wickedid", L"srsltid", L"epik", L"_openstat", L"ml_subscriber", L"ml_subscriber_hash",
                  L"mibextid", L"__tn__", L"_branch_match_id", L"_branch_referrer"})) return true;
    if (On(host, L"youtube.com") || host == L"youtu.be") return In(name, {L"si", L"pp", L"feature"});
    if (On(host, L"spotify.com")) return name == L"si";
    if (On(host, L"x.com") || On(host, L"twitter.com")) return In(name, {L"ref_src", L"ref_url"}) || (path.find(L"/status/") != std::wstring::npos && In(name, {L"s", L"t"}));
    if (On(host, L"tiktok.com")) return In(name, {L"_t", L"_r", L"is_from_webapp", L"is_copy_url", L"sender_device", L"sender_web_id", L"share_app_id", L"share_link_id", L"tt_from"});
    if (On(host, L"reddit.com")) return In(name, {L"share_id", L"rdt"});
    if (host.find(L"amazon.") != std::wstring::npos) return StartsWith(name, L"pd_rd_") || StartsWith(name, L"pf_rd_") || In(name, {L"ref_", L"content-id"});
    return false;
}
// A step of a sign-in: never touched. Changing the address means asking for the page a second time, as if typed (no
// referrer, « Sec-Fetch-Site: none »): YouTube's « /signin?…&feature=… », on every sign-in and every change of account,
// was asked twice, the second time without the referrer. Suspected, not proven, behind an account menu without its top.
inline bool SignIn(const std::wstring& host, const std::wstring& path) {
    if (In(host.substr(0, host.find(L'.')), {L"accounts", L"login", L"signin", L"auth", L"sso"})) return true;
    const std::wstring p = Lower(path) + L'/';
    for (size_t at = 0, end; (end = p.find(L'/', at)) != std::wstring::npos; at = end + 1)
        if (In(p.substr(at, end - at), {L"signin", L"sign-in", L"sign_in", L"login", L"log-in", L"log_in", L"signout", L"sign-out", L"logout", L"sso", L"saml", L"saml2",
                                        L"oauth", L"oauth2", L"openid", L"auth", L"authorize"})) return true;
    return false;
}
// The address as it should be; the same string when nothing tracks (the usual case: one pass over the query).
inline std::wstring Clean(const std::wstring& uri) {
    if (!StartsWith(uri, L"https://") && !StartsWith(uri, L"http://")) return uri;
    const size_t fragment = uri.find(L'#'), question = uri.find(L'?');
    if (question == std::wstring::npos || (fragment != std::wstring::npos && fragment < question)) return uri;
    const size_t start = uri.find(L"://") + 3, slash = uri.find_first_of(L"/?", start), end = fragment == std::wstring::npos ? uri.size() : fragment;
    std::wstring host = Lower(uri.substr(start, slash - start));
    if (const size_t at = host.rfind(L'@'); at != std::wstring::npos) host.erase(0, at + 1);
    if (const size_t port = host.rfind(L':'); port != std::wstring::npos && host.back() != L']') host.resize(port);
    const std::wstring path = uri.substr(slash, question - slash);
    if (SignIn(host, path)) return uri;
    std::wstring kept; bool changed = false, any = false;
    for (size_t at = question + 1; at <= end;) {
        size_t amp = uri.find(L'&', at); if (amp == std::wstring::npos || amp > end) amp = end;
        const std::wstring pair = uri.substr(at, amp - at); at = amp + 1;
        std::wstring name = Lower(pair.substr(0, pair.find(L'=')));
        for (size_t p; (p = name.find(L"%5b")) != std::wstring::npos;) name.replace(p, 3, L"[");
        if (Tracks(host, path, name)) { changed = true; continue; }
        if (any) kept += L'&';
        kept += pair; any = true;
    }
    if (!changed) return uri;
    return uri.substr(0, question) + (kept.empty() ? L"" : L"?" + kept) + (fragment == std::wstring::npos ? L"" : uri.substr(fragment));
}

}  // namespace CleanLinks
