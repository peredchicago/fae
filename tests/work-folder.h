#pragma once
// A test that erases the folder it is given asks here first (24/12: one was given the repository, and emptied it).
// Same rules as tests/work_folder.py and tests/work-folder.ps1.
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
namespace WorkFolder {
// Why `folder` must not be erased; empty: it may be.
inline std::wstring Refusal(const std::wstring& folder) {
    namespace fs = std::filesystem; std::error_code ec;
    if (folder.empty()) return L"no folder given";
    fs::path dir = fs::weakly_canonical(fs::absolute(folder, ec), ec);
    if (ec || dir.empty()) return L"unreadable path";
    if (!dir.has_filename()) dir = dir.parent_path();   // a trailing separator
    if (dir == dir.root_path() || dir.relative_path().empty()) return L"the root of a drive";
    for (const wchar_t* name : {L".git", L"src", L"DESIGN.md"}) if (fs::exists(dir / name, ec)) return std::wstring(L"it holds ") + name;
    wchar_t home[MAX_PATH]{}; if (GetEnvironmentVariableW(L"USERPROFILE", home, MAX_PATH))
        for (fs::path p = fs::weakly_canonical(home, ec); !p.relative_path().empty(); p = p.parent_path()) if (_wcsicmp(p.c_str(), dir.c_str()) == 0) return L"the user's folder";
    // Inside a repository, only its build folder is ours to erase.
    bool build = false;
    for (fs::path p = dir; !p.relative_path().empty(); p = p.parent_path()) {
        if (fs::exists(p / L".git", ec)) { if (!build) return L"a repository's own folder, outside build"; break; }
        build = _wcsicmp(p.filename().c_str(), L"build") == 0;
    }
    return {};
}
// Stops the test (code 2) before anything is erased or written.
inline void Require(const std::wstring& folder) {
    const auto why = Refusal(folder); if (why.empty()) return;
    std::fprintf(stderr, "REFUSED: %ls is not a work folder (%ls). Give an empty folder under build.\n", folder.c_str(), why.c_str()); std::exit(2);
}
}
