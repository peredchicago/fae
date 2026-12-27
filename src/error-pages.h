#pragma once
#include "design-system.h"
// The pages Fae shows in place of a site that did not come (network errors, a refused certificate, « Ce site n'est pas
// sécurisé », and through Head() the crashed tab, src/crash-page.h): self-contained HTML documents shown with
// NavigateToString: a per-page random token, fonts and pictures as data: URIs, a strict CSP, no network.
// Buttons post a string (JSON) through chrome.webview.postMessage; ParseMessage() accepts it only with the right token and
// an allow-listed action. Every page-provided or URL-derived text is HTML-escaped (the URL cannot inject markup or script).
//
// Drawing (tour4 s1-t2, « Site introuvable »): no picture, a serif title 24/32, one sentence, the actions in a row; a name
// not found next to a site the person knows offers that site first, with their last pages there (real history, on this PC).
// Behaviour: offline reloads once when the network returns (the page first turns to the
// « Reprise » state); time-out retries automatically at 8, 16 and 32 s then stops; DNS and refused never
// auto-retry; focus starts on the primary action, Entrée triggers it, F5 / Ctrl+R = Réessayer.
#include <windows.h>
#include <WebView2.h>
#include <cstdint>
#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace NativeChrome {
// Restricted JSON: one flat object of string values (or a JSON string that contains one, as
// ICoreWebView2::get_WebMessageAsJson reports a posted string). Anything else is rejected.
namespace FlatJson {
inline bool Hex4(const std::wstring& s, size_t& i, unsigned& v) {
    if (i + 4 > s.size()) return false; v = 0;
    for (int k = 0; k < 4; ++k) { const wchar_t c = s[i++]; v <<= 4; if (c >= L'0' && c <= L'9') v |= c - L'0'; else if (c >= L'a' && c <= L'f') v |= c - L'a' + 10; else if (c >= L'A' && c <= L'F') v |= c - L'A' + 10; else return false; }
    return true;
}
inline void Space(const std::wstring& s, size_t& i) { while (i < s.size() && (s[i] == L' ' || s[i] == L'\t' || s[i] == L'\r' || s[i] == L'\n')) ++i; }
inline bool String(const std::wstring& s, size_t& i, std::wstring& out, size_t cap) {
    if (i >= s.size() || s[i] != L'"') return false; ++i; out.clear();
    while (i < s.size()) {
        const wchar_t c = s[i++];
        if (c == L'"') return true;
        if (c < 0x20) return false;
        if (c != L'\\') { out += c; } else {
            if (i >= s.size()) return false; const wchar_t e = s[i++];
            switch (e) {
            case L'"': out += L'"'; break; case L'\\': out += L'\\'; break; case L'/': out += L'/'; break;
            case L'b': out += L'\b'; break; case L'f': out += L'\f'; break; case L'n': out += L'\n'; break; case L'r': out += L'\r'; break; case L't': out += L'\t'; break;
            case L'u': { unsigned v = 0; if (!Hex4(s, i, v)) return false; out += static_cast<wchar_t>(v); break; }
            default: return false;
            }
        }
        if (out.size() > cap) return false;
    }
    return false;
}
// `maxLength` bounds the whole message, `maxKeys` the members.
inline std::optional<std::map<std::wstring, std::wstring>> Parse(std::wstring s, size_t maxLength = 1024, size_t maxKeys = 8) {
    if (s.size() > maxLength) return std::nullopt;
    size_t i = 0; Space(s, i);
    if (i < s.size() && s[i] == L'"') { std::wstring inner; if (!String(s, i, inner, maxLength)) return std::nullopt; Space(s, i); if (i != s.size()) return std::nullopt; s = inner; i = 0; Space(s, i); }
    if (i >= s.size() || s[i] != L'{') return std::nullopt; ++i;
    std::map<std::wstring, std::wstring> out; Space(s, i);
    if (i < s.size() && s[i] == L'}') { ++i; Space(s, i); return i == s.size() ? std::optional<std::map<std::wstring, std::wstring>>(out) : std::nullopt; }
    for (;;) {
        std::wstring key, value; Space(s, i);
        if (!String(s, i, key, 64)) return std::nullopt; Space(s, i);
        if (i >= s.size() || s[i] != L':') return std::nullopt; ++i; Space(s, i);
        if (!String(s, i, value, maxLength)) return std::nullopt;
        if (out.count(key) || out.size() >= maxKeys) return std::nullopt;
        out[key] = value; Space(s, i);
        if (i < s.size() && s[i] == L',') { ++i; continue; }
        if (i < s.size() && s[i] == L'}') { ++i; break; }
        return std::nullopt;
    }
    Space(s, i); if (i != s.size()) return std::nullopt;
    return out;
}
// Token comparison without an early exit on the first differing character.
inline bool SameToken(const std::wstring& a, const std::wstring& b) {
    if (a.empty() || a.size() != b.size()) return false;
    unsigned diff = 0; for (size_t k = 0; k < a.size(); ++k) diff |= static_cast<unsigned>(a[k] ^ b[k]); return diff == 0;
}
// Only `allowed` members may appear; `required` must.
inline bool OnlyKeys(const std::map<std::wstring, std::wstring>& m, std::initializer_list<const wchar_t*> allowed, std::initializer_list<const wchar_t*> required) {
    for (auto& kv : m) { bool ok = false; for (auto* k : allowed) if (kv.first == k) ok = true; if (!ok) return false; }
    for (auto* k : required) if (!m.count(k)) return false;
    return true;
}
}
namespace WebText {
inline std::wstring Html(const std::wstring& s) {
    std::wstring r; r.reserve(s.size());
    for (wchar_t c : s) switch (c) { case L'&': r += L"&amp;"; break; case L'<': r += L"&lt;"; break; case L'>': r += L"&gt;"; break; case L'"': r += L"&quot;"; break; case L'\'': r += L"&#39;"; break; default: r += c < 0x20 ? L' ' : c; }
    return r;
}
// A JS string literal body (inside "…"): no quote, backslash, line terminator or "</script>" escapes.
inline std::wstring Js(const std::wstring& s) {
    static const wchar_t* hex = L"0123456789abcdef"; std::wstring r; r.reserve(s.size() + 8);
    for (wchar_t c : s) {
        if (c == L'\\') r += L"\\\\"; else if (c == L'"') r += L"\\\""; else if (c == L'\'') r += L"\\'";
        else if (c < 0x20 || c == 0x2028 || c == 0x2029 || c == L'<' || c == L'>' || c == L'&' || c == 0x7F) { r += L"\\u"; for (int k = 12; k >= 0; k -= 4) r += hex[(c >> k) & 15]; }
        else r += c;
    }
    return r;
}
}

namespace ErrorPages {
enum class Kind { Offline, NameNotResolved, Refused, TimedOut, Reset, Unreachable, Generic, Certificate };
enum class Action { Retry, Back, Details, Search, NetworkSettings, AutoRetry, Copy, Protection, Nearby, Page0, Page1, Page2 };   // Protection: Réglages › Confidentialité (QA Adresse 6)
// One of the person's last pages on the nearby site: its picture when an open tab has one in memory, else its icon.
struct Recent { std::wstring title, when, picture, icon; };
inline constexpr size_t recentCount = 3;
// Optional richer content. Fonts are data: URIs (main's DataUri of assets\fonts\*.ttf).
struct Extras {
    std::wstring fontRegular, fontMedium, fontSemiBold, fontTitle, fontMono;   // Geist 400 / 500 / 600, Instrument Serif (titles), JetBrains Mono (only on a page with a sheet)
    std::wstring theme;         // the window's colours, as « --piece:#1A1522;… » (Head's variables); empty: Nuit violette
    std::wstring nearby;        // name not found: a host the person knows, one or two letters away (NearHost)
    std::vector<Recent> recent; // their last pages there, at most `recentCount`
    std::wstring code;          // sheet « Code »: ERR_CONNECTION_REFUSED (certificate pages: CertificateCode)
    std::wstring address;       // sheet « Adresse »: the host:port that was tried (AddressOf)
    std::wstring tries;         // sheet « Essai »: « 2e tentative · 14:32 » (TriesText)
    int triesCount = 0;         // the same attempt as a number: the time-out's row counts down (« 3e tentative · nouvel essai dans 16 s »)
    int attempt = 0;            // automatic retries already made (time-out: 8, 16, 32 s, then none)
    bool restored = false;      // offline page: the network came back, reloading
    bool reducedMotion = false;
    std::wstring engine;        // name not found: the search engine's name, empty for a custom one
    std::wstring issuer;        // Certificate: the refused certificate's issuer (shown as text, bounded)
    int certStatus = -1;        // Certificate: the engine's status (cause and code)
    int webStatus = -1;         // Generic (QA Adresse 6): the WebView2 status, which with `code` gives the reason
};
// Server certificate statuses (TLS refused by the engine, never bypassed).
inline bool IsCertificate(int status) {
    switch (status) {
    case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_COMMON_NAME_IS_INCORRECT: case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_EXPIRED:
    case COREWEBVIEW2_WEB_ERROR_STATUS_CLIENT_CERTIFICATE_CONTAINS_ERRORS: case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_REVOKED:
    case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_IS_INVALID: return true;
    default: return false;
    }
}
// The refused request is the navigation's own URL (scheme/host/port/path, case-insensitive scheme+host).
inline bool CertificateMatches(int recordedStatus, const std::wstring& requestUri, const std::wstring& target) {
    if (recordedStatus < 0 || requestUri.empty() || target.empty()) return false;
    auto norm = [](std::wstring u) { const auto s = u.find(L"://"); if (s == std::wstring::npos) return u; auto end = u.find_first_of(L"/?#", s + 3); if (end == std::wstring::npos) { u += L"/"; end = u.size() - 1; } for (size_t i = 0; i < end; ++i) u[i] = static_cast<wchar_t>(towlower(u[i])); const auto h = u.find(L'#'); return h == std::wstring::npos ? u : u.substr(0, h); };
    return norm(requestUri) == norm(target);
}
// Plain-language cause of a refused server certificate.
inline std::wstring CertificateCause(int status) {
    switch (status) {
    case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_COMMON_NAME_IS_INCORRECT: return TR(error_cert_wrong_name);
    case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_EXPIRED: return TR(error_cert_expired);
    case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_REVOKED: return TR(error_cert_revoked);
    case COREWEBVIEW2_WEB_ERROR_STATUS_CLIENT_CERTIFICATE_CONTAINS_ERRORS: return TR(error_cert_client_errors);
    default: return TR(error_cert_invalid);   // CERTIFICATE_IS_INVALID is generic: no finer cause claimed
    }
}
// The engine's own status name (COREWEBVIEW2_WEB_ERROR_STATUS_*): exactly what WebView2 reports,
// never a guessed Chromium NET:: code (the SDK does not expose it). No « WebView2 : » prefix (#121, sheet B).
inline const wchar_t* CertificateCode(int status) {
    switch (status) {
    case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_COMMON_NAME_IS_INCORRECT: return L"CERTIFICATE_COMMON_NAME_IS_INCORRECT";
    case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_EXPIRED: return L"CERTIFICATE_EXPIRED";
    case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_REVOKED: return L"CERTIFICATE_REVOKED";
    case COREWEBVIEW2_WEB_ERROR_STATUS_CLIENT_CERTIFICATE_CONTAINS_ERRORS: return L"CLIENT_CERTIFICATE_CONTAINS_ERRORS";
    default: return L"CERTIFICATE_IS_INVALID";
    }
}
inline constexpr int AutoRetryDelaysSeconds[] = {8, 16, 32};
inline int AutoRetryDelay(Kind kind, int attempt) { return kind == Kind::TimedOut && attempt >= 0 && attempt < 3 ? AutoRetryDelaysSeconds[attempt] : 0; }

// True when the failure gets our page; false leaves the engine's own (cancelled navigations,
// certificate errors handled by the HTTPS logic, authentication challenges).
inline bool Handles(int status) {
    switch (status) {
    case COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED:
    case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_COMMON_NAME_IS_INCORRECT: case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_EXPIRED:
    case COREWEBVIEW2_WEB_ERROR_STATUS_CLIENT_CERTIFICATE_CONTAINS_ERRORS: case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_REVOKED:
    case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_IS_INVALID:
    case COREWEBVIEW2_WEB_ERROR_STATUS_VALID_AUTHENTICATION_CREDENTIALS_REQUIRED: case COREWEBVIEW2_WEB_ERROR_STATUS_VALID_PROXY_AUTHENTICATION_REQUIRED:
        return false;
    default: return true;
    }
}
// A failed navigation whose document IS the server's own answer: WebView2 reports IsSuccess FALSE for an
// HTTP 4xx/5xx response (ICoreWebView2NavigationCompletedEventArgs::IsSuccess: « HTTP server responds with
// 4xx »), with WebErrorStatus UNKNOWN, and its document is the page the site sent (a 403 challenge, a 404, a
// 503 maintenance page...). HttpStatusCode (args2) is 0 when no response was received (DNS, refused,
// reset...) and a success code for a cut response: those stay transport failures. Only UNKNOWN + a real
// 4xx/5xx keeps the site's page; any other status (certificate, reset, aborted, timeout...) is unchanged.
inline bool KeepsServerPage(bool success, int webErrorStatus, int httpStatusCode) {
    return !success && webErrorStatus == COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN && httpStatusCode >= 400 && httpStatusCode <= 599;
}
inline Kind Classify(int status, bool online) {
    if (!online || status == COREWEBVIEW2_WEB_ERROR_STATUS_DISCONNECTED) return Kind::Offline;
    switch (status) {
    case COREWEBVIEW2_WEB_ERROR_STATUS_HOST_NAME_NOT_RESOLVED: return Kind::NameNotResolved;
    case COREWEBVIEW2_WEB_ERROR_STATUS_CANNOT_CONNECT: return Kind::Refused;
    case COREWEBVIEW2_WEB_ERROR_STATUS_TIMEOUT: return Kind::TimedOut;
    case COREWEBVIEW2_WEB_ERROR_STATUS_CONNECTION_RESET: case COREWEBVIEW2_WEB_ERROR_STATUS_CONNECTION_ABORTED: return Kind::Reset;
    case COREWEBVIEW2_WEB_ERROR_STATUS_SERVER_UNREACHABLE: return Kind::Unreachable;
    case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_COMMON_NAME_IS_INCORRECT: case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_EXPIRED:
    case COREWEBVIEW2_WEB_ERROR_STATUS_CLIENT_CERTIFICATE_CONTAINS_ERRORS: case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_REVOKED:
    case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_IS_INVALID: return Kind::Certificate;
    default: return Kind::Generic;
    }
}
inline const wchar_t* Code(int status) {
    switch (status) {
    case COREWEBVIEW2_WEB_ERROR_STATUS_HOST_NAME_NOT_RESOLVED: return L"ERR_NAME_NOT_RESOLVED";
    case COREWEBVIEW2_WEB_ERROR_STATUS_CANNOT_CONNECT: return L"ERR_CONNECTION_FAILED";   // measured (status_probe.py): a refusal is UNKNOWN
    case COREWEBVIEW2_WEB_ERROR_STATUS_TIMEOUT: return L"ERR_TIMED_OUT";
    case COREWEBVIEW2_WEB_ERROR_STATUS_CONNECTION_RESET: return L"ERR_CONNECTION_RESET";
    case COREWEBVIEW2_WEB_ERROR_STATUS_CONNECTION_ABORTED: return L"ERR_CONNECTION_ABORTED";
    case COREWEBVIEW2_WEB_ERROR_STATUS_SERVER_UNREACHABLE: return L"ERR_ADDRESS_UNREACHABLE";
    case COREWEBVIEW2_WEB_ERROR_STATUS_DISCONNECTED: return L"ERR_INTERNET_DISCONNECTED";
    default: return L"ERR_FAILED";
    }
}
// WebView2 reports a refused connection as UNKNOWN with no HTTP status (WebErrorStatus 0), like ERR_FAILED,
// ERR_ACCESS_DENIED or ERR_BLOCKED_BY_CLIENT; only ERR_CONNECTION_FAILED is CANNOT_CONNECT (measured on the real
// engine: tests/error-pages/status_probe.py, 24/11). The engine's own error document (chrome-error:, which no site
// page can be) names the real error, so main reads it before choosing the page: EngineErrorCodeScript() returns
// the code it shows (« ERR_CONNECTION_REFUSED »), or "" for any other document.
inline const wchar_t* EngineErrorCodeScript() {
    return L"location.protocol==='chrome-error:'&&document.body?((document.body.innerText.match(/\\bERR_[A-Z_]{2,60}\\b/)||[''])[0]):''";
}
// The script's JSON result → the code, only when it is exactly ERR_ + capitals / underscores (else "").
inline std::wstring EngineErrorCode(const std::wstring& json) {
    if (json.size() < 8 || json.size() > 70 || json.front() != L'"' || json.back() != L'"') return L"";
    const std::wstring code = json.substr(1, json.size() - 2);
    if (code.compare(0, 4, L"ERR_") != 0) return L"";
    for (wchar_t c : code) if (!((c >= L'A' && c <= L'Z') || c == L'_')) return L"";
    return code;
}
// The status the pages use: a refusal the engine left UNKNOWN is a connection that could not be made.
inline int RefineUnknown(int status, int httpStatusCode, const std::wstring& engineCode) {
    return status == COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN && httpStatusCode == 0 && engineCode == L"ERR_CONNECTION_REFUSED" ? COREWEBVIEW2_WEB_ERROR_STATUS_CANNOT_CONNECT : status;
}
// « HTTPS uniquement »: the https:// attempt failed to connect (DNS, TCP, TLS, certificate, refused, an engine
// UNKNOWN without any answer): the « Ce site n'est pas sécurisé » page. Offline, cancelled, authentication and a
// real HTTP answer (UNKNOWN + 4xx/5xx: the site answered over https) keep their own page.
inline bool UpgradeFallsBack(int status, int httpStatusCode) {
    switch (status) {
    case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_COMMON_NAME_IS_INCORRECT: case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_EXPIRED:
    case COREWEBVIEW2_WEB_ERROR_STATUS_CLIENT_CERTIFICATE_CONTAINS_ERRORS: case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_REVOKED:
    case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_IS_INVALID: case COREWEBVIEW2_WEB_ERROR_STATUS_SERVER_UNREACHABLE:
    case COREWEBVIEW2_WEB_ERROR_STATUS_TIMEOUT: case COREWEBVIEW2_WEB_ERROR_STATUS_ERROR_HTTP_INVALID_SERVER_RESPONSE:
    case COREWEBVIEW2_WEB_ERROR_STATUS_CONNECTION_ABORTED: case COREWEBVIEW2_WEB_ERROR_STATUS_CONNECTION_RESET:
    case COREWEBVIEW2_WEB_ERROR_STATUS_CANNOT_CONNECT: case COREWEBVIEW2_WEB_ERROR_STATUS_HOST_NAME_NOT_RESOLVED:
    case COREWEBVIEW2_WEB_ERROR_STATUS_REDIRECT_FAILED: case COREWEBVIEW2_WEB_ERROR_STATUS_UNEXPECTED_ERROR:
        return true;
    case COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN: return httpStatusCode == 0;
    default: return false;
    }
}
// Host shown in the copy: « lemonde.fr » for https://www.lemonde.fr/planete/, port kept
// (« localhost:3000 »); the raw text when it is not a URL.
inline std::wstring HostOf(const std::wstring& url) {
    size_t start = url.find(L"://"); start = start == std::wstring::npos ? 0 : start + 3;
    size_t end = url.find_first_of(L"/?#", start); std::wstring host = url.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
    if (const size_t at = host.rfind(L'@'); at != std::wstring::npos) host = host.substr(at + 1);  // never show credentials
    if (host.size() > 4 && (host.compare(0, 4, L"www.") == 0 || host.compare(0, 4, L"WWW.") == 0)) host = host.substr(4);
    if (host.size() > 253) host = host.substr(0, 253) + L"…";
    return host.empty() ? url.substr(0, 253) : host;
}
// « Cette page ne s’est pas chargée » names the page, not only the site (« exemple.fr/rapport »):
// the host as HostOf, then the path without query or fragment, no trailing slash, bounded.
inline std::wstring HostPathOf(const std::wstring& url) {
    const std::wstring host = HostOf(url);
    const size_t s = url.find(L"://"); if (s == std::wstring::npos) return host;
    const size_t p = url.find(L'/', s + 3); if (p == std::wstring::npos) return host;
    const size_t e = url.find_first_of(L"?#", p);
    std::wstring path = url.substr(p, e == std::wstring::npos ? std::wstring::npos : e - p);
    while (!path.empty() && path.back() == L'/') path.pop_back();
    std::wstring r = host + path;
    if (r.size() > 120) r = r.substr(0, 120) + L"…";
    return r;
}
// Sheet « Adresse »: the authority that was tried, credentials removed, with its port (the scheme's
// default when the URL has none): « localhost:3000 », « www.lemonde.fr:443 ». The board's resolved IP and
// « sans proxy » are not reported by WebView2 for a failed navigation, so they are never claimed.
inline std::wstring AddressOf(const std::wstring& url) {
    const size_t s = url.find(L"://"); if (s == std::wstring::npos) return L"";
    std::wstring scheme = url.substr(0, s); for (auto& ch : scheme) ch = static_cast<wchar_t>(towlower(ch));
    const size_t end = url.find_first_of(L"/?#", s + 3);
    std::wstring a = url.substr(s + 3, end == std::wstring::npos ? std::wstring::npos : end - s - 3);
    if (const size_t at = a.rfind(L'@'); at != std::wstring::npos) a = a.substr(at + 1);
    if (a.empty()) return L"";
    const size_t close = a.rfind(L']'), colon = a.rfind(L':');
    if (colon == std::wstring::npos || (close != std::wstring::npos && colon < close)) { if (scheme == L"https") a += L":443"; else if (scheme == L"http") a += L":80"; }
    if (a.size() > 253) a = a.substr(0, 253) + L"…";
    return a;
}
// Sheet « Essai »: the attempt (consecutive failures of this address in the tab) and the local time.
inline std::wstring TriesText(int tries, const std::wstring& clock) {
    std::wstring s = tries <= 1 ? std::wstring(TR(error_attempt_first)) : TRF(error_attempt_nth, std::to_wstring(tries));
    if (!clock.empty()) s += L" · " + clock;
    return s;
}
// `body` is a whole sentence: {0} is the host (escaped, then set in bold by Html()), {1} the certificate cause.
struct Copy { std::wstring title, body, primary, secondary; Action primaryAction = Action::Retry, secondaryAction = Action::Details; };
// `engine`: the search engine's name on the button (the address is already in the sentence above it); empty: a custom one.
inline Copy CopyFor(Kind kind, const std::wstring& engine = L"") {
    switch (kind) {
    case Kind::Offline: return {TR(error_offline_title), TR(error_offline_body), TR(downloads_action_retry), TR(error_network_settings), Action::Retry, Action::NetworkSettings};
    case Kind::NameNotResolved: return {TR(error_dns_title), TR(error_dns_body), engine.empty() ? std::wstring(TR(error_search_custom)) : TRF(error_search_on, engine), TR(downloads_action_retry), Action::Search, Action::Retry};
    case Kind::Refused: return {TR(error_refused_title), TR(error_refused_body), TR(downloads_action_retry), TR(error_details)};
    case Kind::TimedOut: return {TR(error_timeout_title), TR(error_timeout_body), TR(error_retry_now), TR(error_details)};
    case Kind::Reset: return {TR(error_reset_title), TR(error_reset_body), TR(downloads_action_retry), TR(error_details)};
    // TLS refused (never bypassed): no « continuer », no http; Retour first (trying again rarely helps), or a real new attempt.
    case Kind::Certificate: return {TR(error_cert_title), TR(error_cert_body), TR(common_back), TR(downloads_action_retry), Action::Back, Action::Retry};
    case Kind::Unreachable: return {TR(error_unreachable_title), TR(error_unreachable_body), TR(downloads_action_retry), TR(error_details)};
    default: return {TR(error_generic_title), TR(error_generic_body), TR(downloads_action_retry), TR(error_details)};
    }
}
// QA Adresse 6 (Designer 17/12): « Cette page ne s’est pas chargée » says why when the engine's code (or the WebView2
// status) tells it; the code itself stays in « Détails techniques ». A protection block offers its settings (trying again
// would change nothing); an unreadable answer names the site, not the page; anything else a neutral sentence.
enum class GenericCause { Blocked, Denied, Unreadable, Unknown };
inline GenericCause GenericCauseOf(const std::wstring& code, int status) {
    if (code == L"ERR_BLOCKED_BY_CLIENT") return GenericCause::Blocked;
    if (code == L"ERR_ACCESS_DENIED") return GenericCause::Denied;
    if (code == L"ERR_INVALID_RESPONSE" || code == L"ERR_EMPTY_RESPONSE" || status == COREWEBVIEW2_WEB_ERROR_STATUS_ERROR_HTTP_INVALID_SERVER_RESPONSE) return GenericCause::Unreadable;
    return GenericCause::Unknown;
}
inline Copy GenericCopy(GenericCause cause) {
    switch (cause) {
    case GenericCause::Blocked: return {TR(error_blocked_title), TR(error_blocked_body), TR(error_protection_settings), TR(error_details), Action::Protection, Action::Details};
    case GenericCause::Denied: return {TR(error_denied_title), TR(error_denied_body), TR(downloads_action_retry), TR(error_details)};
    case GenericCause::Unreadable: return {TR(error_unreadable_title), TR(error_unreadable_body), TR(downloads_action_retry), TR(error_details)};
    default: return {TR(error_generic_title), TR(error_generic_body), TR(downloads_action_retry), TR(error_details)};
    }
}
inline const wchar_t* ActionName(Action a) {
    switch (a) { case Action::Retry: return L"retry"; case Action::Back: return L"back"; case Action::Details: return L"details"; case Action::Search: return L"search"; case Action::NetworkSettings: return L"network"; case Action::Protection: return L"protection"; case Action::AutoRetry: return L"autoRetry"; case Action::Nearby: return L"nearby"; case Action::Page0: return L"page0"; case Action::Page1: return L"page1"; case Action::Page2: return L"page2"; case Action::Copy: return L"copy"; }
    return L"";
}

// i18n-exempt-begin: SVG markup (path data, no text)
// The sheet's copy button: 14 px, #FFFFFF80.
inline const wchar_t* IconCopy() {
    return LR"SVG(<svg width="14" height="14" viewBox="0 0 256 256" aria-hidden="true" focusable="false"><path d="M216,28H88A12,12,0,0,0,76,40V76H40A12,12,0,0,0,28,88V216a12,12,0,0,0,12,12H168a12,12,0,0,0,12-12V180h36a12,12,0,0,0,12-12V40A12,12,0,0,0,216,28ZM156,204H52V100H156Zm48-48H180V88a12,12,0,0,0-12-12H100V52H204Z" fill="#FFFFFF80"/></svg>)SVG";
}
// The copy button's « Copié » glyph, shown 1.5 s after a copy.
inline const wchar_t* IconCopied() {
    return LR"SVG(<svg class="ok" width="14" height="14" viewBox="0 0 256 256" aria-hidden="true" focusable="false"><path d="M232.49,80.49l-128,128a12,12,0,0,1-17,0l-56-56a12,12,0,1,1,17-17L96,183,215.51,63.51a12,12,0,0,1,17,17Z" fill="#FFFFFF"/></svg>)SVG";
}
// i18n-exempt-end
// Letters to change, add, drop or swap to go from `a` to `b`, `cap` + 1 when there are more.
inline int Distance(const std::wstring& a, const std::wstring& b, int cap) {
    if (a.size() > b.size() + static_cast<size_t>(cap) || b.size() > a.size() + static_cast<size_t>(cap)) return cap + 1;
    std::vector<int> before, last(b.size() + 1), now(b.size() + 1);
    for (size_t j = 0; j <= b.size(); ++j) last[j] = static_cast<int>(j);
    for (size_t i = 1; i <= a.size(); ++i) {
        now[0] = static_cast<int>(i); int least = now[0];
        for (size_t j = 1; j <= b.size(); ++j) {
            now[j] = std::min({last[j] + 1, now[j - 1] + 1, last[j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1)});
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) now[j] = std::min(now[j], before[j - 2] + 1);
            least = std::min(least, now[j]);
        }
        if (least > cap) return cap + 1;
        before = last; last = now;
    }
    return std::min(last[b.size()], cap + 1);
}
// The known host nearest to the one that was not found (« fr.wikipdia.org » -> « fr.wikipedia.org »): one letter away, two for
// a long name; the most visited wins a tie. Empty when none is that close. `known`: host and visits.
inline std::wstring NearHost(const std::wstring& failed, const std::vector<std::pair<std::wstring, int>>& known) {
    if (failed.size() < 8 || failed.find(L':') != std::wstring::npos) return L"";
    const int cap = failed.size() >= 12 ? 2 : 1; int best = cap + 1, visits = 0; std::wstring host;
    for (const auto& k : known) { if (k.first == failed) continue; const int d = Distance(failed, k.first, cap); if (d < best || (d == best && d <= cap && k.second > visits)) { best = d; visits = k.second; host = k.first; } }
    return best <= cap ? host : L"";
}

// ---- Page shell shared by the error pages and the « Ce site n'est pas sécurisé » page.
// `uri` is a data: URI; its type says the format (font/ttf: Geist, Instrument Serif, the JetBrains Mono subset).
inline std::wstring Face(const wchar_t* family, const std::wstring& uri, const wchar_t* weight) {
    const wchar_t* format = uri.rfind(L"data:font/woff2", 0) == 0 ? L"woff2" : L"truetype";
    return std::wstring(L"@font-face{font-family:\"") + family + L"\";src:url(" + uri + L") format(\"" + format + L"\");font-weight:" + weight + L";font-display:block}";
}
inline std::wstring Head(const std::wstring& title, const Extras& x, bool mono) {
    std::wstring h = std::wstring(L"<!doctype html><html lang=\"") + (I18n::Current() == I18n::Locale::En ? L"en" : L"fr") + LR"("><meta charset="utf-8"><meta name="color-scheme" content="dark">)"
        LR"(<meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; font-src data:; img-src data:">)";
    h += L"<title>" + WebText::Html(title) + L"</title><style>:root{--piece:#1A1522;--cadre:#2B2340;--creux:#28203B;--trait:#352D4B;--survol:#403757;--appui:#51486A;--lavande:#C9B6FF;--texte:#F7F3FC;--texte2:#CFC5DE;--accent:#FFA98A;--accent-survol:#FFBDA3;--accent-appui:#EF9D80;--accent-encre:#2A1A12;" + Design::Radius::Css() + x.theme + L"}";
    if (!x.fontRegular.empty()) h += Face(L"Geist", x.fontRegular, L"400");
    if (!x.fontMedium.empty()) h += Face(L"Geist", x.fontMedium, x.fontSemiBold.empty() ? L"500 600" : L"500");
    if (!x.fontSemiBold.empty()) h += Face(L"Geist", x.fontSemiBold, L"600");
    if (!x.fontTitle.empty()) h += Face(L"Instrument Serif", x.fontTitle, L"400");
    if (mono && !x.fontMono.empty()) h += Face(L"JetBrains Mono", x.fontMono, L"400");
    h += LR"CSS(
html,body{margin:0;height:100%;background:var(--piece);color:var(--texte);font-family:"Geist",system-ui,sans-serif;font-synthesis:none;-webkit-font-smoothing:antialiased}
body{display:flex;align-items:center;justify-content:center;padding:0 16px;box-sizing:border-box}
main{width:100%;max-width:480px;display:flex;flex-direction:column;align-items:center;gap:20px;text-align:center;overflow-wrap:anywhere}
.text{display:flex;flex-direction:column;align-items:center;gap:8px;max-width:100%}
h1{margin:0;font-family:"Instrument Serif",Georgia,serif;font-size:24px;line-height:32px;font-weight:400;text-wrap:balance}
p{margin:0;font-size:14px;line-height:20px;color:var(--texte2);text-wrap:balance}
p b{font-weight:400;color:var(--texte)}
.actions{display:flex;flex-direction:row;flex-wrap:nowrap;justify-content:center;gap:8px;max-width:100%}
button{height:34px;padding:0 14px;border:0;border-radius:var(--rc);font:inherit;font-size:14px;line-height:34px;font-weight:500;cursor:pointer;flex:0 1 auto;min-width:0;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
button:focus-visible{outline:1.5px solid var(--lavande);outline-offset:2px}
button[data-action=retry]{flex-shrink:0}
@media (max-width:479px){.actions{flex-direction:column;align-items:stretch;width:100%}}
.primary{background:var(--accent);color:var(--accent-encre)}.primary:hover{background:var(--accent-survol)}.primary:active{background:var(--accent-appui)}
.primary[aria-disabled=true]{opacity:.6;cursor:default}
.quiet{background:none;color:var(--texte2)}.quiet:hover{background:var(--creux)}.quiet:active,.quiet[aria-expanded=true]{background:var(--cadre)}
.secondary{background:var(--cadre);color:var(--texte)}.secondary:hover{background:var(--survol)}.secondary:active,.secondary[aria-expanded=true]{background:var(--appui)}
)CSS";
    return h;
}
// « Détails techniques »: a hollow of rows 12 / 12, the name 64 wide; the code in JetBrains Mono on one line with its copy
// button. 340 wide, 420 when the code does not fit (29 characters at 7.2 DIP).
inline constexpr size_t SheetCodeFit = 29;
inline const wchar_t* SheetCss() {
    return LR"CSS(
.sheet{width:340px;max-width:100%;box-sizing:border-box;border-radius:var(--rf);background:var(--creux);display:flex;flex-direction:column;text-align:left}
.sheet.wide{width:420px}.sheet[hidden]{display:none}
.row{display:flex;align-items:center;gap:12px;padding:12px}
.sep{display:block;flex:none;height:1px;margin:0 12px;background:var(--trait)}
.k{flex:none;width:64px;font-size:12px;line-height:18px;color:var(--texte2)}
.v{flex:1 1 0;min-width:0;font-size:14px;line-height:18px;color:var(--texte)}
.v.code{overflow:clip;white-space:pre;font-family:"JetBrains Mono",system-ui,sans-serif;font-size:12px;overflow-wrap:normal}
.cp{position:relative;flex:none;width:16px;height:18px;display:flex;align-items:center;justify-content:center}
.sheet button{flex:none;width:20px;height:20px;padding:0;border-radius:calc(var(--rc)*.4);background:none;display:flex;align-items:center;justify-content:center;line-height:0;overflow:visible}
.sheet button svg path{fill:color-mix(in srgb,var(--texte) 50.2%,transparent)}.sheet button .ok{display:none}
.sheet button:hover{background:color-mix(in srgb,var(--texte) 7.84%,transparent)}.sheet button:hover svg path,.sheet button:focus-visible svg path{fill:color-mix(in srgb,var(--texte) 80%,transparent)}
.sheet button:active,.sheet button.done{background:color-mix(in srgb,var(--texte) 14.12%,transparent)}.sheet button:active svg path,.sheet button.done svg path{fill:var(--texte)}
.sheet button.done .cc{display:none}.sheet button.done .ok{display:block}
.tip{position:absolute;top:calc(100% + 6px);left:50%;transform:translateX(calc(-50% + var(--dx,0px)));height:28px;box-sizing:border-box;padding:0 8px;border-radius:var(--rc);background:var(--appui);color:var(--texte);font-size:14px;line-height:28px;white-space:nowrap;pointer-events:none;opacity:0;transition:opacity 120ms;z-index:1}
.tip.up{top:auto;bottom:calc(100% + 6px)}
.cp button:hover+.tip{opacity:1;transition-delay:600ms}.cp button:focus-visible+.tip{opacity:1;transition-delay:0ms}
.cp button.done+.tip,.tip.hid{opacity:0;transition-delay:0ms}
)CSS";
}
inline std::wstring Sheet(const std::wstring& code, const std::vector<std::pair<std::wstring, std::wstring>>& rows, bool collapsed) {
    const bool wide = code.size() > SheetCodeFit;
    std::wstring h = std::wstring(L"<div") + (collapsed ? L" id=\"details\"" : L"") + L" class=\"sheet" + (wide ? L" wide" : L"") + L"\"" + (collapsed ? L" hidden" : L"") + L">";   // i18n-exempt: HTML attributes
    h += L"<div class=\"row\"><span class=\"k\">" + WebText::Html(TR(error_sheet_code)) + L"</span><span class=\"v code\">" + WebText::Html(code) + L"</span>";
    // The copy button (states): 20 x 20 zone, radius 4, in the board's 16 x 18 slot (the rows stay 42 high);
    // C5-style tooltip « Copier le code » under it after 600 ms of hover, at once on keyboard focus.
    h += L"<span class=\"cp\"><button type=\"button\" data-action=\"copy\" aria-label=\"" + WebText::Html(TR(error_copy_code)) + L"\">" + std::wstring(IconCopy()).replace(0, 4, L"<svg class=\"cc\"") + IconCopied() + L"</button>";   // i18n-exempt: markup
    h += L"<span class=\"tip\" aria-hidden=\"true\">" + WebText::Html(TR(error_copy_code)) + L"</span></span></div>";
    for (const auto& row : rows) if (!row.second.empty()) h += L"<i class=\"sep\"></i><div class=\"row\"><span class=\"k\">" + WebText::Html(row.first) + L"</span><span class=\"v\"" + (row.first == TR(error_sheet_attempt) ? L" id=\"essai\"" : L"") + L">" + WebText::Html(row.second) + L"</span></div>";   // i18n-exempt: markup
    return h + L"</div>";
}

inline std::wstring Html(Kind kind, const std::wstring& url, const std::wstring& token, bool retrying, const Extras& extras = {}) {
    const std::wstring host = HostOf(url); const GenericCause cause = GenericCauseOf(extras.code, extras.webStatus);
    Copy c = kind == Kind::Generic ? GenericCopy(cause) : CopyFor(kind, extras.engine);
    const bool nearby = kind == Kind::NameNotResolved && !extras.nearby.empty(); const std::wstring search = c.primary;
    if (nearby) { c.primary = TRF(error_go_to, extras.nearby); c.primaryAction = Action::Nearby; }
    const bool offline = kind == Kind::Offline, details = c.secondaryAction == Action::Details, certificate = kind == Kind::Certificate;
    const bool sheet = details || certificate, restored = offline && extras.restored;
    const int delay = retrying ? 0 : AutoRetryDelay(kind, extras.attempt);
    std::wstring h = Head(restored ? std::wstring(TR(error_online_title)) : c.title, extras, sheet);
    h += LR"CSS(
.status{display:flex;align-items:center;gap:8px;font-size:14px;line-height:20px;color:var(--texte2)}
.status i{width:6px;height:6px;border-radius:3px;background:#A99FBC;flex:none}
.back .status i{background:var(--accent)}
.recent{width:min(692px,calc(100vw - 32px));margin-top:16px}.recent h2{margin:0 0 12px;font-size:12px;line-height:16px;font-weight:400;color:var(--texte2)}
.cards{display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,220px));justify-content:center;gap:16px;text-align:left}
.cards button{height:auto;padding:0;background:none;color:var(--texte);line-height:20px;font-weight:400;text-align:left;border-radius:var(--rf)}
.cards span{display:block;overflow:hidden;text-overflow:ellipsis}.cards .vu{height:124px;margin-bottom:8px;border-radius:var(--rf);background:var(--creux);display:grid;place-items:center}
.cards button:hover .vu{background:var(--survol)}.cards .vu img{display:block;width:40px;height:40px;object-fit:contain}.cards .vu .page{width:100%;height:124px;object-fit:cover;object-position:50% 0}
.cards .when{font-size:12px;line-height:20px;color:var(--texte2)}
@media (min-width:1500px){.recent{width:932px}.cards{grid-template-columns:repeat(auto-fit,minmax(150px,300px))}.cards .vu,.cards .vu .page{height:168px}}
@media (max-height:460px){.recent{display:none}}
/* QA 16/12 Adresse 13 (Designer, 1M20-0 texts): « De nouveau en ligne » cross-fades over « Vous êtes hors ligne » in the same
   place (both kept in one grid cell: no height jump), the hidden one out of the accessibility tree once faded. */
.x{display:grid;justify-items:center;align-items:start}.x>*{grid-area:1/1;max-width:100%;min-width:0;transition:opacity 160ms ease-out,visibility 0s}
.back .x>.off,body:not(.back) .x>.on{opacity:0;visibility:hidden;transition:opacity 160ms ease-out,visibility 0s 160ms}
.x>p.on{white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
@media (prefers-reduced-motion:reduce){.x>*{transition:none!important}}
.retry{display:flex;flex-direction:column;align-items:center;gap:8px;font-size:14px;line-height:20px;color:var(--texte2);font-feature-settings:"tnum"}
.sheet:not([hidden])~.retry{display:none}
.track{width:120px;height:4px;border-radius:2px;background:var(--trait);overflow:hidden}.fill{height:4px;border-radius:2px;background:var(--accent);width:0}
.sr{position:absolute;width:1px;height:1px;overflow:hidden;clip-path:inset(50%);white-space:nowrap}
)CSS";
    if (sheet) h += SheetCss();
    h += extras.reducedMotion ? L".x>*{transition:none!important}" : L"main{animation:in 160ms ease-out}@keyframes in{from{opacity:0;transform:translateY(8px)}}@media (prefers-reduced-motion:reduce){main{animation:none}}";
    // The sentence is escaped first, then the escaped host (in bold) and cause go into it: page text never becomes markup.
    const std::wstring named = kind == Kind::Generic && cause != GenericCause::Unreadable ? HostPathOf(url) : host;   // the generic page names the page, an unreadable answer the site (QA Adresse 6)
    auto sentence = [&](const wchar_t* text) { return I18n::FormatText(WebText::Html(text).c_str(), {L"<b>" + WebText::Html(named) + L"</b>", WebText::Html(certificate ? CertificateCause(extras.certStatus) : std::wstring())}); };
    h += std::wstring(L"</style><body") + (restored ? L" class=\"back\"" : L"") + L"><main role=\"main\">";
    // Offline also carries the « Reprise » state (its own title and text), shown when the network returns.
    if (offline) h += L"<div class=\"text\"><h1 class=\"x\"><span class=\"off\">" + WebText::Html(c.title) + L"</span><span class=\"on\">" + WebText::Html(TR(error_online_title)) + L"</span></h1>"
        L"<div class=\"x\"><p class=\"off\">" + sentence(c.body.c_str()) + L"</p><p class=\"on\">" + sentence(TR(error_offline_body_restored)) + L"</p></div>";
    else h += L"<div class=\"text\"><h1>" + WebText::Html(c.title) + L"</h1><p>" + sentence(c.body.c_str()) + L"</p>";
    h += L"</div>";
    const std::wstring primaryLabel = retrying && !certificate ? std::wstring(TR(error_reloading)) : c.primary;
    // One row for every variant, the primary action first, in DOM order so Tab follows what is seen. Labels never wrap
    // (a long « Rechercher « … » » ellipsises, « Réessayer » never shrinks); under 360 px (split view
    // halves) they stack, full width, same order.
    const std::wstring primaryButton = L"<button id=\"primary\" class=\"primary\" data-action=\"" + std::wstring(ActionName(c.primaryAction)) + L"\"" + (retrying && !certificate ? L" aria-disabled=\"true\"" : L" autofocus" /* i18n-exempt: HTML attribute */) + L" title=\"" + WebText::Html(primaryLabel) + L"\">" + WebText::Html(primaryLabel) + L"</button>";
    const std::wstring secondaryButton = L"<button id=\"secondary\" class=\"secondary\" data-action=\"" + std::wstring(ActionName(c.secondaryAction)) + L"\"" + (details ? L" aria-expanded=\"false\" aria-controls=\"details\"" : L"") + L">" + WebText::Html(c.secondary) + L"</button>";
    h += L"<div class=\"actions\">" + primaryButton + secondaryButton
        + (certificate ? L"<button id=\"more\" class=\"quiet\" data-action=\"details\" aria-expanded=\"false\" aria-controls=\"details\">" + WebText::Html(TR(error_details)) + L"</button>" : std::wstring())
        + (nearby ? L"<button class=\"secondary\" data-go=\"search\">" + WebText::Html(search) + L"</button>" : std::wstring()) + L"</div>";   // i18n-exempt: markup
    // The time-out's « Essai » row counts down with the retry and names the coming attempt (after the 2nd
    // failure, « 3e tentative · nouvel essai dans 16 s », the 8 / 16 / 32 s schedule).
    const std::wstring essayPrefix = delay && extras.triesCount > 0 ? TriesText(extras.triesCount + 1, L"") + L" · " : L"";
    const std::wstring essay = essayPrefix.empty() ? extras.tries : essayPrefix + TRF(error_retry_in_inline, std::to_wstring(delay));
    if (details) h += Sheet(extras.code.empty() ? std::wstring(TR(error_unknown_code)) : extras.code, {{TR(error_sheet_address), extras.address}, {TR(error_sheet_attempt), essay}}, true);
    if (certificate) {   // technical facts, escaped and bounded (never page-provided)
        std::wstring issuer = extras.issuer; if (issuer.size() > 200) issuer = issuer.substr(0, 200) + L"…";
        h += Sheet(CertificateCode(extras.certStatus), {{TR(error_sheet_issuer), issuer}}, true);
    }
    if (nearby && !extras.recent.empty()) {
        h += L"<section class=\"recent\"><h2>" + WebText::Html(TRF(error_recent_on, extras.nearby)) + L"</h2><div class=\"cards\">";
        for (size_t i = 0; i < std::min(extras.recent.size(), recentCount); ++i) { const auto& r = extras.recent[i];
            h += L"<button data-go=\"page" + std::to_wstring(i) + L"\" title=\"" + WebText::Html(r.title) + L"\"><span class=\"vu\">" + (!r.picture.empty() ? L"<img class=\"page\" alt=\"\" src=\"" + r.picture + L"\">" : !r.icon.empty() ? L"<img alt=\"\" src=\"" + r.icon + L"\">" : std::wstring()) + L"</span><span>" + WebText::Html(r.title) + L"</span><span class=\"when\">" + WebText::Html(r.when) + L"</span></button>"; }   // i18n-exempt: markup
        h += L"</div></section>";
    }
    if (offline) h += L"<div class=\"status\" role=\"status\" aria-live=\"polite\"><i></i><span id=\"st\">" + WebText::Html(restored ? TR(error_connection_back) : TR(error_waiting_network)) + L"</span></div>";
    // QA 16/12 Adresse 8: the countdown is not a live region (it was read every second); a separate polite status says
    // it once at the start, then « Rechargement… » when the automatic retry goes.
    if (delay) h += L"<div class=\"retry\"><span id=\"count\">" + WebText::Html(TRF(error_retry_in, std::to_wstring(delay))) + L"</span><div class=\"track\" aria-hidden=\"true\"><div class=\"fill\" id=\"fill\"></div></div></div><span class=\"sr\" id=\"say\" role=\"status\" aria-live=\"polite\"></span>";
    h += L"</main><script>\"use strict\";const T=\"" + WebText::Js(token) + L"\";let busy=" + (retrying ? L"true" : L"false") + L";";
    // Texts the script writes itself, from the catalog (escaped for a JS string), only where the page uses them.
    h += L"const RELOADING=\"" + WebText::Js(TR(error_reloading)) + L"\";";
    if (delay) h += L"const RETRY_IN=\"" + WebText::Js(TR(error_retry_in)) + L"\",ESSAI=\"" + WebText::Js(essayPrefix.empty() ? std::wstring() : essayPrefix + TR(error_retry_in_inline)) + L"\";";
    if (offline) h += L"const BACK=\"" + WebText::Js(TR(error_connection_back)) + L"\",BACK_TITLE=\"" + WebText::Js(TR(error_online_title)) + L"\";";
    h += LR"JS(const send=a=>{try{window.chrome.webview.postMessage(JSON.stringify({token:T,action:a}))}catch(e){}};
const P=document.getElementById("primary"),S=document.getElementById("secondary"),D=document.getElementById("details");
const reload=a=>{if(busy)return;busy=true;if(P.dataset.action==="retry"){P.textContent=RELOADING;P.setAttribute("aria-disabled","true")}send(a)};
P.addEventListener("click",()=>{if(P.dataset.action==="retry")reload("retry");else send(P.dataset.action)});
const M=document.querySelector("[data-action=details]");if(M&&D)M.addEventListener("click",()=>{const open=D.hidden;D.hidden=!open;M.setAttribute("aria-expanded",String(open));send("details")});
if(S!==M)S.addEventListener("click",()=>{const a=S.dataset.action;if(a==="retry")reload("retry");else send(a)});
for(const B of document.querySelectorAll("[data-go]"))B.addEventListener("click",()=>send(B.dataset.go));
for(const C of document.querySelectorAll("[data-action=copy]")){const tip=C.nextElementSibling;
 const place=()=>{tip.classList.remove("hid");const r=C.getBoundingClientRect(),w=tip.offsetWidth;tip.classList.toggle("up",r.bottom+34>innerHeight-8);
  const left=r.left+r.width/2-w/2;tip.style.setProperty("--dx",Math.round(Math.min(0,innerWidth-8-(left+w))+Math.max(0,8-left))+"px")};
 C.addEventListener("mouseenter",place);C.addEventListener("focus",place);C.addEventListener("click",()=>send("copy"))}
// « Copié »: only once the host has put the code on the clipboard (it answers « copied »), then back to rest after 1.5 s.
try{window.chrome.webview.addEventListener("message",e=>{if(e.data!=="copied")return;for(const C of document.querySelectorAll("[data-action=copy]")){C.classList.add("done");clearTimeout(C.t);C.t=setTimeout(()=>C.classList.remove("done"),1500)}})}catch(e){}
addEventListener("keydown",e=>{if(e.key==="Escape")for(const t of document.querySelectorAll(".tip"))t.classList.add("hid")});
addEventListener("keydown",e=>{if(e.key==="F5"||((e.ctrlKey||e.metaKey)&&(e.key==="r"||e.key==="R"))){e.preventDefault();reload("retry")}});
)JS";
    if (offline) h += LR"JS(addEventListener("online",()=>{document.body.classList.add("back");document.title=BACK_TITLE;document.getElementById("st").textContent=BACK;reload("retry")});)JS";
    if (delay) {
        // The bar glides over the whole wait (one linear transition from where it is); the seconds come from the clock,
        // not from a chain of timers. Reduced motion: no glide, the bar steps with the seconds.
        h += L"{const total=" + std::to_wstring(delay) + L",reduce=" + (extras.reducedMotion ? L"true" : L"false") + L"||matchMedia(\"(prefers-reduced-motion: reduce)\").matches;const C=document.getElementById(\"count\"),F=document.getElementById(\"fill\"),Y=document.getElementById(\"say\");";
        h += LR"JS(const E=document.getElementById("essai"),t0=performance.now();let shown=-1;
if(!reduce)requestAnimationFrame(()=>requestAnimationFrame(()=>{F.style.transition="width "+total+"s linear";F.style.width="120px"}));
const tick=()=>{const gone=performance.now()-t0,left=Math.max(0,total-Math.floor(gone/1000));if(reduce)F.style.width=((total-left)/total*120)+"px";
 if(left!==shown){shown=left;C.textContent=RETRY_IN.replace("{0}",left);if(E&&ESSAI)E.textContent=ESSAI.replace("{0}",left)}
 if(left<=0){if(!busy){busy=true;Y.textContent=RELOADING;send("autoRetry")}return}setTimeout(tick,1000-gone%1000+5)};
tick();setTimeout(()=>{if(!busy)Y.textContent=RETRY_IN.replace("{0}",total)},400)})JS";
    }
    h += L"</script></html>";
    return h;
}
// « Ce site n'est pas sécurisé » (HTTPS uniquement): the same shell,
// « Revenir » (primary, focused) then « Continuer quand même ».
// Its buttons post « <token>:back » / « <token>:continue » (main's InterstitialMessage).
inline std::wstring InsecureHtml(const std::wstring& host, const std::wstring& token, const Extras& extras = {}) {
    const std::wstring title = TR(insecure_title);
    std::wstring h = Head(title, extras, false);
    h += extras.reducedMotion ? L"" : L"main{animation:in 150ms ease-out}@keyframes in{from{opacity:0}}@media (prefers-reduced-motion:reduce){main{animation:none}}";
    h += std::wstring(L"</style><body><main role=\"main\"><div class=\"text\"><h1>") + WebText::Html(title) + L"</h1><p>";
    // The host is escaped, then put in bold inside the escaped sentence (never the other way round).
    h += I18n::FormatText(WebText::Html(TR(insecure_body)).c_str(), {L"<b>" + WebText::Html(host) + L"</b>"});
    h += L"</p></div><div class=\"actions\"><button id=\"back\" class=\"primary\" autofocus>" + WebText::Html(TR(insecure_back)) + L"</button><button id=\"go\" class=\"secondary\">" + WebText::Html(TR(insecure_continue)) + L"</button></div></main>";
    h += L"<script>\"use strict\";const t=\"" + WebText::Js(token) + L"\";";
    h += LR"JS(const send=a=>window.chrome.webview.postMessage(t+":"+a);document.getElementById("back").onclick=()=>send("back");document.getElementById("go").onclick=()=>send("continue");</script></html>)JS";
    return h;
}
// The page's message: the string given to postMessage (TryGetWebMessageAsString) or its JSON
// form. Accepted only as {"token":"<this page's token>","action":"<allow-listed>"}.
inline std::optional<Action> ParseMessage(const std::wstring& message, const std::wstring& token) {
    auto m = FlatJson::Parse(message, 512, 2); if (!m || !FlatJson::OnlyKeys(*m, {L"token", L"action"}, {L"token", L"action"})) return std::nullopt;
    if (!FlatJson::SameToken((*m)[L"token"], token)) return std::nullopt;
    const auto& a = (*m)[L"action"];
    for (Action candidate : {Action::Retry, Action::Back, Action::Details, Action::Search, Action::NetworkSettings, Action::AutoRetry, Action::Copy, Action::Protection, Action::Nearby, Action::Page0, Action::Page1, Action::Page2}) if (a == ActionName(candidate)) return candidate;
    return std::nullopt;
}
} // namespace ErrorPages
} // namespace NativeChrome
