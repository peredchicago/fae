#pragma once
// Réglages › Confidentialité › « Importer des mots de passe (.csv)… »: the passwords file Chrome, Brave or Edge export
// (« name,url,username,password,note »; the columns are found by the header's names, in any order). Pure parsing and
// the merge into the vault (src/password-vault.h); the file picker, the commit and the dialogs are the host's
// (src/browser-import-integration.h).
//
// Rules: RFC 4180 fields (quotes, "" for a quote, commas and line breaks inside quotes), CRLF or LF records, an
// optional UTF-8 BOM. Only https origins the vault accepts (Vault::CanonicalOrigin) are imported; an account already
// in the vault or earlier in the file (same origin + same username) is skipped, never overwritten. The buffers that
// hold a password are wiped (SecureZeroMemory) once used and sized up front so they do not reallocate (best effort:
// the vault's own DPAPI call and the C++ runtime may still keep a transient copy); the caller wipes the file's bytes.
// Nothing here logs.
#include "password-vault.h"
#include <cstdint>
#include <string>
#include <vector>

namespace PasswordCsv {

struct Row { std::wstring url, user, password; };
struct Counts { std::size_t imported = 0, skipped = 0; };

inline void Wipe(std::string& s) { if (!s.empty()) SecureZeroMemory(&s[0], s.size()); s.clear(); }
inline void Wipe(std::wstring& s) { if (!s.empty()) SecureZeroMemory(&s[0], s.size() * sizeof(wchar_t)); s.clear(); }
inline void Wipe(std::vector<Row>& rows) { for (auto& r : rows) Wipe(r.password); rows.clear(); }

// UTF-8 -> UTF-16 straight into `out` (no temporary left on the stack); invalid UTF-8 gives "".
inline void WideInto(const std::string& s, std::wstring& out) {
    out.clear(); if (s.empty()) return;
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0); if (n <= 0) return;
    out.resize(static_cast<std::size_t>(n)); MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), &out[0], n);
}
inline std::string LowerTrim(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) --b;
    std::string r = s.substr(a, b - a); for (auto& c : r) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return r;
}

// `rows`: every record after the header (url, username, password as written; a missing username is ""). False when
// the text is not such a file (no header with « url » and « password » columns, or an unterminated quote): `rows` is
// then empty. The field buffer is reserved once to the whole text, so it never reallocates (no stray copy), and every
// record's fields are wiped once converted.
inline bool Parse(const std::string& bytes, std::vector<Row>& rows) {
    Wipe(rows);
    std::size_t i = bytes.size() >= 3 && bytes.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    std::string field; field.reserve(bytes.size());
    // Reserved up front: a vector that grows moves its strings, and a short string moves by copy (a stray copy).
    std::vector<std::string> record; record.reserve(32);
    std::size_t lines = 1; for (char c : bytes) if (c == '\n') ++lines;
    rows.reserve(lines);
    int url = -1, user = -1, pass = -1; bool header = true, ok = true;
    auto wipeRecord = [&] { for (auto& f : record) Wipe(f); record.clear(); };
    auto endRecord = [&] {
        if (record.size() == 1 && record[0].empty()) { record.clear(); return; }   // a blank line
        if (header) {
            for (std::size_t k = 0; k < record.size(); ++k) {
                const std::string name = LowerTrim(record[k]);
                if (name == "url" && url < 0) url = static_cast<int>(k);
                else if (name == "username" && user < 0) user = static_cast<int>(k);
                else if (name == "password" && pass < 0) pass = static_cast<int>(k);
            }
            const std::size_t columns = record.size(); header = false; record.clear(); record.reserve(columns + 8);
            if (url < 0 || pass < 0) ok = false;
            return;
        }
        rows.emplace_back(); Row& r = rows.back();   // built in place: no moved-from copy of the password
        if (url < static_cast<int>(record.size())) WideInto(record[url], r.url);
        if (user >= 0 && user < static_cast<int>(record.size())) WideInto(record[user], r.user);
        if (pass < static_cast<int>(record.size())) WideInto(record[pass], r.password);
        wipeRecord();
    };
    auto endField = [&] { record.emplace_back(field.data(), field.size()); SecureZeroMemory(&field[0], field.size()); field.clear(); };
    while (ok && i < bytes.size()) {
        if (bytes[i] == '"' && field.empty()) {   // a quoted field
            ++i; bool closed = false;
            while (i < bytes.size()) {
                if (bytes[i] == '"') { if (i + 1 < bytes.size() && bytes[i + 1] == '"') { field.push_back('"'); i += 2; continue; } ++i; closed = true; break; }
                field.push_back(bytes[i++]);
            }
            if (!closed) { ok = false; break; }
            while (i < bytes.size() && bytes[i] != ',' && bytes[i] != '\r' && bytes[i] != '\n') field.push_back(bytes[i++]);   // tolerated: text after the closing quote
            continue;
        }
        const char c = bytes[i];
        if (c == ',') { endField(); ++i; }
        else if (c == '\r' || c == '\n') { endField(); endRecord(); i += c == '\r' && i + 1 < bytes.size() && bytes[i + 1] == '\n' ? 2 : 1; }
        else { field.push_back(c); ++i; }
    }
    if (ok && (!field.empty() || !record.empty())) { endField(); endRecord(); }
    if (!field.empty()) SecureZeroMemory(&field[0], field.size());
    if (field.capacity()) { field.resize(field.capacity()); SecureZeroMemory(&field[0], field.size()); }
    wipeRecord();
    if (!ok || header) { Wipe(rows); return false; }
    return true;
}

// Into `store` (not committed): each https row not already there. Wipes every password of `rows` and clears it.
inline Counts Import(Vault::Store& store, std::vector<Row>& rows, std::int64_t now) {
    Counts c;
    for (auto& r : rows) {
        const std::wstring origin = Vault::CanonicalOrigin(r.url);
        bool known = origin.empty() || r.password.empty();
        for (const auto& e : store.Entries()) if (!known && e.origin == origin && e.user == r.user) known = true;
        if (known || store.Save(origin, r.user, r.password, now) != Vault::Store::Saved::Added) ++c.skipped; else ++c.imported;
        Wipe(r.password);
    }
    rows.clear();
    return c;
}

} // namespace PasswordCsv
