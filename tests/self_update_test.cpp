// Fae's own updates as files (src/self-update.h): the signature, a changed or truncated description, the folder, a version
// left aside. The key here is a throwaway one, made for these lines.
#include "../src/self-update.h"
#include <cstdio>
using namespace SelfUpdate;
static int failures = 0;
static void Check(bool ok, const char* what) { if (!ok) { ++failures; std::printf("FAIL: %s\n", what); } else std::printf("ok   %s\n", what); }
static std::string With(std::string s, const std::string& a, const std::string& b) { const auto at = s.find(a); if (at != s.npos) s.replace(at, a.size(), b); return s; }
int main(int argc, char**) {
    if (argc > 1) { Sleep(10000); return 0; }   // stands for the installer at work
    const std::string key = "5cb62adbfda481cc8b0035e9e167f03381a6be6f8f76594081196c2b812ace2e0053b275894a3f01486e594d8e36d045e6fdf6e08adcbd33d67b268e4ffba99a";
    const std::string body = "fae-update 1\nversion=0.3.2200\nsize=5\nsha256=2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824\n";
    const std::string sig = "83604f21e55fd974ad8d26f51d6f6d63865538ec2656495516f61dba512365c50e46795aab7ed890720d8dd18d96699c289cae69070513c584e5c389e4b70d5d", text = body + "signature=" + sig + "\n";
    const auto o = Read(text, key);
    Check(o && o->version == "0.3.2200" && o->size == 5, "a signed description is read");
    Check(!Read(text), "another key's signature: refused by Fae's own key");
    Check(!Read(With(text, "2200", "2201"), key), "the version changed: refused");
    Check(!Read(With(text, "size=5", "size=6"), key), "the size changed: refused");
    Check(!Read(With(text, "sha256=2", "sha256=3"), key), "the hash changed: refused");
    Check(!Read(body, key) && !Read(body + "signature=\n", key) && !Read(body + "signature=" + sig.substr(2) + "\n", key), "no signature, or a short one: refused");
    Check(!Read(text + "version=9.9.9\n", key) && !Read("version=9.9.9\n" + text, key), "a line added around: refused");
    Check(!Read("<html>Wi-Fi</html>", key) && !Read("", key), "a captive page: refused");
    Check(Bytes("0g").empty() && Bytes("abc").empty() && Bytes("00ff") == std::string("\0\xff", 2), "hex");
    Check(o && Matches(*o, "hello") && !Matches(*o, "hellO") && !Matches(*o, "hello "), "the installer against its hash");

    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp); const std::wstring base = std::wstring(tmp) + L"fae-self-update-test";
    std::error_code ec; std::filesystem::remove_all(base, ec); CreateDirectoryW(base.c_str(), nullptr);
    Check(!Waiting(base, "0.3.2199", key), "nothing waits at first");
    Check(Keep(base, text, "hello") && Waiting(base, "0.3.2199", key), "kept: it waits");
    Check(!Waiting(base, "0.3.2200", key) && !Waiting(base, "0.4.1", key), "never the same version, never an older one");
    HANDLE h = Hold(base, *o); Check(h != nullptr, "held for the start");
    if (h) { const HANDLE w = CreateFileW(SetupFile(base).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); Check(w == INVALID_HANDLE_VALUE, "held: nobody writes to it"); if (w != INVALID_HANDLE_VALUE) CloseHandle(w); CloseHandle(h); }
    Check(!SetupRunning(base), "the installer's file at rest");
    { wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH); std::filesystem::create_directories(base + L"\\run\\updates"); CopyFileW(me, SetupFile(base + L"\\run").c_str(), FALSE);
      STARTUPINFOW si{}; si.cb = sizeof(si); PROCESS_INFORMATION pi{}; std::wstring line = L"x --wait"; const bool ok = CreateProcessW(SetupFile(base + L"\\run").c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi) != 0;
      Check(ok && SetupRunning(base + L"\\run"), "the installer at work"); if (ok) { TerminateProcess(pi.hProcess, 0); WaitForSingleObject(pi.hProcess, 5000); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); } }
    ProfileStore::WriteAtomic(SetupFile(base), "hellO"); Check(Waiting(base, "0.3.2199", key) && !Hold(base, *o), "same size, other bytes: not started");
    ProfileStore::WriteAtomic(SetupFile(base), "hell"); Check(!Waiting(base, "0.3.2199", key), "cut short: nothing waits");
    State s; s.checked = 1000; s.off = true; s.tried = "0.3.2200"; s.tries = 1; s.from = "0.3.2199"; Check(WriteState(base, s), "state written");
    auto r = ReadState(base); Check(r.checked == 1000 && r.off && r.tried == "0.3.2200" && r.tries == 1 && r.from == "0.3.2199", "state read back");
    Check(!Due(r, 1000 + 86399) && Due(r, 1000 + 86400) && Due(r, 5) && Due(State{}, 5), "once a day, a clock set back included");
    Keep(base, text, "hello"); Check(Waiting(base, "0.3.2199", key).has_value(), "tried once: tried again");
    r.tries = 2; WriteState(base, r); Check(!Waiting(base, "0.3.2199", key), "tried twice in vain: left aside");
    Drop(base); r.tries = 0; WriteState(base, r); Check(!Waiting(base, "0.3.2199", key), "dropped");
    std::filesystem::remove_all(base, ec); std::printf("%d failure(s)\n", failures); return failures != 0;
}
