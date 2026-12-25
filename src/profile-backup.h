#pragma once
// Copies of a profile's own files (favourites, encrypted password vault, sessions, history, settings,
// per-site lists), seven at most, under <profile data>\backups\<yyyy-mm-dd_hhmmss>. Not the engine's folder: cookies and
// caches are large and in use. Each copy carries `manifest.txt` (« md5 size path » per file). A restore checks every
// file of the copy against it before touching the profile, first copies the present state aside, then checks what it
// wrote. The vault stays encrypted for the Windows account. Pure Win32 + C++17; tests/profile_backup_test.cpp.
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>
#include "profile-store.h"

namespace ProfileBackup {
namespace fs = std::filesystem;
inline constexpr size_t Keep = 7;
inline constexpr const char* Header = "fae-backup 1";
inline const wchar_t* const Files[] = {L"bookmarks", L"bookmarks.bak", L"passwords", L"history", L"history-archive", L"settings", L"downloads", L"session", L"form-entries", L"form-entries-engine",
    L"site-zoom", L"adblock-sites", L"site-volumes", L"dark-sites", L"popups-allowed", L"external-apps-allowed", L"screen-share-blocked", L"theme", L"fae-theme.json", L"vault-engine-migration",
    L"profiles.txt", L"user-extensions\\installed.txt"};

inline std::string Md5(const std::string& bytes) {
    UCHAR d[16]{}; BCRYPT_ALG_HANDLE alg = nullptr; BCRYPT_HASH_HANDLE h = nullptr; std::string out;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_MD5_ALGORITHM, nullptr, 0) != 0) return out;
    if (BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) == 0) {
        if (BCryptHashData(h, reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())), static_cast<ULONG>(bytes.size()), 0) == 0 && BCryptFinishHash(h, d, 16, 0) == 0)
            for (UCHAR b : d) { char t[3]; std::snprintf(t, 3, "%02x", b); out += t; }
        BCryptDestroyHash(h);
    }
    BCryptCloseAlgorithmProvider(alg, 0); return out;
}
struct Entry { std::string md5; size_t size = 0; std::wstring path; };
inline bool operator==(const Entry& a, const Entry& b) { return a.md5 == b.md5 && a.size == b.size && a.path == b.path; }
inline std::string Narrow(const std::wstring& s) { std::string o; for (wchar_t c : s) o += static_cast<char>(c); return o; }   // our own ASCII names only
inline bool SafePath(const std::string& p) { return !p.empty() && p.find("..") == std::string::npos && p.find_first_of(":/") == std::string::npos && p[0] != '\\'; }
inline std::wstring Root(const std::wstring& data) { return data + L"\\backups"; }
inline bool Exists(const std::wstring& p) { const DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }

inline std::vector<Entry> Manifest(const std::wstring& folder) {
    std::vector<Entry> out; std::string text; if (!ProfileStore::ReadAll(folder + L"\\manifest.txt", text)) return out;
    std::istringstream in(text); std::string line; if (!std::getline(in, line) || line != Header) return out;
    while (std::getline(in, line)) {
        std::istringstream l(line); Entry e; std::string path; if (!(l >> e.md5 >> e.size) || !std::getline(l >> std::ws, path) || !SafePath(path)) return {};
        e.path.assign(path.begin(), path.end()); out.push_back(e);
    }
    return out;
}
// The copies, newest first (their names sort by date). A folder without a readable manifest (cut short) is not one.
inline std::vector<std::wstring> List(const std::wstring& data) {
    std::vector<std::wstring> out; std::error_code ec;
    for (fs::directory_iterator it(fs::path(Root(data)), ec), end; !ec && it != end; it.increment(ec)) if (!Manifest(it->path().wstring()).empty()) out.push_back(it->path().filename().wstring());
    std::sort(out.rbegin(), out.rend()); return out;
}
inline std::wstring NewName() { SYSTEMTIME t; GetLocalTime(&t); wchar_t n[40]; swprintf(n, 40, L"%04d-%02d-%02d_%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond); return n; }
inline std::vector<std::wstring> Sources(const std::wstring& data) {
    std::vector<std::wstring> out; for (auto* f : Files) if (Exists(data + L"\\" + f)) out.push_back(f);
    for (const wchar_t* folder : {L"sessions", L"user-scripts"}) { std::error_code ec;
    for (fs::directory_iterator it(fs::path(data + L"\\" + folder), ec), end; !ec && it != end; it.increment(ec)) {
        const auto name = it->path().filename().wstring(); std::error_code e2;
        bool ascii = true; for (wchar_t c : name) ascii = ascii && c > 0x20 && c < 0x7f;
        if (ascii && it->is_regular_file(e2) && it->path().extension() != L".hwnd" && name.find(L".tmp") == std::wstring::npos) out.push_back(std::wstring(folder) + L"\\" + name);
    }}
    return out;
}
// The history archive is an SQLite file each window opens for a moment: read only while nobody writes it (no other
// handle with write access, no journal left), so a copy never holds half a change.
inline bool ReadSource(const std::wstring& path, bool database, std::string& out) {
    if (!database) return ProfileStore::ReadAll(path, out);
    for (int i = 0; i < 40; ++i, Sleep(50)) {
        if (Exists(path + L"-journal")) continue;
        HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr); if (f == INVALID_HANDLE_VALUE) continue;
        const bool ok = !Exists(path + L"-journal") && ProfileStore::ReadAll(path, out); CloseHandle(f); if (ok) return true;
    }
    return false;
}
inline bool Database(const std::wstring& f) { return f == L"history-archive"; }
// A copy now; its name, or « » (nothing to save, unchanged since the newest copy unless `always`, or a failure: no
// partial copy stays). Older copies beyond `Keep` go.
inline std::wstring Create(const std::wstring& data, bool always, std::string* why = nullptr) {
    auto fail = [&](const char* w) { if (why) *why = w; return std::wstring(); };
    // One copy at a time (a lock of the copies' own folder); the profile's lock, which every save of every window waits for
    // on its interface thread, only while the small files are read. The archive is read before it: tens of MB.
    std::error_code made; fs::create_directories(fs::path(Root(data)), made);
    ProfileStore::Lock copies(Root(data), 5000); if (!copies.Held()) return fail("busy");
    std::vector<Entry> entries; std::vector<std::string> bytes; std::string archive; bool archived = false;
    for (const auto& f : Sources(data)) if (Database(f)) { if (!ReadSource(data + L"\\" + f, true, archive)) return fail("read"); archived = true; }
    {   ProfileStore::Lock lock(data, 5000); if (!lock.Held()) return fail("busy");
        for (const auto& f : Sources(data)) {
            if (Database(f) && !archived) continue;   // made since: the next copy has it
            std::string b; if (Database(f)) b = std::move(archive); else if (!ReadSource(data + L"\\" + f, false, b)) return fail("read");
            entries.push_back({"", b.size(), f}); bytes.push_back(std::move(b)); }
    }
    for (size_t i = 0; i < entries.size(); ++i) entries[i].md5 = Md5(bytes[i]);
    if (entries.empty()) return fail("empty");
    const auto known = List(data); if (!always && !known.empty() && Manifest(Root(data) + L"\\" + known[0]) == entries) return fail("unchanged");
    std::wstring name = NewName(); std::error_code ec;
    while (fs::exists(fs::path(Root(data) + L"\\" + name), ec)) name += L"b";
    const std::wstring folder = Root(data) + L"\\" + name; ec.clear(); fs::create_directories(fs::path(folder), ec);
    std::string manifest = std::string(Header) + "\n"; bool ok = !ec;
    for (size_t i = 0; ok && i < entries.size(); ++i) {
        const std::wstring to = folder + L"\\" + entries[i].path; fs::create_directories(fs::path(to).parent_path(), ec);
        ok = ProfileStore::WriteAtomic(to, bytes[i]); manifest += entries[i].md5 + " " + std::to_string(entries[i].size) + " " + Narrow(entries[i].path) + "\n";
    }
    ok = ok && ProfileStore::WriteAtomic(folder + L"\\manifest.txt", manifest);   // last: a copy cut short has none
    if (!ok) { fs::remove_all(fs::path(folder), ec); return fail("write"); }
    const auto all = List(data); for (size_t i = Keep; i < all.size(); ++i) fs::remove_all(fs::path(Root(data) + L"\\" + all[i]), ec);
    return name;
}
inline bool Verify(const std::wstring& folder, std::vector<std::string>* bytes = nullptr) {
    const auto entries = Manifest(folder); if (entries.empty()) return false;
    for (const auto& e : entries) {
        std::string b; const auto p = folder + L"\\" + e.path;
        if (!Exists(p) || !ProfileStore::ReadAll(p, b) || b.size() != e.size || Md5(b) != e.md5) return false;
        if (bytes) bytes->push_back(std::move(b));
    }
    return true;
}
// Puts copy `name` back. No window of the profile may be open. The present state is copied first (it can be restored
// too). Files the copy does not have are left. false: nothing changed, except when `why` says « write ».
inline bool Restore(const std::wstring& data, const std::wstring& name, std::string* why = nullptr) {
    auto fail = [&](const char* w) { if (why) *why = w; return false; };
    if (name.empty() || name.find_first_not_of(L"0123456789-_b") != std::wstring::npos) return fail("name");
    const std::wstring folder = Root(data) + L"\\" + name; std::vector<std::string> bytes;
    if (!Verify(folder, &bytes)) return fail("damaged");
    const auto entries = Manifest(folder); std::string first;   // read before Create: the oldest copy may go with it
    if (Create(data, true, &first).empty() && first != "empty") return fail(first == "busy" ? "busy" : "aside");
    ProfileStore::Lock lock(data, 5000); if (!lock.Held()) return fail("busy");
    for (size_t i = 0; i < entries.size(); ++i) {
        const std::wstring to = data + L"\\" + entries[i].path; std::error_code ec; fs::create_directories(fs::path(to).parent_path(), ec);
        if (Database(entries[i].path)) DeleteFileW((to + L"-journal").c_str());   // it belongs to the file being replaced
        std::string back; if (!ProfileStore::WriteAtomic(to, bytes[i]) || !ProfileStore::ReadAll(to, back) || Md5(back) != entries[i].md5) return fail("write");
    }
    return true;
}
// « 2026-12-21_231500 » -> « 21/12/2026 23:15 ».
inline std::wstring Label(const std::wstring& n) { return n.size() < 15 ? n : n.substr(8, 2) + L"/" + n.substr(5, 2) + L"/" + n.substr(0, 4) + L" " + n.substr(11, 2) + L":" + n.substr(13, 2); }

}  // namespace ProfileBackup
