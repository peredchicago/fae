// Sites and tabs of the sounds panel (src/audio-mixer.h): a muted site never leaves it.
#include <windows.h>
#include <cstdio>
#include <sstream>
#include "../src/audio-mixer.h"
using namespace NativeChrome;
namespace AU = NativeChrome::Audio;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { ++failures; std::printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)

int main() {
    const auto now = Motion::Now(); AU::Volumes v; AU::TabAudio a, b;
    a.SiteChanged(L"a.example", now); b.SiteChanged(L"b.example", now);
    auto rows = [&] { return AU::Rows({{&a, L"A", true}, {&b, L"B", false}}, v, now); };
    CHECK(rows().empty());                                   // nothing heard
    a.SetAudible(true, now); CHECK(rows().size() == 1 && rows()[0].site == L"a.example");
    // Muted, then left and back (or reloaded in a new tab): never audible again, still listed.
    v.Set(L"a.example", 60); v.Set(L"a.example", 0); a.SetAudible(false, now); CHECK(v.Muted(L"a.example") && v.Unmuted(L"a.example") == 60);
    a.SiteChanged(L"c.example", now); auto r = rows(); CHECK(r.size() == 1 && r[0].site == L"a.example" && r[0].tab == -1 && r[0].tabs == 0 && r[0].percent == 0);
    a.SiteChanged(L"a.example", now); CHECK(!a.heard); r = rows(); CHECK(r.size() == 1 && r[0].tab == 0 && r[0].tabs == 1 && r[0].unmuted == 60 && r[0].title == L"A");
    // After a restart: read back; what it was before the mute is not kept, 100 % comes back.
    std::stringstream file; v.Write(file); AU::Volumes again; again.Read(file); CHECK(again.Muted(L"a.example") && again.Unmuted(L"a.example") == 100);
    // The heard site stays first; one only turned down is not listed for that.
    v.Set(L"d.example", 50); b.SetAudible(true, now); r = rows(); CHECK(r.size() == 2 && r[0].site == L"b.example" && r[1].site == L"a.example");
    b.SiteChanged(L"a.example", now); r = rows(); CHECK(r.size() == 1 && r[0].tabs == 2);   // two tabs, one row
    v.Set(L"a.example", v.Unmuted(L"a.example")); a.SetAudible(false, now); b = {}; CHECK(!v.Muted(L"a.example") && rows().empty());
    CHECK(!v.Muted(L"")); std::printf("%d failed\n", failures); return failures != 0;
}
