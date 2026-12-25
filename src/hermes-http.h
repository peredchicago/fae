#pragma once
// « Pont Hermès »: the HTTP side of the local bridge, without any window or engine. What a request must
// carry to be let in is decided here (Refusal), before its body is even read. Pure C++17: tests/hermes_http_test.cpp.
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <string>

namespace HermesHttp {
constexpr size_t MaxHead = 16 * 1024, MaxBody = 1024 * 1024;

struct Head {
    std::string method, target;
    std::map<std::string, std::string> fields;   // lower-case names; a repeated name refuses the request (Parse)
    size_t length = 0;                           // Content-Length
    const std::string* Get(const char* name) const { auto it = fields.find(name); return it == fields.end() ? nullptr : &it->second; }
};
inline std::string Lower(std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
inline std::string Trim(const std::string& s) { const auto a = s.find_first_not_of(" \t"); return a == std::string::npos ? "" : s.substr(a, s.find_last_not_of(" \t") - a + 1); }

// `text`: everything up to the blank line (excluded). Chunked bodies are not taken: our clients send a length.
inline bool Parse(const std::string& text, Head& out) {
    out = {}; size_t at = text.find("\r\n"); const std::string first = text.substr(0, at);
    const size_t a = first.find(' '), b = a == std::string::npos ? a : first.find(' ', a + 1);
    if (b == std::string::npos || first.compare(b + 1, 7, "HTTP/1.") != 0) return false;
    out.method = first.substr(0, a); out.target = first.substr(a + 1, b - a - 1);
    while (at != std::string::npos) {
        const size_t from = at + 2; at = text.find("\r\n", from);
        const std::string line = text.substr(from, at == std::string::npos ? at : at - from);
        const size_t colon = line.find(':'); if (colon == std::string::npos || !colon || line[0] == ' ' || line[0] == '\t') return false;
        if (!out.fields.emplace(Lower(line.substr(0, colon)), Trim(line.substr(colon + 1))).second) return false;
    }
    if (out.Get("transfer-encoding")) return false;
    if (const auto* n = out.Get("content-length")) {
        if (n->empty() || n->size() > 9 || n->find_first_not_of("0123456789") != std::string::npos) return false;
        out.length = static_cast<size_t>(std::strtoul(n->c_str(), nullptr, 10));
    }
    return true;
}
// Host must name this machine by its loopback address: a page that rebinds its own name to 127.0.0.1 still sends that name.
inline bool LocalHost(const std::string& host, unsigned port) {
    const std::string h = Lower(host), p = ":" + std::to_string(port);
    return h == "127.0.0.1" + p || h == "localhost" + p;
}
// The time taken does not depend on where the first difference is.
inline bool SameToken(const std::string& given, const std::string& expected) {
    unsigned diff = expected.empty() || given.size() != expected.size();
    for (size_t i = 0; i < expected.size(); ++i) diff |= static_cast<unsigned char>(i < given.size() ? given[i] : 0) ^ static_cast<unsigned char>(expected[i]);
    return diff == 0;
}
// 0: let in. A browser adds Origin (or Sec-Fetch-*) to what a page sends and no page can take it away: refused before
// the token is looked at, so a page never learns whether a token was right.
inline int Refusal(const Head& h, unsigned port, const std::string& token) {
    const auto* host = h.Get("host");
    if (!host || !LocalHost(*host, port) || h.Get("origin") || h.Get("sec-fetch-site") || h.Get("sec-fetch-mode")) return 403;
    const auto* auth = h.Get("authorization");
    if (!auth || auth->compare(0, 7, "Bearer ") != 0 || !SameToken(auth->substr(7), token)) return 401;
    if (h.target != "/") return 404;
    if (h.method != "POST") return 405;
    if (h.length > MaxBody) return 413;
    return 0;
}
inline const char* Reason(int status) {
    switch (status) {
    case 200: return "OK"; case 400: return "Bad Request"; case 401: return "Unauthorized"; case 403: return "Forbidden"; case 404: return "Not Found";
    case 405: return "Method Not Allowed"; case 413: return "Content Too Large"; default: return "Service Unavailable";
    }
}
inline std::string Reply(int status, const std::string& body) {
    return "HTTP/1.1 " + std::to_string(status) + " " + Reason(status) + "\r\nContent-Type: text/plain; charset=utf-8\r\nX-Content-Type-Options: nosniff\r\nCache-Control: no-store\r\nContent-Length: "
        + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
}
}
