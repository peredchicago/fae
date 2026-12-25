#pragma once
// The sites where nothing is blocked, as a list of hosts. Pure; tests/ad_hosts_test.cpp.
// An entry covers its subdomains, as the engine's rules do; « www. » and the port are left out.
#include <algorithm>
#include <string>
#include <vector>
#include "site-zoom.h"

namespace AdHosts {
using List = std::vector<std::wstring>;

inline bool Valid(const std::wstring& host) {
    if (host.empty() || host.size() > 253 || host.front() == L'.' || host.back() == L'.') return false;
    for (const wchar_t c : host) if (!((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'.' || c == L'-' || c == L'_')) return false;
    return true;
}
// The entry an address stands for; « » when it has none (not http(s), an IPv6 address).
inline std::wstring HostOf(const std::wstring& uri) {
    std::wstring host = SiteZoom::HostOf(uri);
    if (const size_t port = host.find(L':'); port != std::wstring::npos && host.front() != L'[') host.resize(port);
    if (host.compare(0, 4, L"www.") == 0 && host.find(L'.', 4) != std::wstring::npos) host.erase(0, 4);
    return Valid(host) ? host : std::wstring();
}
inline bool Covers(const std::wstring& entry, const std::wstring& host) {
    return host == entry || (host.size() > entry.size() && host[host.size() - entry.size() - 1] == L'.' && host.compare(host.size() - entry.size(), entry.size(), entry) == 0);
}
inline bool Has(const List& list, const std::wstring& host) {
    return !host.empty() && std::any_of(list.begin(), list.end(), [&](const std::wstring& e) { return Covers(e, host); });
}
// `off`: nothing blocked on `host` any more (its subdomains' own entries go, it covers them); else blocked again (every
// entry that covers it goes).
inline void Set(List& list, const std::wstring& host, bool off) {
    if (!Valid(host)) return;
    list.erase(std::remove_if(list.begin(), list.end(), [&](const std::wstring& e) { return off ? Covers(host, e) : Covers(e, host); }), list.end());
    if (off && !Has(list, host)) list.push_back(host);
    std::sort(list.begin(), list.end());
}
// File: one host per line; anything else in it is dropped.
inline List Parse(const std::string& bytes) {
    List list; std::wstring line;
    for (size_t i = 0; i <= bytes.size(); ++i) {
        if (i < bytes.size() && bytes[i] != '\n') { if (bytes[i] != '\r') line += static_cast<wchar_t>(static_cast<unsigned char>(bytes[i])); continue; }
        if (Valid(line) && !Has(list, line)) list.push_back(line);
        line.clear();
    }
    std::sort(list.begin(), list.end()); return list;
}
inline std::string Text(const List& list) { std::string out; for (const auto& h : list) { out.append(h.begin(), h.end()); out += '\n'; } return out; }

} // namespace AdHosts
