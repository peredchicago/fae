// g++ -std=c++17 -static -municode tests/clean_links_test.cpp -o build/clean_links_test.exe
#include "../src/clean-links.h"
#include <cstdio>
#include <utility>
int wmain() {
    const std::pair<const wchar_t*, const wchar_t*> cases[] = {
        {L"https://www.instagram.com/reel/ABC123/?igsh=MTc4&utm_source=qr", L"https://www.instagram.com/reel/ABC123/"},
        {L"https://x.com/jack/status/20?s=46&t=abcDEF", L"https://x.com/jack/status/20"},
        {L"https://x.com/search?q=chat&s=1", L"https://x.com/search?q=chat&s=1"},
        {L"https://youtu.be/aqz-KE-bpKQ?si=AbCd&t=42", L"https://youtu.be/aqz-KE-bpKQ?t=42"},
        {L"https://www.youtube.com/watch?v=aqz-KE-bpKQ&si=x&feature=share", L"https://www.youtube.com/watch?v=aqz-KE-bpKQ"},
        {L"https://open.spotify.com/track/1?si=abc", L"https://open.spotify.com/track/1"},
        {L"https://www.tiktok.com/@a/video/1?_t=8&_r=1&lang=fr", L"https://www.tiktok.com/@a/video/1?lang=fr"},
        {L"https://example.com/a?UTM_Source=x&b=%C3%A9+1&gclid=1#frag?utm_x=1", L"https://example.com/a?b=%C3%A9+1#frag?utm_x=1"},
        {L"https://example.com/?si=keep&s=1&t=2", L"https://example.com/?si=keep&s=1&t=2"},
        {L"https://example.com/#a?utm_source=x", L"https://example.com/#a?utm_source=x"},
        {L"https://user@fauxyoutube.com/?si=1", L"https://user@fauxyoutube.com/?si=1"},
        {L"https://example.com?fbclid=1", L"https://example.com"},
        {L"https://www.facebook.com/p?id=3&__cft__%5B0%5D=a&__tn__=b", L"https://www.facebook.com/p?id=3"},
        {L"file:///C:/a?utm_source=x", L"file:///C:/a?utm_source=x"},
        {L"https://example.com/a?&b&fbclid=1", L"https://example.com/a?&b"},
        // A sign-in step keeps its address whole
        {L"https://www.youtube.com/signin?action_handle_signin=true&app=desktop&next=%2F&feature=__FEATURE__", L"https://www.youtube.com/signin?action_handle_signin=true&app=desktop&next=%2F&feature=__FEATURE__"},
        {L"https://www.youtube.com/signin?action_handle_signin=true&authuser=1&next=%2F&feature=masthead_switcher&skip_identity_prompt=true", L"https://www.youtube.com/signin?action_handle_signin=true&authuser=1&next=%2F&feature=masthead_switcher&skip_identity_prompt=true"},
        {L"https://accounts.youtube.com/accounts/SetSID?ssdc=1&feature=x", L"https://accounts.youtube.com/accounts/SetSID?ssdc=1&feature=x"},
        {L"https://example.com/OAuth2/callback?code=1&utm_source=x", L"https://example.com/OAuth2/callback?code=1&utm_source=x"},
        {L"https://login.example.com/?gclid=1", L"https://login.example.com/?gclid=1"},
        {L"https://example.com/authors?utm_source=x", L"https://example.com/authors"},
        {L"https://www.youtube.com/redirect?q=a&feature=x", L"https://www.youtube.com/redirect?q=a"}};
    int bad = 0;
    for (auto& [in, want] : cases) {
        const auto got = CleanLinks::Clean(in);
        if (got != want) { ++bad; std::printf("FAIL %ls\n  got  %ls\n  want %ls\n", in, got.c_str(), want); }
        if (CleanLinks::Clean(got) != got) { ++bad; std::printf("FAIL not stable: %ls\n", in); }
    }
    std::printf("clean links: %d cases, %d failed\n", (int)(sizeof cases / sizeof *cases), bad); return bad != 0;
}
