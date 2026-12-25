#pragma once
#include "error-pages.h"
// Onglet planté: our page in place of the engine's « Cette page a un problème ». The shell, the colours and the guards are
// the error pages' (src/error-pages.h, Head): NavigateToString, a per-page random token, a strict CSP, no network. The
// buttons post {"token","action"}; ParseMessage() accepts only this page's token and an allow-listed action. The host
// name is HTML-escaped (a URL cannot inject markup or script). The tab keeps the site's name: the document title is the host.
#include <optional>
#include <vector>
#include <string>

namespace NativeChrome {
namespace CrashPage {
// ErrorPageState::kind of the host while this page is on screen (ErrorPages::Kind values stay below it).
inline constexpr int PageKind = 100;
enum class Action { Reload, CloseTab };
using Extras = ErrorPages::Extras;
inline const wchar_t* ActionName(Action a) { return a == Action::Reload ? L"reload" : L"close"; }

// The whole document. `url`: the address that crashed (its host is named in the text).
inline std::wstring Html(const std::wstring& url, const std::wstring& token, const Extras& x = {}) {
    const std::wstring host = ErrorPages::HostOf(url);
    std::wstring h = ErrorPages::Head(host, x, false);
    h += x.reducedMotion ? L"" : L"main{animation:in 160ms ease-out}@keyframes in{from{opacity:0;transform:translateY(8px)}}@media (prefers-reduced-motion:reduce){main{animation:none}}";
    // The sentence is escaped first, then the escaped host (in bold) goes into it: page text never becomes markup.
    const std::wstring body = I18n::FormatText(WebText::Html(TR(crash_body)).c_str(), {L"<b>" + WebText::Html(host) + L"</b>"});
    h += L"</style><main role=\"main\"><div class=\"text\"><h1>" + WebText::Html(TR(crash_title)) + L"</h1><p>" + body + L"</p></div>";
    h += L"<div class=\"actions\"><button id=\"reload\" class=\"primary\" data-action=\"reload\" autofocus>" + WebText::Html(TR(crash_reload)) + L"</button>"
         L"<button id=\"close\" class=\"secondary\" data-action=\"close\">" + WebText::Html(TR(crash_close_tab)) + L"</button></div>";
    h += L"</main><script>\"use strict\";const T=\"" + WebText::Js(token) + L"\";let busy=false;";
    h += LR"JS(const send=a=>{if(busy)return;busy=true;try{window.chrome.webview.postMessage(JSON.stringify({token:T,action:a}))}catch(e){busy=false}};
document.getElementById("reload").addEventListener("click",()=>send("reload"));
document.getElementById("close").addEventListener("click",()=>send("close"));
)JS";
    h += L"</script></html>";
    return h;
}
// The page's message (TryGetWebMessageAsString or its JSON form). Accepted only as
// {"token":"<this page's token>","action":"reload"|"close"}.
inline std::optional<Action> ParseMessage(const std::wstring& message, const std::wstring& token) {
    auto m = FlatJson::Parse(message, 512, 2); if (!m || !FlatJson::OnlyKeys(*m, {L"token", L"action"}, {L"token", L"action"})) return std::nullopt;
    if (!FlatJson::SameToken((*m)[L"token"], token)) return std::nullopt;
    const auto& a = (*m)[L"action"];
    for (Action candidate : {Action::Reload, Action::CloseTab}) if (a == ActionName(candidate)) return candidate;
    return std::nullopt;
}
// DevTools Page.getNavigationHistory's answer -> the id of the entry `back` places before the current one, or -1.
// A string-aware scan (titles and urls may hold any text): currentIndex at depth 1, entries[i].id at depth 3.
inline long long HistoryEntryBefore(const std::wstring& json, int back) {
    long long current = -1; std::vector<long long> ids; int depth = 0, entriesDepth = -1; std::wstring key; bool keyPending = false;
    for (size_t i = 0; i < json.size(); ++i) {
        const wchar_t c = json[i];
        if (c == L'"') {
            std::wstring s; ++i;
            for (; i < json.size() && json[i] != L'"'; ++i) { if (json[i] == L'\\') { ++i; if (i < json.size()) s += json[i]; } else s += json[i]; }
            size_t j = i + 1; while (j < json.size() && (json[j] == L' ' || json[j] == L'\t' || json[j] == L'\r' || json[j] == L'\n')) ++j;
            if (j < json.size() && json[j] == L':') { key = s; keyPending = true; i = j; } else keyPending = false;
            continue;
        }
        if (c == L'{' || c == L'[') { ++depth; if (c == L'[' && depth == 2 && keyPending && key == L"entries") entriesDepth = depth; keyPending = false; continue; }
        if (c == L'}' || c == L']') { if (depth == entriesDepth && c == L']') entriesDepth = -1; --depth; keyPending = false; continue; }
        if (c == L'-' || (c >= L'0' && c <= L'9')) {
            size_t j = i; while (j < json.size() && (json[j] == L'-' || (json[j] >= L'0' && json[j] <= L'9'))) ++j;
            const long long v = _wtoi64(json.substr(i, j - i).c_str()); i = j - 1;
            if (keyPending && depth == 1 && key == L"currentIndex") current = v;
            else if (keyPending && entriesDepth > 0 && depth == entriesDepth + 1 && key == L"id") ids.push_back(v);
            keyPending = false; continue;
        }
        if (c == L',') keyPending = false;
    }
    const long long at = current - back;
    return current >= 0 && current < static_cast<long long>(ids.size()) && at >= 0 ? ids[static_cast<size_t>(at)] : -1;
}
// The host's two decisions, as pure rules (tests/crash_screenshare_test.cpp).
// 1) The tab's renderer exited (ProcessFailed RENDER_PROCESS_EXITED).
enum class OnExit {
    ReloadAfterHang,   // « Recharger » of the frozen-page window ended it on purpose: the page reloads
    ReshowPage,        // the renderer of OUR page died (memory, killed again): our page again, never the site behind it
    ReloadDocument,    // the native home or the debug sandbox: its own document back
    ShowPage           // a site's renderer died: our page replaces the engine's
};
inline OnExit ExitResponse(bool hangReloading, bool pageOn, bool homeOrInternal) {
    if (hangReloading) return OnExit::ReloadAfterHang;
    if (pageOn) return OnExit::ReshowPage;
    if (homeOrInternal) return OnExit::ReloadDocument;
    return OnExit::ShowPage;
}
// 2) A navigation starts while our page is on screen. `pending`: our own document is (re)loading (shown, shown again
// after its renderer died, or brought back by history): let it through. Otherwise a reload of our page goes back to
// the crashed entry, a history step goes to the entry before it (unless it is the one we started).
enum class OnNavigation { Allow, ToCrashedEntry, ToEntryBefore };
inline OnNavigation NavigationWhileShown(bool pending, bool blank, int navigationKind, bool recharging, bool skipping, bool ownPage) {
    if (pending) return OnNavigation::Allow;
    if (navigationKind == COREWEBVIEW2_NAVIGATION_KIND_RELOAD && blank) return OnNavigation::ToCrashedEntry;
    if (navigationKind == COREWEBVIEW2_NAVIGATION_KIND_BACK_OR_FORWARD && !recharging && !skipping && !ownPage) return OnNavigation::ToEntryBefore;
    return OnNavigation::Allow;
}
// « Page qui ne répond plus »: what happens when the wait after « Attendre » (or after a report the window could not
// show: the tab hidden) is over. The engine reports a frozen page ONCE (measured 24/11, engine_probe.py hang-again: no
// second report in 60 s, new input or not), so the window comes back from here. Stop: the tab closed, the page answered
// again, it is being reloaded or crashed, or another document is shown; Later: the tab is not on screen (asked once it
// is); Ask: the window again (unless it is already open or queued).
inline constexpr unsigned HangAskAgainMs = 15000;   // the engine's own delay (Chromium's hung-renderer delay: its first report came 16.6 s after the input)
enum class HangNext { Stop, Later, Ask };
inline HangNext AfterWait(bool closed, bool stillFrozen, bool reloadingOrCrashed, bool sameDocument, bool onScreen, bool alreadyAsking) {
    if (closed || !stillFrozen || reloadingOrCrashed || !sameDocument || alreadyAsking) return HangNext::Stop;
    return onScreen ? HangNext::Ask : HangNext::Later;
}
// Which engine failures get this page: only the tab's own document process dying (RENDER_PROCESS_EXITED: crash,
// out of memory, killed, launch failure...). An unresponsive renderer (RENDER_PROCESS_UNRESPONSIVE) may still come
// back and the board's « s'est arrêté d'un coup » would be false; a frame's process (FRAME_RENDER_PROCESS_EXITED)
// leaves the page itself running; GPU / utility / helper processes are restarted by the engine; the browser
// process exiting ends every tab (handled by main's engine failure path).
inline bool Shows(int processFailedKind) { return processFailedKind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED; }
} // namespace CrashPage
} // namespace NativeChrome
