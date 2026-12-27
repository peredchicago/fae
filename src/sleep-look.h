#pragma once
// How an unloaded tab looks: marks that add up (greyed and struck through, for instance), none of them being « Normal ».
// One vocabulary for the setting (« sleep-look », src/settings.h), fae-theme.json (« sleeping », src/chrome-theme.h) and
// the drawing (Motion::TabSleep, src/tab-motion.h). Pure.
#include <string>
#include <string_view>

namespace SleepLook {
enum Mark : int { Normal = 0, Dimmed = 1, Greyed = 2, Struck = 4, All = 7 };   // dimmed and greyed are two strengths of one fade: together, the stronger
// A look written before the marks added up, one name or one digit: « struck » was always drawn on a dimmed tab.
inline constexpr struct { const char* name; char digit; int marks; } Single[] = {{"dimmed", '0', Dimmed}, {"greyed", '1', Greyed}, {"struck", '2', Dimmed | Struck}, {"normal", '3', Normal}};
// One mark's name in a list, its bit; -1: no such name.
inline int MarkOf(std::string_view name) { return name == "dimmed" ? Dimmed : name == "greyed" ? Greyed : name == "struck" ? Struck : name == "normal" ? Normal : -1; }
inline int OfName(std::string_view name) { for (const auto& s : Single) if (name == s.name) return s.marks; return -1; }
// The stored setting: the old digit when one says it (an earlier version still reads it), else the names joined by « + ».
inline std::string Store(int marks) {
    for (const auto& s : Single) if (s.marks == marks) return std::string(1, s.digit);
    std::string out; for (const char* n : {"dimmed", "greyed", "struck"}) if (marks & MarkOf(n)) out += (out.empty() ? "" : "+") + std::string(n);
    return out;
}
inline int Load(std::string_view text) {   // anything unknown: dimmed, the default
    if (text.size() == 1) { for (const auto& s : Single) if (text[0] == s.digit) return s.marks; return Dimmed; }
    int marks = 0;
    for (;;) { const auto plus = text.find('+'); const int m = MarkOf(text.substr(0, plus)); if (m <= 0) return Dimmed; marks |= m; if (plus == std::string_view::npos) return marks; text.remove_prefix(plus + 1); }
}
// The settings' four options, in order: dimmed, greyed, struck, normal. « Normal » excludes the others; the last mark
// taken off is « Normal ».
inline int Toggled(int marks, int option) { return option >= 3 ? Normal : (marks ^ (1 << option)) & All; }
inline unsigned Options(int marks) { return marks ? static_cast<unsigned>(marks) : 1u << 3; }
}
