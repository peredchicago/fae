#pragma once
// Spelling in French and English: the engine's own checker follows `spellcheck.dictionaries` of its
// Preferences file, which it cuts back to one language at each run (measured, engine 159). Fae puts both back before the
// engine starts. Pure text surgery: nothing else of the file changes; tests/spell_prefs_test.cpp.
#include <string>

namespace SpellPrefs {
inline constexpr const char* Languages = "[\"fr\",\"en-US\"]";
inline size_t Blank(const std::string& s, size_t i) { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i; return i; }
inline size_t StringEnd(const std::string& s, size_t i) { for (++i; i < s.size(); ++i) { if (s[i] == '\\') ++i; else if (s[i] == '"') return i + 1; } return std::string::npos; }
// Past the value that starts at `i`; npos when the text is cut.
inline size_t ValueEnd(const std::string& s, size_t i) {
    if (i >= s.size()) return std::string::npos;
    if (s[i] == '"') return StringEnd(s, i);
    if (s[i] != '{' && s[i] != '[') { while (i < s.size() && s[i] != ',' && s[i] != '}' && s[i] != ']') ++i; return i; }
    int depth = 0;
    while (i < s.size()) {
        if (s[i] == '"') { i = StringEnd(s, i); if (i == std::string::npos) return i; continue; }
        if (s[i] == '{' || s[i] == '[') ++depth; else if ((s[i] == '}' || s[i] == ']') && --depth == 0) return i + 1;
        ++i;
    }
    return std::string::npos;
}
// The value of member `key` of the object that starts at `at`: false when absent or unreadable.
inline bool Member(const std::string& s, size_t at, const std::string& key, size_t& from, size_t& to) {
    size_t i = Blank(s, at + 1);
    while (i < s.size() && s[i] == '"') {
        const size_t end = StringEnd(s, i); if (end == std::string::npos) return false;
        const std::string name = s.substr(i + 1, end - i - 2);
        i = Blank(s, end); if (i >= s.size() || s[i] != ':') return false;
        i = Blank(s, i + 1); const size_t stop = ValueEnd(s, i); if (stop == std::string::npos) return false;
        if (name == key) { from = i; to = stop; return true; }
        i = Blank(s, stop); if (i >= s.size() || s[i] != ',') return false;
        i = Blank(s, i + 1);
    }
    return false;
}
// The Preferences text with both languages; the same text when it already has them or is not an object.
inline std::string WithLanguages(const std::string& s) {
    if (s.empty()) return std::string("{\"spellcheck\":{\"dictionaries\":") + Languages + "}}";
    const size_t root = Blank(s, 0); if (root >= s.size() || s[root] != '{' || ValueEnd(s, root) == std::string::npos) return s;
    auto add = [&](size_t object, const std::string& member) { const size_t first = Blank(s, object + 1); return s.substr(0, object + 1) + member + (first < s.size() && s[first] == '}' ? "" : ",") + s.substr(object + 1); };
    size_t from = 0, to = 0, a = 0, b = 0;
    if (!Member(s, root, "spellcheck", from, to)) return add(root, std::string("\"spellcheck\":{\"dictionaries\":") + Languages + "}");
    if (s[from] != '{') return s;
    if (!Member(s, from, "dictionaries", a, b)) return add(from, std::string("\"dictionaries\":") + Languages);
    return s.substr(0, a) + Languages + s.substr(b);
}
}  // namespace SpellPrefs
