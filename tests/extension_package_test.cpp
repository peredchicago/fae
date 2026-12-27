// Chrome extension packages (src/extension-package.h): store addresses, CRX2/CRX3 headers, the zip unpacked safely
// (_metadata skipped, traversal refused, checksums), the manifest and its __MSG_ texts, the key written back.
// Build: g++ -std=c++17 -static tests/extension_package_test.cpp -lbcrypt -o build/extension_package_test.exe
#include "../src/extension-package.h"
#include <cstdio>

static int failures = 0;
static void Check(bool ok, const char* what) { if (!ok) { ++failures; std::printf("FAIL: %s\n", what); } else std::printf("ok   %s\n", what); }
using namespace ExtensionPackage;

static void Put16(std::string& s, unsigned v) { s += char(v & 255); s += char((v >> 8) & 255); }
static void Put32(std::string& s, std::uint32_t v) { for (int i = 0; i < 4; ++i) s += char((v >> (8 * i)) & 255); }
// A stored-only zip of (name, body) pairs.
static std::string Zip(const std::vector<std::pair<std::string, std::string>>& files, bool badCrc = false) {
    std::string out, dir;
    for (const auto& [name, body] : files) {
        const std::uint32_t crc = Deflate::Crc32(body.data(), body.size()) ^ (badCrc ? 1u : 0u);
        const std::uint32_t offset = (std::uint32_t)out.size();
        Put32(out, 0x04034b50); Put16(out, 20); Put16(out, 0); Put16(out, 0); Put16(out, 0); Put16(out, 0);
        Put32(out, crc); Put32(out, (std::uint32_t)body.size()); Put32(out, (std::uint32_t)body.size()); Put16(out, (unsigned)name.size()); Put16(out, 0);
        out += name; out += body;
        Put32(dir, 0x02014b50); Put16(dir, 20); Put16(dir, 20); Put16(dir, 0); Put16(dir, 0); Put16(dir, 0); Put16(dir, 0);
        Put32(dir, crc); Put32(dir, (std::uint32_t)body.size()); Put32(dir, (std::uint32_t)body.size()); Put16(dir, (unsigned)name.size());
        Put16(dir, 0); Put16(dir, 0); Put16(dir, 0); Put16(dir, 0); Put32(dir, 0); Put32(dir, offset); dir += name;
    }
    const std::uint32_t at = (std::uint32_t)out.size(); out += dir;
    Put32(out, 0x06054b50); Put16(out, 0); Put16(out, 0); Put16(out, (unsigned)files.size()); Put16(out, (unsigned)files.size());
    Put32(out, (std::uint32_t)dir.size()); Put32(out, at); Put16(out, 0);
    return out;
}
static std::string Field(unsigned field, const std::string& v) {   // protobuf length-delimited field
    std::string s; std::uint64_t tag = (std::uint64_t(field) << 3) | 2;
    while (tag >= 128) { s += char((tag & 127) | 128); tag >>= 7; } s += char(tag);
    std::uint64_t n = v.size(); while (n >= 128) { s += char((n & 127) | 128); n >>= 7; } s += char(n);
    return s + v;
}
static std::wstring TempFolder(const wchar_t* name) {
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp); std::wstring f = std::wstring(tmp) + name;
    std::error_code ec; std::filesystem::remove_all(f, ec); return f;
}
static bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

int main() {
    // Store addresses.
    const std::wstring id = L"ddkjiahejlhfcafbddmgiahcphecmpfh";
    Check(StoreIdFromUrl(L"https://chromewebstore.google.com/detail/ublock-origin-lite/ddkjiahejlhfcafbddmgiahcphecmpfh") == id, "store: /detail/<slug>/<id>");
    Check(StoreIdFromUrl(L"https://chromewebstore.google.com/detail/ddkjiahejlhfcafbddmgiahcphecmpfh?hl=fr") == id, "store: /detail/<id>?query");
    Check(StoreIdFromUrl(L"https://chrome.google.com/webstore/detail/x/ddkjiahejlhfcafbddmgiahcphecmpfh") == id, "store: former address");
    Check(StoreIdFromUrl(L"https://chromewebstore.google.com/category/extensions").empty(), "store: a list page has no id");
    Check(StoreIdFromUrl(L"https://evil.test/chromewebstore.google.com/detail/a/ddkjiahejlhfcafbddmgiahcphecmpfh").empty(), "store: another host is not the store");
    Check(StoreIdFromUrl(L"https://chromewebstore.google.com/detail/x/ddkjiahejlhfcafbddmgiahcphecmpfz").empty(), "store: a letter past p is no id");
    Check(CrxUrl(id, L"143.0.3650.96").find(L"prodversion=143.0.3650.96&acceptformat=crx2,crx3&x=id%3Dddkjiahejlhfcafbddmgiahcphecmpfh%26uc") != std::wstring::npos, "crx url");

    // Ids and base64.
    Check(Base64("Man") == "TWFu" && Base64("Ma") == "TWE=" && Base64("M") == "TQ==", "base64");
    Check(IsId(IdFromKey("any key")), "an id from a key is 32 letters a..p");

    // CRX3 with two proofs: the one whose hash is crx_id is the key.
    const std::string key = "fake-der-public-key-0123456789", other = "another-key";
    const std::string hash = Sha256(key.data(), key.size());
    const std::string header = Field(2, Field(1, other) + Field(2, "sig")) + Field(2, Field(1, key) + Field(2, "sig")) + Field(10000, Field(1, hash.substr(0, 16)));
    const std::string zip = Zip({{"manifest.json", "{\n  // a comment\n  \"name\": \"__MSG_appName__\", \"version\": \"1.2\", \"default_locale\": \"en\",\n"
                                                   "  \"action\": {\"default_popup\": \"/popup.html\", \"default_icon\": {\"16\": \"i16.png\", \"48\": \"i48.png\", \"128\": \"i128.png\"}},\n"
                                                   "  \"options_ui\": {\"page\": \"options.html\"},\n  \"manifest_version\": 3,\n}"},
                                 {"_locales/en/messages.json", "{\"appName\": {\"message\": \"Test Extension\"}}"},
                                 {"_locales/fr/messages.json", "{\"APPNAME\": {\"message\": \"Extension de test\"}}"},
                                 {"js/", ""}, {"js/popup.js", "console.log(1)"},
                                 {"_metadata/verified_contents.json", "[]"}});
    std::string crx = "Cr24"; Put32(crx, 3); Put32(crx, (std::uint32_t)header.size()); crx += header; crx += zip;
    Crx parsed; std::string error;
    Check(ParseCrx(crx, parsed, error) && parsed.key == key && parsed.id == IdFromKey(key) && parsed.zip == 12 + header.size(), "crx3: key found by crx_id, zip offset");
    // CRX2.
    std::string crx2 = "Cr24"; Put32(crx2, 2); Put32(crx2, (std::uint32_t)key.size()); Put32(crx2, 3); crx2 += key + "sig" + zip;
    Check(ParseCrx(crx2, parsed, error) && parsed.key == key && parsed.zip == 16 + key.size() + 3, "crx2");
    Check(!ParseCrx("PK\x03\x04", parsed, error), "a zip is not a crx");
    std::string wrongId = "Cr24"; const std::string h2 = Field(2, Field(1, other)) + Field(10000, Field(1, hash.substr(0, 16)));
    Put32(wrongId, 3); Put32(wrongId, (std::uint32_t)h2.size()); wrongId += h2 + zip;
    Check(!ParseCrx(wrongId, parsed, error) && error == "crx3_no_key", "crx3: no proof matching crx_id is refused");

    // Unpack, read, localise, key.
    ParseCrx(crx, parsed, error);
    const std::wstring folder = TempFolder(L"fae-extension-package-test");
    Check(ExtractZip(crx, parsed.zip, folder, error), "zip unpacked");
    Check(Exists(folder + L"\\js\\popup.js") && Exists(folder + L"\\_locales\\fr\\messages.json"), "files and folders unpacked");
    Check(!Exists(folder + L"\\_metadata"), "_metadata skipped");
    Manifest m;
    Check(ReadManifest(folder, m, error) && m.version == "1.2" && m.popup == "popup.html" && m.options == "options.html" && m.icon == "i48.png" && !m.theme && !m.hasKey, "manifest with comments and a trailing comma");
    Check(Localized(folder, m, "fr-FR", m.name) == "Extension de test", "__MSG_ in French (case-insensitive key)");
    Check(Localized(folder, m, "de", m.name) == "Test Extension", "__MSG_ falls back to the default locale");
    Check(AddKey(folder, parsed.key) && ReadManifest(folder, m, error) && m.hasKey && Str(m.json.Get("key")) == Base64(parsed.key), "key written into the manifest");
    {   // the service worker started through Fae's file; its own scripts still beside it
        const std::wstring w = TempFolder(L"fae-extension-package-worker"); std::filesystem::create_directories(std::filesystem::path(w + L"\\js"));
        auto put = [&](const char* type) { std::ofstream(std::filesystem::path(w + L"\\manifest.json"), std::ios::binary | std::ios::trunc) << "{\"name\":\"n\",\"manifest_version\":3,\"background\":{\"service_worker\":\"js/bg.js\"" << type << "}}"; WrapWorker(w); };
        std::string t; put(""); Check(ReadManifest(w, m, error) && Str(m.json.Get("background")->Get("service_worker")) == "js/fae-worker.js" && ReadFile(w + L"\\js\\fae-worker.js", t) && t == "importScripts('fae-tabs.js','bg.js');\n", "worker wrapped (classic)");
        put(",\"type\":\"module\""); Check(ReadFile(w + L"\\js\\fae-worker.js", t) && t == "import './fae-tabs.js';\nimport './bg.js';\n", "worker wrapped (module)");
        Check(!Exists(w + L"\\fae-known.txt"), "a new install is not known yet"); std::ofstream(std::filesystem::path(w + L"\\js\\fae-tabs.js")) << "old"; WorkerKnown(w);
        Check(ReadFile(w + L"\\js\\fae-tabs.js", t) && t == WorkerTabs && Exists(w + L"\\fae-known.txt"), "known: its worker file is up to date");
        Check(ReadManifest(w, m, error) && Str(m.json.Get("background")->Get("service_worker")) == "js/fae-worker.js" && ReadFile(w + L"\\js\\fae-worker.js", t) && t == "import './fae-tabs.js';\nimport './bg.js';\n", "known: never wrapped twice");
        Check(!WorkerSettled(w) && ReadFile(w + L"\\fae-known.txt", t) && t == "1", "no version in the manifest: left as it is");
        std::filesystem::remove(std::filesystem::path(w + L"\\fae-known.txt")); std::ofstream(std::filesystem::path(w + L"\\manifest.json"), std::ios::binary | std::ios::trunc) << "{\"name\":\"n\",\"version\":\"2.1\",\"manifest_version\":3}";
        Check(!IsKnown(w) && WorkerSettled(w) && IsKnown(w) && ReadFile(w + L"\\fae-known.txt", t) && t == "2.1", "settled: the version its welcome was shown for, without a worker too");
        Check(!WorkerSettled(w) && (WorkerKnown(w), ReadFile(w + L"\\fae-known.txt", t)) && t == "2.1", "settled once; a start does not forget the version");
    }

    // Refusals.
    const std::wstring bad = TempFolder(L"fae-extension-package-bad");
    Check(!ExtractZip(Zip({{"../evil.txt", "x"}}), 0, bad, error) && error == "zip_unsafe_path", "zip: .. refused");
    Check(!ExtractZip(Zip({{"C:/evil.txt", "x"}}), 0, bad, error) && error == "zip_unsafe_path", "zip: drive refused");
    Check(!ExtractZip(Zip({{"/evil.txt", "x"}}), 0, bad, error) && error == "zip_unsafe_path", "zip: absolute refused");
    Check(!ExtractZip(Zip({{"con.txt", "x"}}), 0, bad, error) && error == "zip_unsafe_path", "zip: device name refused");
    Check(!ExtractZip(Zip({{"a.txt", "x"}}, true), 0, bad, error) && error == "zip_checksum", "zip: bad checksum refused");
    Check(!Exists(TempFolder(L"evil.txt")), "nothing written outside");
    Limits tiny; tiny.total = 3;
    Check(!ExtractZip(Zip({{"a.txt", "1234"}}), 0, bad, error, tiny) && error == "zip_too_large", "zip: size bounded");

    // Comments and trailing commas only outside strings.
    StrictJson::Value v;
    Check(ParseJsonc("{\"a\": \"http://x // not a comment\", /* c */ \"b\": [1,2,],}", v) && Str(v.Get("a")) == "http://x // not a comment", "jsonc keeps // inside strings");
    std::error_code ec; std::filesystem::remove_all(folder, ec); std::filesystem::remove_all(bad, ec);
    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
