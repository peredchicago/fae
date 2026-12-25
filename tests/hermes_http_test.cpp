// g++ -std=c++17 -static -Wall -Wextra tests/hermes_http_test.cpp -o build/hermes_http_test.exe
#include "../src/hermes-http.h"
#include <cstdio>
using namespace HermesHttp;
static int bad = 0;
static void Expect(bool ok, const char* what) { if (!ok) { ++bad; std::printf("FAIL %s\n", what); } }
static int Ask(const std::string& head, unsigned port = 5000) { Head h; return Parse(head, h) ? Refusal(h, port, "0123456789abcdef") : 400; }
int main() {
    const std::string first = "POST / HTTP/1.1\r\n", host = "Host: 127.0.0.1:5000", token = "\r\nAuthorization: Bearer 0123456789abcdef", size = "\r\nContent-Length: 12";
    Expect(Ask(first + host + token + size) == 0, "a client with the token");
    Expect(Ask(first + "Host: LOCALHOST:5000" + token) == 0, "localhost, any case");
    Expect(Ask(first + host + size) == 401, "no token");
    Expect(Ask(first + host + "\r\nAuthorization: Bearer 0123456789abcdee") == 401, "last character wrong");
    Expect(Ask(first + host + "\r\nAuthorization: Bearer 0123456789abcdef0") == 401, "longer token");
    Expect(Ask(first + host + "\r\nAuthorization: Bearer ") == 401, "empty token");
    Expect(Ask(first + host + "\r\nAuthorization: Basic 0123456789abcdef") == 401, "another scheme");
    Expect(Ask(first + host + token + "\r\nOrigin: https://a.example") == 403, "a page, even with the token");
    Expect(Ask(first + host + token + "\r\norigin: null") == 403, "Origin: null");
    Expect(Ask(first + host + token + "\r\nSec-Fetch-Mode: no-cors") == 403, "a browser's request without Origin");
    Expect(Ask(first + "Host: a.example:5000" + token) == 403, "a name rebound to 127.0.0.1");
    Expect(Ask(first + "Host: 127.0.0.1" + token) == 403 && Ask(first + "Host: 127.0.0.1:5001" + token) == 403, "another port");
    Expect(Ask(first + "Host: 127.0.0.1.a.example:5000" + token) == 403, "a name that starts alike");
    Expect(Ask(first + token.substr(2)) == 403, "no Host");
    Expect(Ask("GET / HTTP/1.1\r\n" + host + token) == 405 && Ask("POST /x HTTP/1.1\r\n" + host + token) == 404, "method and path");
    Expect(Ask(first + host + "\r\nHost: a.example" + token) == 400, "two Hosts");
    Expect(Ask(first + host + token + "\r\nTransfer-Encoding: chunked") == 400, "chunked");
    Expect(Ask(first + host + token + "\r\nContent-Length: -1") == 400 && Ask(first + host + token + "\r\nContent-Length: 9999999999") == 400, "bad lengths");
    Expect(Ask(first + host + token + "\r\nContent-Length: 2000000") == 413, "too large");
    Expect(Ask("POST /") == 400 && Ask("") == 400 && Ask(first + "sans deux points") == 400, "not HTTP");
    { Head h; Expect(!SameToken("", "") && !SameToken("a", "") && Parse(first + host, h) && Refusal(h, 5000, "") == 401, "no token set: nobody enters"); }
    std::printf("hermes http: %d failed\n", bad); return bad != 0;
}
