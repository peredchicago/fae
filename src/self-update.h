#pragma once
// Fae's own updates as files: no UI, no network. Header only, any thread. The browser side: src/self-update-host.h.
//   fae-update.txt, published beside each installer (tools/release/package.py):
//     fae-update 1
//     version=0.3.2200
//     size=<bytes of Fae-Setup.exe>
//     sha256=<its SHA-256, hex>
//     signature=<ECDSA P-256 over the SHA-256 of every line above, r then s, hex>
//   The key is the publisher's (PublicKey): neither GitHub nor the network is trusted. Checked when downloaded, and again
//   just before the installer runs, on a file nobody can write to meanwhile.
//   <Fae>\updates\: fae-update.txt, Fae-Setup.exe (whole and checked, or absent), state.txt, reopen.txt; while the
//   installer works, old\ (the version being replaced) and installing (left behind when it was cut short).
#include "extension-package.h"   // Sha256
#include "extension-update.h"    // versions: VersionParts, Newer, Day
#include "profile-store.h"
#include <optional>

namespace SelfUpdate {
inline constexpr const char* PublicKey = "55dabcca22e7eec9ebc0a284967c94c2d2448b7d0f46d364b5e684305133033bafc86597036a1dea48be500656f02ddb392cd08e0f00cf25ea630e0c29777e9a";
inline constexpr const wchar_t* Installing = L"Local\\Fae.Installing";   // held by the installer while it replaces the program (tools/release/installer.iss)
inline constexpr size_t MostBytes = 200u << 20;
inline constexpr int Tries = 2;   // a version whose installer ran twice without taking its place is left aside

struct Offer { std::string version, sha256; unsigned long long size = 0; };

inline std::string Bytes(std::string_view hex) {
    std::string out; if (hex.size() % 2) return out;
    auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    for (size_t i = 0; i < hex.size(); i += 2) { const int a = digit(hex[i]), b = digit(hex[i + 1]); if (a < 0 || b < 0) return {}; out += static_cast<char>(a * 16 + b); }
    return out;
}
inline bool Signed(const std::string& text, std::string_view signatureHex, std::string_view keyHex) {
    const auto key = Bytes(keyHex), signature = Bytes(signatureHex), hash = ExtensionPackage::Sha256(text.data(), text.size());
    if (key.size() != 64 || signature.size() != 64 || hash.size() != 32) return false;
    std::string blob(sizeof(BCRYPT_ECCKEY_BLOB), '\0'); auto* head = reinterpret_cast<BCRYPT_ECCKEY_BLOB*>(blob.data());
    head->dwMagic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC; head->cbKey = 32; blob += key;
    BCRYPT_ALG_HANDLE alg = nullptr; if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) != 0) return false;
    BCRYPT_KEY_HANDLE k = nullptr; bool ok = false;
    if (BCryptImportKeyPair(alg, nullptr, BCRYPT_ECCPUBLIC_BLOB, &k, (PUCHAR)blob.data(), (ULONG)blob.size(), 0) == 0) {
        ok = BCryptVerifySignature(k, nullptr, (PUCHAR)hash.data(), 32, (PUCHAR)signature.data(), 64, 0) == 0; BCryptDestroyKey(k);
    }
    BCryptCloseAlgorithmProvider(alg, 0); return ok;
}
// The offer in a signed fae-update.txt; nothing when a line is missing, added, out of order, or the signature is not the key's.
inline std::optional<Offer> Read(const std::string& text, std::string_view key = PublicKey) {
    if (text.size() > 4096) return {};
    const auto at = text.find("signature="); if (at == std::string::npos || at == 0 || text[at - 1] != '\n') return {};
    std::string signature = text.substr(at + 10); while (!signature.empty() && (signature.back() == '\n' || signature.back() == '\r')) signature.pop_back();
    const std::string signedPart = text.substr(0, at); if (!Signed(signedPart, signature, key)) return {};
    std::istringstream in(signedPart); std::string line; Offer o;
    auto value = [&](const char* name) { std::string v; if (std::getline(in, line) && line.rfind(name, 0) == 0) v = line.substr(std::strlen(name)); return v; };
    if (!std::getline(in, line) || line != "fae-update 1") return {};
    o.version = value("version="); const auto size = value("size="); o.sha256 = value("sha256=");
    if (std::getline(in, line) || ExtensionUpdate::VersionParts(o.version).empty() || Bytes(o.sha256).size() != 32) return {};
    if (size.empty() || size.size() > 10 || size.find_first_not_of("0123456789") != std::string::npos) return {};
    o.size = std::stoull(size); if (!o.size || o.size > MostBytes) return {};
    return o;
}
inline bool Matches(const Offer& o, const std::string& file) { return file.size() == o.size && ExtensionPackage::Sha256(file.data(), file.size()) == Bytes(o.sha256); }

// ---- The folder -------------------------------------------------------------------------------------------------------
inline std::wstring Folder(const std::wstring& base) { return base + L"\\updates"; }
inline std::wstring OfferFile(const std::wstring& base) { return Folder(base) + L"\\fae-update.txt"; }
inline std::wstring SetupFile(const std::wstring& base) { return Folder(base) + L"\\Fae-Setup.exe"; }
inline std::wstring ReopenFile(const std::wstring& base) { return Folder(base) + L"\\reopen.txt"; }
inline std::wstring CutFile(const std::wstring& base) { return Folder(base) + L"\\installing"; }
// The installer's file is a running program: nobody can open it for writing.
inline bool SetupRunning(const std::wstring& base) {
    const HANDLE f = CreateFileW(SetupFile(base).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_SHARING_VIOLATION;
    CloseHandle(f); return false;
}
// checked: when the releases were last reached; off: no automatic update; tried: the version whose installer ran, and how
// many times; from: the version it replaces, until the new one has said so.
struct State { long long checked = 0; bool off = false; std::string tried, from; int tries = 0; };
inline State ReadState(const std::wstring& base) {
    State s; std::string text; if (!ProfileStore::ReadAll(Folder(base) + L"\\state.txt", text)) return s;
    std::istringstream in(text); std::string line;
    while (std::getline(in, line)) {
        const auto eq = line.find('='); if (eq == std::string::npos) continue; const auto k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "checked") s.checked = std::strtoll(v.c_str(), nullptr, 10); else if (k == "off") s.off = v == "1";
        else if (k == "tried") s.tried = v; else if (k == "tries") s.tries = std::atoi(v.c_str()); else if (k == "from") s.from = v;
    }
    return s;
}
inline bool WriteState(const std::wstring& base, const State& s) {
    CreateDirectoryW(Folder(base).c_str(), nullptr); std::ostringstream o;
    o << "checked=" << s.checked << "\noff=" << (s.off ? 1 : 0) << "\ntried=" << s.tried << "\ntries=" << s.tries << "\nfrom=" << s.from << "\n";
    return ProfileStore::WriteAtomic(Folder(base) + L"\\state.txt", o.str());
}
inline bool Due(const State& s, long long now) { return s.checked <= 0 || now - s.checked >= ExtensionUpdate::Day || s.checked > now; }
inline bool LeftAside(const State& s, const std::string& version) { return s.tried == version && s.tries >= Tries; }
inline void Drop(const std::wstring& base) { DeleteFileW(SetupFile(base).c_str()); DeleteFileW(OfferFile(base).c_str()); }
// The installer beside its signed description, whole: written apart, then renamed; the description comes last.
inline bool Keep(const std::wstring& base, const std::string& text, const std::string& setup) {
    Drop(base); CreateDirectoryW(Folder(base).c_str(), nullptr);
    return ProfileStore::WriteAtomic(SetupFile(base), setup) && ProfileStore::WriteAtomic(OfferFile(base), text);
}
// What waits: newer than `running`, signed, not left aside. The file's own hash is Hold's affair.
inline std::optional<Offer> Waiting(const std::wstring& base, const std::string& running, std::string_view key = PublicKey) {
    std::string text; if (!ProfileStore::ReadAll(OfferFile(base), text)) return {};
    auto o = Read(text, key); if (!o || !ExtensionUpdate::Newer(o->version, running) || LeftAside(ReadState(base), o->version)) return {};
    WIN32_FILE_ATTRIBUTE_DATA d{}; if (!GetFileAttributesExW(SetupFile(base).c_str(), GetFileExInfoStandard, &d)) return {};
    if (((unsigned long long)d.nFileSizeHigh << 32 | d.nFileSizeLow) != o->size) return {};
    return o;
}
// The installer read and checked through a handle that lets nobody write to it: kept open until it has started.
inline HANDLE Hold(const std::wstring& base, const Offer& o) {
    const HANDLE f = CreateFileW(SetupFile(base).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return nullptr;
    std::string all(static_cast<size_t>(o.size), '\0'); size_t have = 0; DWORD got = 0;
    while (have < all.size() && ReadFile(f, all.data() + have, static_cast<DWORD>(std::min<size_t>(1u << 20, all.size() - have)), &got, nullptr) && got) have += got;
    LARGE_INTEGER size{}; if (have == all.size() && GetFileSizeEx(f, &size) && (unsigned long long)size.QuadPart == o.size && Matches(o, all)) return f;
    CloseHandle(f); return nullptr;
}
} // namespace SelfUpdate
