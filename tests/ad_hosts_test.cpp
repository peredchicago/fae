// The sites the ad blocker leaves alone (src/ad-hosts.h). -Wall -Wextra -Werror.
#include <cstdio>
#include "../src/ad-hosts.h"
static int failures = 0, checks = 0;
static void Check(bool ok, const char* what) { ++checks; if (!ok) { ++failures; std::printf("FAIL %s\n", what); } }
int main() {
    using namespace AdHosts;
    Check(HostOf(L"https://www.Lemonde.fr/a?b#c") == L"lemonde.fr", "www. and the case go");
    Check(HostOf(L"http://localhost:3000/") == L"localhost", "the port goes");
    Check(HostOf(L"https://m.example.co.uk/") == L"m.example.co.uk", "a subdomain stays itself");
    Check(HostOf(L"https://www.fr/") == L"www.fr", "www. is kept when it is the domain");
    Check(HostOf(L"https://[::1]:80/").empty() && HostOf(L"about:blank").empty() && HostOf(L"file:///c:/x").empty(), "no entry for the rest");
    Check(HostOf(L"https://user:pw@example.com/") == L"example.com", "no credentials");
    Check(!Valid(L"a'b.com") && !Valid(L"a b") && !Valid(L".com") && !Valid(L""), "nothing that could leave a quoted string");
    List l; Set(l, L"example.com", true); Set(l, L"example.com", true);
    Check(l.size() == 1 && Has(l, L"news.example.com") && !Has(l, L"badexample.com") && !Has(l, L""), "an entry covers its subdomains only");
    Set(l, L"a.example.com", true); Check(l.size() == 1, "already covered: nothing added");
    Set(l, L"a.example.com", false); Check(l.empty(), "blocked again: the entry that covered it goes");
    Set(l, L"a.example.com", true); Set(l, L"b.org", true); Set(l, L"example.com", true); Check(l.size() == 2 && l[0] == L"b.org", "the domain replaces its subdomains");
    Check(Parse(Text(l)) == l, "file round trip");
    Check(Parse("b.org\r\n\nBAD HOST\nx';alert(1)\na.org") == List({L"a.org", L"b.org"}), "a damaged file keeps its good lines");
    std::printf("%d checks, %d failures\n", checks, failures); return failures ? 1 : 0;
}
