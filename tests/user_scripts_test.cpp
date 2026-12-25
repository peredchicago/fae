// g++ -std=c++17 -static tests/user_scripts_test.cpp -o build/user_scripts_test.exe
#include "../src/user-scripts.h"
#include <cstdio>
using namespace UserScripts;
static int bad = 0, n = 0;
static void Expect(bool ok, const char* what) { ++n; if (!ok) { ++bad; std::printf("FAIL %s\n", what); } }
int main() {
    Expect(Matches(L"*://*.example.com/*", L"https://a.example.com/x?y=1"), "sub-domain");
    Expect(Matches(L"*://*.example.com/*", L"http://example.com"), "the domain itself");
    Expect(!Matches(L"*://*.example.com/*", L"https://badexample.com/"), "look-alike refused");
    Expect(!Matches(L"*://*.example.com/*", L"https://evil.test/?u=https://a.example.com/"), "address inside a query refused");
    Expect(!Matches(L"https://example.com/*", L"https://example.com@evil.test/"), "user part ignored");
    Expect(!Matches(L"https://example.com/*", L"http://example.com/"), "scheme");
    Expect(Matches(L"http://127.0.0.1:*/*", L"http://127.0.0.1:8080/a"), "any port");
    Expect(!Matches(L"http://127.0.0.1:81/*", L"http://127.0.0.1:80/"), "other port");
    Expect(Matches(L"https://x.com/a/*/c", L"https://x.com/a/b/c#h"), "path, fragment left out");
    for (const wchar_t* u : {L"chrome-extension://abc/x", L"file:///C:/x", L"edge://settings", L"about:blank", L"data:text/html,x"}) Expect(!Matches(L"<all_urls>", u), "web pages only");
    Expect(Glob(std::wstring(L"*a*a*a*a*a*a*b"), std::wstring(5000, L'a')) == false, "no blow-up");
    Script s; const std::wstring head = L"// ==UserScript==\r\n// @name  Essai\r\n// @match https://a.fr/*\r\n";
    Expect(Read(head + L"// @exclude https://a.fr/prive*\n// @require https://l.fr/j.js#md5=1\n// ==/UserScript==\nx()", s).empty() && s.name == L"Essai" && s.require[0] == L"https://l.fr/j.js" && s.id.size() == 16, "block");
    Expect(Runs(s, L"https://a.fr/p") && !Runs(s, L"https://a.fr/prive/1") && !Runs(s, L"https://b.fr/"), "runs where it says");
    s.enabled = false; Expect(!Runs(s, L"https://a.fr/p"), "off");
    Expect(Read(L"alert(1)", s) == "header" && Read(L"// ==UserScript==\n// @name x\n// ==/UserScript==", s) == "rules", "unusable");
    Expect(Read(head + L"// @exclude /prive/\n// ==/UserScript==", s) == "exclude", "excluded by expression: refused");
    std::printf("user scripts: %d cases, %d failed\n", n, bad); return bad != 0;
}
