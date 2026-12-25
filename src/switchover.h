#pragma once
// The commands that make Fae take over from another browser. No window is ever shown:
//   fae.exe --import-brave          everything Brave's main profile gives (src/browser-import-integration.h)
//   fae.exe --register-default      this copy offered in Paramètres Windows › Applications par défaut (HKCU only)
//   fae.exe --unregister-default    that registration removed; only when it is this copy's
// Windows alone lets the person choose the default: nothing here changes it (src/default-browser.h).
#include <windows.h>
#include <string>
#include "default-browser.h"
#include "downloads.h"
#include "i18n.h"
#include "strict-json.h"
#include "settings.h"

namespace Switchover {

// A line for the person who typed the command: the redirected output when there is one, else the console the command
// came from (fae.exe is a window program: it has none of its own). Counts and names only, never an address.
inline void Say(const std::wstring& line) {
    static const HANDLE out = [] {
        HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
        if (h && h != INVALID_HANDLE_VALUE && GetFileType(h) != FILE_TYPE_UNKNOWN) return h;
        if (!AttachConsole(ATTACH_PARENT_PROCESS)) return static_cast<HANDLE>(INVALID_HANDLE_VALUE);
        return CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    }();
    if (out == INVALID_HANDLE_VALUE) return;
    DWORD mode = 0, put = 0;
    if (GetConsoleMode(out, &mode)) { const std::wstring text = line + L"\r\n"; WriteConsoleW(out, text.c_str(), static_cast<DWORD>(text.size()), &put, nullptr); }
    else { const std::string text = NativeChrome::Downloads::ToUtf8(line) + "\r\n"; WriteFile(out, text.data(), static_cast<DWORD>(text.size()), &put, nullptr); }
}

inline DefaultBrowser::Texts RegistrationTexts() { return {TR(default_browser_description), TR(default_browser_html_type), TR(default_browser_pdf_type), TR(default_browser_url_type)}; }
// Exit codes: 0 done, 1 another copy of Fae is the registered one (left alone), 2 the registry refused.
inline int RegisterDefault(const std::wstring& root, bool add) {
    namespace DB = DefaultBrowser;
    const auto layout = DB::For(root, RegistrationTexts());
    if (!add && DB::Registered(HKEY_CURRENT_USER) && !DB::Owns(HKEY_CURRENT_USER, layout)) { Say(TR(cli_default_other)); return 1; }
    const bool ok = add ? DB::Write(HKEY_CURRENT_USER, layout) : DB::Remove(HKEY_CURRENT_USER, layout);
    DB::NotifyChanged();
    Say(!ok ? TR(cli_default_failed) : add ? TR(cli_default_added) : TR(cli_default_removed));
    return ok ? 0 : 2;
}

// Brave's default search engine, from its Preferences (default_search_provider_data; never « Web Data »): one Fae knows
// by its host, else a custom address. False: none there (Brave's own default was never changed) or not usable.
inline bool EngineFromPreferences(const StrictJson::Value& prefs, BrowserSettings::Engine& engine, std::wstring& custom, std::wstring& keyword) {
    const auto* data = prefs.Get("default_search_provider_data"); const auto* t = data ? data->Get("mirrored_template_url_data") : nullptr;
    const auto* url = t ? t->Get("url") : nullptr; if (!url || !url->IsString()) return false;
    std::wstring u; if (!NativeChrome::Downloads::FromUtf8(url->string, u)) return false;
    keyword.clear(); if (const auto* k = t->Get("keyword"); k && k->IsString() && k->string.size() <= 32) NativeChrome::Downloads::FromUtf8(k->string, keyword);
    if (u.rfind(L"{google:baseURL}", 0) == 0) { engine = BrowserSettings::Engine::Google; return true; }
    auto host = [](const std::wstring& a) { const std::size_t from = a.find(L"://"); if (from == std::wstring::npos) return std::wstring(); const std::size_t to = a.find_first_of(L"/?#", from + 3); return a.substr(from + 3, to == std::wstring::npos ? to : to - from - 3); };
    for (int i = 0; i < BrowserSettings::EngineCount; ++i) {
        const auto e = static_cast<BrowserSettings::Engine>(i); const std::wstring known = host(BrowserSettings::Info(e).search);
        if (!known.empty() && known == host(u)) { engine = e; return true; }
    }
    const std::size_t at = u.find(L"{searchTerms}"); if (at == std::wstring::npos || (u.rfind(L"https://", 0) != 0 && u.rfind(L"http://", 0) != 0)) return false;
    u.replace(at, 13, L"%s");
    for (std::size_t open; (open = u.find(L'{')) != std::wstring::npos;) { const std::size_t close = u.find(L'}', open); if (close == std::wstring::npos) return false; u.erase(open, close - open + 1); }   // optional parts
    custom = BrowserSettings::SearchTemplate(u); if (custom.empty()) return false;
    engine = BrowserSettings::Engine::Custom; return true;
}

} // namespace Switchover
