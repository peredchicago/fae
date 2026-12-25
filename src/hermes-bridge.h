#pragma once
// « Pont Hermès »: the local server Hermès talks to. Off unless Réglages › Hermès is on; then one thread
// blocked in accept() on 127.0.0.1 (a port Windows picks), nothing else at rest. A request (POST / with a JSON body)
// is checked by HermesHttp::Refusal, handed to the UI thread (`Call`, posted as `HermesCallMessage`) and answered when
// the UI thread finishes it. No DevTools port is ever opened: the actions go through WebView2, tab by tab
// (src/hermes-space.h).
// The address and a new random token are written at each start to <profile>\hermes-pont.json, readable by the Windows
// account alone, deleted when the server stops (or at the next start, after a crash: DropLeftover), never logged. Winsock is loaded at the first start, not by the program.
#include <winsock2.h>
#include <bcrypt.h>
#include <sddl.h>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include "hermes-http.h"

namespace HermesBridge {
struct Call {
    std::string body;
    std::atomic<bool> gone{false};   // the client hung up: what it asked for stops
    void Finish(int status, std::string text) { { std::lock_guard<std::mutex> g(lock_); if (done_) return; done_ = true; status_ = status; text_ = std::move(text); } ready_.notify_all(); }
    bool WaitFor(int ms) { std::unique_lock<std::mutex> g(lock_); return ready_.wait_for(g, std::chrono::milliseconds(ms), [&] { return done_; }); }
    int status_ = 0; std::string text_;
private:
    std::mutex lock_; std::condition_variable ready_; bool done_ = false;
};
struct Sockets {
#define FAE_WS(name) decltype(&::name) name = nullptr
    FAE_WS(WSAStartup); FAE_WS(socket); FAE_WS(bind); FAE_WS(listen); FAE_WS(getsockname); FAE_WS(accept); FAE_WS(closesocket);
    FAE_WS(shutdown); FAE_WS(recv); FAE_WS(send); FAE_WS(setsockopt); FAE_WS(select);
#undef FAE_WS
    bool Load() {
        if (select) return true;
        HMODULE m = LoadLibraryExW(L"ws2_32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); if (!m) return false;
        bool ok = true; auto get = [&](auto& f, const char* n) { f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(reinterpret_cast<void*>(GetProcAddress(m, n))); ok = ok && f; };
        get(WSAStartup, "WSAStartup"); get(socket, "socket"); get(bind, "bind"); get(listen, "listen"); get(getsockname, "getsockname"); get(accept, "accept");
        get(closesocket, "closesocket"); get(shutdown, "shutdown"); get(recv, "recv"); get(send, "send"); get(setsockopt, "setsockopt"); get(select, "select");
        WSADATA data{}; if (!ok || WSAStartup(MAKEWORD(2, 2), &data) != 0) { select = nullptr; return false; }
        return true;
    }
};
inline Sockets ws;

// What the threads share; it outlives the Server while a connection ends.
struct Shared {
    HWND window = nullptr; UINT message = 0; unsigned port = 0; std::string token;
    std::atomic<bool> stopping{false}; std::atomic<int> open{0}, let{0};   // connections; those whose token was right
    std::mutex lock; std::deque<std::shared_ptr<Call>> waiting;
};
// A connection that has not shown its token yet counts apart and has little time: silent ones never keep Hermès out.
constexpr int MaxConnections = 8, MaxStrangers = 32, IdleMs = 10000, HeadMs = 2000;

inline bool SendAll(SOCKET s, const std::string& data) {
    for (size_t at = 0; at < data.size();) { const int n = ws.send(s, data.data() + at, static_cast<int>(std::min<size_t>(data.size() - at, 1 << 20)), 0); if (n <= 0) return false; at += static_cast<size_t>(n); }
    return true;
}
// True once the client closed its side (nothing more is expected from it after its request).
inline bool HungUp(SOCKET s) { fd_set f; FD_ZERO(&f); FD_SET(s, &f); timeval zero{0, 0}; char c; return ws.select(0, &f, nullptr, nullptr, &zero) > 0 && ws.recv(s, &c, 1, MSG_PEEK) <= 0; }

inline void SetPatience(SOCKET s, DWORD ms) { ws.setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms); }
// What the client still sends is read and dropped (a while): closing on unread data would reset the connection, and the
// client would never read why it was refused.
inline void Drain(SOCKET s, size_t left) {
    char b[8192]; const ULONGLONG until = GetTickCount64() + HeadMs; ws.shutdown(s, SD_SEND); SetPatience(s, 500);
    for (left = std::min<size_t>(left, 64u << 20); left && GetTickCount64() < until;) { const int n = ws.recv(s, b, sizeof b, 0); if (n <= 0) return; left -= std::min(left, static_cast<size_t>(n)); }
}
struct Counted { std::atomic<int>& n; const int now; explicit Counted(std::atomic<int>& c) : n(c), now(++c) {} ~Counted() { --n; } };
inline void Serve(const std::shared_ptr<Shared>& sh, SOCKET s) {
    const DWORD idle = IdleMs; SetPatience(s, HeadMs); ws.setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&idle), sizeof idle);
    std::string in; size_t end = std::string::npos; char buffer[8192]; const ULONGLONG began = GetTickCount64(); ULONGLONG allowed = HeadMs;
    auto more = [&] { if (GetTickCount64() - began > allowed) return false; const int n = ws.recv(s, buffer, sizeof buffer, 0); if (n <= 0) return false; in.append(buffer, static_cast<size_t>(n)); return true; };
    while ((end = in.find("\r\n\r\n")) == std::string::npos) if (in.size() > HermesHttp::MaxHead || !more()) return;
    HermesHttp::Head head; int refused = 400;
    if (HermesHttp::Parse(in.substr(0, end), head)) refused = HermesHttp::Refusal(head, sh->port, sh->token);
    std::unique_ptr<Counted> let; if (!refused) { let = std::make_unique<Counted>(sh->let); if (let->now > MaxConnections) refused = 503; }
    if (refused) { SendAll(s, HermesHttp::Reply(refused, std::string(HermesHttp::Reason(refused)) + "\n")); const size_t had = in.size() - end - 4; Drain(s, head.length > had ? head.length - had : 0); return; }
    allowed = 3 * IdleMs; SetPatience(s, IdleMs); in.erase(0, end + 4); while (in.size() < head.length) if (!more()) return;
    in.resize(head.length);
    auto call = std::make_shared<Call>(); call->body = std::move(in);
    { std::lock_guard<std::mutex> g(sh->lock); if (sh->stopping) return; sh->waiting.push_back(call); }
    PostMessageW(sh->window, sh->message, 0, 0);
    while (!call->WaitFor(250)) {
        if (sh->stopping) return;
        if (!call->gone && HungUp(s)) { call->gone = true; PostMessageW(sh->window, sh->message, 0, 0); return; }
    }
    SendAll(s, HermesHttp::Reply(call->status_, call->text_));
}

class Server {
public:
    ~Server() { Stop(); }
    bool Running() const { return shared_ != nullptr; }
    const std::wstring& Folder() const { return folder_; }
    static std::wstring File(const std::wstring& folder) { return folder + L"\\hermes-pont.json"; }
    // The address file a crash left behind names a port another program may have since. Removed unless a window of the
    // profile holds a server now. True: there was one.
    static bool DropLeftover(const std::wstring& folder, const std::wstring& key) {
        if (GetFileAttributesW(File(folder).c_str()) == INVALID_FILE_ATTRIBUTES) return false;
        HANDLE mine = CreateMutexW(nullptr, TRUE, (L"Local\\FaePontHermes-" + key).c_str()); const bool free = mine && GetLastError() != ERROR_ALREADY_EXISTS;
        const bool gone = free && DeleteFileW(File(folder).c_str()); if (mine) CloseHandle(mine); return gone;
    }
    // One server per profile, whichever of its windows starts it first: false (and nothing said) when another has it.
    bool Start(const std::wstring& folder, const std::wstring& key, HWND window, UINT message, bool* taken = nullptr) {
        if (Running()) return true;
        HANDLE mine = CreateMutexW(nullptr, TRUE, (L"Local\\FaePontHermes-" + key).c_str());
        if (!mine || GetLastError() == ERROR_ALREADY_EXISTS) { if (mine) CloseHandle(mine); if (taken) *taken = true; return false; }
        auto sh = std::make_shared<Shared>(); sh->window = window; sh->message = message; SOCKET s = INVALID_SOCKET;
        const bool ok = ws.Load() && Token(sh->token) && (s = ws.socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)) != INVALID_SOCKET && Listen(s, sh->port) && Write(folder, *sh);
        if (!ok) { if (s != INVALID_SOCKET) ws.closesocket(s); CloseHandle(mine); return false; }
        SetHandleInformation(reinterpret_cast<HANDLE>(s), HANDLE_FLAG_INHERIT, 0);
        mutex_ = mine; socket_ = s; shared_ = sh; folder_ = folder;
        accept_ = std::thread([sh, s] {
            for (;;) {
                const SOCKET c = ws.accept(s, nullptr, nullptr);
                if (c == INVALID_SOCKET) { if (sh->stopping) return; Sleep(50); continue; }
                if (sh->stopping || sh->open >= MaxConnections + MaxStrangers) { ws.closesocket(c); continue; }
                auto here = std::make_shared<Counted>(sh->open);
                try { std::thread([sh, c, here] { Serve(sh, c); ws.shutdown(c, SD_SEND); ws.closesocket(c); }).detach(); } catch (...) { ws.closesocket(c); }
            }
        });
        return true;
    }
    void Stop() {
        if (!Running()) return;
        { std::lock_guard<std::mutex> g(shared_->lock); shared_->stopping = true; for (auto& c : shared_->waiting) c->Finish(503, "Fae\n"); shared_->waiting.clear(); }
        DeleteFileW(File(folder_).c_str()); ws.closesocket(socket_); if (accept_.joinable()) accept_.join();
        shared_.reset(); CloseHandle(mutex_); mutex_ = nullptr; folder_.clear();
    }
    std::shared_ptr<Call> Next() { if (!Running()) return nullptr; std::lock_guard<std::mutex> g(shared_->lock); if (shared_->waiting.empty()) return nullptr; auto c = shared_->waiting.front(); shared_->waiting.pop_front(); return c; }
private:
    std::shared_ptr<Shared> shared_; std::thread accept_; SOCKET socket_ = INVALID_SOCKET; HANDLE mutex_ = nullptr; std::wstring folder_;
    static bool Listen(SOCKET s, unsigned& port) {
        const BOOL only = TRUE; ws.setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&only), sizeof only);
        sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.S_un.S_addr = 0x0100007F;   // 127.0.0.1, network order
        if (ws.bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || ws.listen(s, MaxStrangers) != 0) return false;
        int size = sizeof a; if (ws.getsockname(s, reinterpret_cast<sockaddr*>(&a), &size) != 0) return false;
        port = static_cast<unsigned>((a.sin_port & 0xff) << 8 | a.sin_port >> 8); return port != 0;
    }
    static bool Token(std::string& out) {
        UCHAR r[32]; if (BCryptGenRandom(nullptr, r, sizeof r, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return false;
        out.clear(); for (UCHAR b : r) { out += "0123456789abcdef"[b >> 4]; out += "0123456789abcdef"[b & 15]; } return true;
    }
    // Made anew with its own access list (this Windows account, nobody else), then put in place: never open for a moment.
    static bool Write(const std::wstring& folder, const Shared& sh) {
        HANDLE process = nullptr; if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &process)) return false;
        BYTE user[256]; DWORD size = 0; LPWSTR sid = nullptr; const bool known = GetTokenInformation(process, TokenUser, user, sizeof user, &size) && ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(user)->User.Sid, &sid);
        CloseHandle(process); if (!known) return false;
        const std::wstring rule = L"D:P(A;;FA;;;" + std::wstring(sid) + L")"; LocalFree(sid);
        SECURITY_ATTRIBUTES access{sizeof access, nullptr, FALSE}; if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(rule.c_str(), SDDL_REVISION_1, &access.lpSecurityDescriptor, nullptr)) return false;
        const std::wstring path = File(folder), temp = path + L".tmp"; DeleteFileW(temp.c_str());
        HANDLE f = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, &access, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr); LocalFree(access.lpSecurityDescriptor);
        if (f == INVALID_HANDLE_VALUE) return false;
        const std::string text = "{\"port\":" + std::to_string(sh.port) + ",\"jeton\":\"" + sh.token + "\",\"pid\":" + std::to_string(GetCurrentProcessId()) + "}\n";
        DWORD written = 0; const bool ok = WriteFile(f, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) && written == text.size(); CloseHandle(f);
        if (ok && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
        DeleteFileW(temp.c_str()); return false;
    }
};
}
