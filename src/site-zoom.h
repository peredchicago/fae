#pragma once
// Zoom remembered per site: as in Chromium, one zoom for every tab of the same host. Ctrl+wheel,
// Ctrl+plus / minus / 0 (the engine's own keys) change the tab's WebView2 ZoomFactor; Fae keeps the new factor for the
// page's host in this profile (<profile data>\site-zoom) and puts it back whenever a page of that host is shown
// (SourceChanged: the new document, before its first frame). A host without an entry gets the default zoom
// (Réglages › Affichage › Zoom des pages, settings.zoomPercent). Setting a host back to the default removes its entry.
// File: a header line, then « <host>\t<factor> » per line (factor with 4 decimals), hosts in lower case.
// Import: Brave / Chromium keep the zoom as a level (factor = 1.2 ^ level) under partition.per_host_zoom_levels of the
// profile's Preferences (FromPreferences reads a copy of that file).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwctype>
#include <map>
#include <string>

#include "strict-json.h"

namespace SiteZoom {

inline constexpr const char* Header = "fae-site-zoom 1";
inline constexpr const wchar_t* FileName = L"site-zoom";
inline constexpr double MinFactor = .25, MaxFactor = 5;
using Map = std::map<std::wstring, double>;   // host -> zoom factor (1 = 100 %)

inline bool Same(double a, double b) { return std::fabs(a - b) < 1e-3; }
inline int Percent(double factor) { return static_cast<int>(std::lround(factor * 100)); }

// The host a zoom belongs to: http(s) pages only (the home, internal and file pages keep the default), lower case,
// port kept (localhost:3000 and localhost:5173 are two sites, as in Chromium), no credentials.
inline std::wstring HostOf(const std::wstring& uri) {
    size_t start;
    if (uri.compare(0, 7, L"http://") == 0) start = 7;
    else if (uri.compare(0, 8, L"https://") == 0) start = 8;
    else return {};
    const size_t end = uri.find_first_of(L"/?#", start);
    std::wstring host = uri.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
    if (const size_t at = host.rfind(L'@'); at != std::wstring::npos) host = host.substr(at + 1);
    for (auto& c : host) c = static_cast<wchar_t>(std::towlower(c));
    if (host.empty() || host.size() > 253) return {};
    return host;
}

inline bool ValidHost(const std::wstring& host) {
    if (host.empty() || host.size() > 253) return false;
    for (const wchar_t c : host) if (!(std::iswalnum(c) || c == L'.' || c == L'-' || c == L':' || c == L'[' || c == L']' || c == L'_')) return false;
    return true;
}

inline std::string Utf8(const std::wstring& s) { std::string out; for (const wchar_t c : s) out += c < 0x80 ? static_cast<char>(c) : '?'; return out; }
inline std::wstring Wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }

inline Map Parse(const std::string& bytes) {
    Map map; size_t at = 0; bool first = true;
    while (at < bytes.size()) {
        size_t end = bytes.find('\n', at); if (end == std::string::npos) end = bytes.size();
        std::string line = bytes.substr(at, end - at); at = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (first) { first = false; if (line != Header) return {}; continue; }
        const size_t tab = line.find('\t'); if (tab == std::string::npos) continue;
        bool ascii = true; for (const char c : line) if (static_cast<unsigned char>(c) >= 0x80) ascii = false;
        if (!ascii) continue;
        const std::wstring host = Wide(line.substr(0, tab));
        char* stop = nullptr; const std::string value = line.substr(tab + 1); const double f = std::strtod(value.c_str(), &stop);
        if (stop == value.c_str() || !std::isfinite(f) || f < MinFactor || f > MaxFactor || !ValidHost(host)) continue;
        map[host] = f;
    }
    return map;
}

inline std::string Serialize(const Map& map) {
    std::string out = std::string(Header) + "\n";
    for (const auto& [host, f] : map) { char v[32]; std::snprintf(v, sizeof v, "%.4f", f); out += Utf8(host) + "\t" + v + "\n"; }
    return out;
}

// Sets (or, at the default, removes) a host's zoom; true when the map changed.
inline bool Set(Map& map, const std::wstring& host, double factor, double defaultFactor) {
    if (host.empty()) return false;
    const auto it = map.find(host);
    if (Same(factor, defaultFactor)) { if (it == map.end()) return false; map.erase(it); return true; }
    factor = std::clamp(factor, MinFactor, MaxFactor);
    if (it != map.end() && Same(it->second, factor)) return false;
    map[host] = factor; return true;
}

inline double FactorFor(const Map& map, const std::wstring& uri, double defaultFactor) {
    const auto host = HostOf(uri); if (host.empty()) return defaultFactor;
    const auto it = map.find(host); return it == map.end() ? defaultFactor : it->second;
}

// Chromium's zoom level -> factor (1.2 ^ level), rounded to the nearest whole percent as Chromium shows it.
inline double FromChromiumLevel(double level) { return std::clamp(std::round(std::pow(1.2, level) * 100) / 100, MinFactor, MaxFactor); }

// partition.per_host_zoom_levels of a Chromium « Preferences » document: either { host: level } (older) or
// { partition: { host: { "zoom_level": level, … } } } (current). Levels of 0 (100 %) are skipped. Returns how many
// hosts were read into `into` (an existing entry is replaced).
inline int FromPreferences(const StrictJson::Value& prefs, Map& into) {
    const auto* partition = prefs.Get("partition"); const auto* levels = partition ? partition->Get("per_host_zoom_levels") : nullptr;
    if (!levels || !levels->IsObject()) return 0;
    int n = 0;
    auto take = [&](const std::string& key, const StrictJson::Value& v) {
        double level;
        if (v.IsNumber()) level = v.number;
        else if (const auto* z = v.Get("zoom_level"); z && z->IsNumber()) level = z->number;
        else return false;
        const std::wstring host = HostOf(L"https://" + Wide(key));
        if (!ValidHost(host) || !std::isfinite(level) || std::fabs(level) < 1e-6) return true;
        into[host] = FromChromiumLevel(level); ++n; return true;
    };
    for (const auto& [key, v] : levels->members) {
        if (take(key, v)) continue;
        if (v.IsObject()) for (const auto& [host, entry] : v.members) take(host, entry);   // a partition's hosts
    }
    return n;
}

} // namespace SiteZoom
