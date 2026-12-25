// g++ -std=c++17 -static tests/tab_title_test.cpp -o build/tab_title_test.exe && build/tab_title_test.exe
#include "../src/tab-title.h"
#include <cstdio>
static int bad = 0, n = 0;
static void Is(const std::wstring& title, size_t room, const std::wstring& text, bool whole = true) {
    ++n; const auto r = TabTitle::Short(title, [&](const std::wstring& s) { return s.size() <= room; });
    if (r.text != text || r.whole != whole) { ++bad; std::printf("FAIL %d: got \"%ls\"\n", n, r.text.c_str()); }
}
int main() {
    Is(L"Perfect Days", 20, L"Perfect Days");
    Is(L"Big Buck Bunny - YouTube", 30, L"Big Buck Bunny - YouTube");
    Is(L"Big Buck Bunny - YouTube", 16, L"Big Buck Bunny");
    Is(L"Big Buck Bunny 60fps 4K - Official - YouTube", 16, L"Big Buck Bunny 60fps 4K - Official", false);
    Is(L"In the Mood for Love \x2014 Wikip\xE9" L"dia", 12, L"In the Mood for Love", false);
    Is(L"Accueil / X", 9, L"Accueil / X", false);
    Is(L"minbrowser/min: a fast browser", 16, L"minbrowser/min: a fast browser", false);
    Is(L"Programmations", 6, L"Programmations", false);
    Is(L"- YouTube", 4, L"- YouTube", false);
    Is(L"", 4, L"");
    std::printf("%d checks, %d failed\n", n, bad); return bad;
}
