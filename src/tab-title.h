#pragma once
// The title a tab shows: never « … ». A title that fits is whole; one that does not loses its site's name
// first (« Vidéo - YouTube » beside YouTube's icon says it twice), then fades out before the edge. The tooltip, the
// window title and UI Automation keep the page's full title. Pure: `fits` measures. tests/tab_title_test.cpp.
#include <string>

namespace TabTitle {
inline bool Space(wchar_t c) { return c == L' ' || c == 0xA0 || c == 0x202F || c == L'\t'; }
inline bool Joiner(wchar_t c) { return c == L'-' || c == L'|' || c == 0x2013 || c == 0x2014 || c == 0xB7 || c == L':' || c == L',' || c == L';' || c == L'/' || c == L'(' || c == 0xAB; }
// The end of `s` without spaces nor a separator left hanging (« Perfect Days - » -> « Perfect Days »).
inline std::wstring Trim(std::wstring s) { while (!s.empty() && (Space(s.back()) || Joiner(s.back()))) s.pop_back(); return s; }
// Before the last « - » / « – » / « — » / « | » / « · » standing between two spaces; the title itself without one.
inline std::wstring WithoutSite(const std::wstring& s) {
    for (size_t i = s.size(); i-- > 2;) {
        const wchar_t c = s[i];
        if ((c == L'-' || c == L'|' || c == 0x2013 || c == 0x2014 || c == 0xB7) && i + 1 < s.size() && Space(s[i - 1]) && Space(s[i + 1])) {
            auto head = Trim(s.substr(0, i)); return head.empty() ? s : head;
        }
    }
    return s;
}
// `whole` = false: even the first word does not fit (the caller fades it out).
struct Result { std::wstring text; bool whole = true; };   // whole = false: drawn over the whole slot, ending in a fade
template <class Fits> Result Short(const std::wstring& title, Fits fits) {
    if (title.empty() || fits(title)) return {title, true};
    std::wstring s = WithoutSite(title);
    return {s, s != title && fits(s)};
}
}  // namespace TabTitle
