// The look built from a Chrome theme and fae-theme.json (src/chrome-theme.h).
// Build: tools/w64devkit/bin/g++.exe -std=c++17 -O1 -Wall -Wextra -Wno-misleading-indentation -Isrc
//   tests/chrome_theme_test.cpp src/agent-runtime.cpp src/acp-client.cpp -o build/tests/chrome_theme_test.exe
//   -lwinhttp -lbcrypt -luserenv -lshell32 -lole32 -ladvapi32
#include "chrome-theme.h"
#include <cstdio>
#include <fstream>

namespace {
int failures = 0, checks = 0;
void Check(bool ok, const char* what) { ++checks; if (!ok) { ++failures; std::printf("FAIL %s\n", what); } }
bool Near(float a, float b) { return std::fabs(a - b) < 2.f / 255; }
unsigned long At(const std::vector<NativeChrome::Design::Palette::Anchor>& r, int level) { for (const auto& a : r) if (a.level == level) return a.rgb; return 0xFFFFFFFF; }
void Write(const std::wstring& path, const std::string& text) { std::ofstream(std::filesystem::path(path), std::ios::binary) << text; }
std::optional<ChromeTheme::Rgb> NoAverage(const std::wstring&) { return std::nullopt; }
}

int main() {
    namespace CT = ChromeTheme;
    // ---- fae-theme.json -----------------------------------------------------------------------------------------
    {
        CT::User u; std::string error;
        Check(CT::ReadUser("// comment\n{ \"colors\": { \"frame\": \"#102030\", /* x */ \"accent\": [1, 2, 3], }, \"font\": { \"family\": \"Georgia\", \"scale\": 1.2 }, \"radius\": { \"control\": 4 }, }", u, error), "a commented file with trailing commas is read");
        Check(u.colors.count("frame") && Near(u.colors["frame"].r, 0x10 / 255.f), "frame colour from #RRGGBB");
        Check(u.colors.count("accent") && Near(u.colors["accent"].b, 3 / 255.f), "accent from [r,g,b]");
        Check(u.fontFamily == L"Georgia" && Near(u.fontScale, 1.2f), "font family and scale");
        Check(u.radius.count("control") && u.radius["control"] == 4, "control radius");
        CT::User bad; std::string why;
        using Names = std::vector<std::string>;
        Check(CT::ReadUser("{ \"colours\": {}, \"colors\": { \"glow\": \"#112233\", \"frame\": \"#102030\" }, \"radius\": { \"tab\": 3, \"field\": 5 }, \"size\": { \"tab\": 32, \"pinned\": 40 }, \"font\": { \"weight\": 4 }, \"images\": { \"tab\": \"x\" } }", bad, why)
            && bad.unknown == Names{"colors.glow", "font.weight", "radius.tab", "size.tab", "images.tab", "colours"} && bad.wrong.empty(), "unknown keys, at the root and in every section, are named and left out");
        Check(bad.colors.size() == 1 && bad.colors.count("frame") && bad.radius.size() == 1 && bad.radius["field"] == 5 && bad.pinned == 40, "the keys around an unknown one apply");
        Check(CT::ReadUser("{ \"colors\": { \"frame\": \"blue\", \"accent\": \"#010203\" }, \"radius\": { \"panel\": 99, \"field\": \"x\", \"control\": 2 }, \"font\": { \"scale\": 9, \"family\": 3 }, \"size\": [], \"images\": { \"frame\": 1 } }", bad, why)
            && bad.wrong == Names{"colors.frame", "font.scale", "font.family", "radius.panel", "radius.field", "size", "images.frame"} && bad.unknown.empty(), "values that are not usable are named and left out");
        Check(bad.colors.size() == 1 && bad.colors.count("accent") && bad.radius.size() == 1 && bad.radius["control"] == 2 && bad.fontScale == 0 && bad.pinned == 0, "the keys around a wrong value apply");
        Check(!CT::ReadUser("{ \"colors\": ", bad, why) && !why.empty() && !CT::ReadUser("[]", bad, why), "a text that is no JSON object is an error");
        Check(CT::ReadUser("{ \"a\\nb\": 1 }", bad, why) && bad.unknown == Names{"a b"}, "a key goes in the log on one line");
        CT::User pic; Check(CT::ReadUser("{ \"images\": { \"frame\": \"bar.png\" } }", pic, why, L"C:\\d") && pic.frameImage == L"C:\\d\\bar.png", "a relative picture is beside the file");
        Check(CT::ReadUser("{ \"images\": { \"frame\": \"D:/p/bar.png\" } }", pic, why, L"C:\\d") && pic.frameImage == L"D:/p/bar.png", "a full path stays");
        CT::User z; Check(CT::ReadUser("{ \"size\": { \"pinned\": 32 } }", z, why) && z.pinned == 32, "size.pinned is read");
        Check(CT::ReadUser("{ \"size\": { \"pinned\": 4 } }", z, why) && z.pinned == 28, "size.pinned is clamped up");
        Check(CT::ReadUser("{ \"size\": { \"pinned\": 900 } }", z, why) && z.pinned == 64, "size.pinned is clamped down");
        CT::User nap; Check(CT::ReadUser("{ \"sleeping\": \"struck\" }", nap, why) && nap.sleeping == (SleepLook::Dimmed | SleepLook::Struck) && CT::User{}.sleeping == -1, "sleeping is read");
        Check(CT::Build(nullptr, &nap, [](const std::wstring&) { return std::optional<CT::Rgb>(); }).sleeping == nap.sleeping, "sleeping reaches the look");
        auto sleep = [&](const char* json) { CT::User s; return CT::ReadUser(std::string("{ \"sleeping\": ") + json + " }", s, why) && s.wrong.empty() == (s.sleeping >= 0) ? s.sleeping : -2; };
        Check(sleep("\"dimmed\"") == SleepLook::Dimmed && sleep("\"greyed\"") == SleepLook::Greyed && sleep("\"normal\"") == SleepLook::Normal, "one name, as before");
        Check(sleep("[\"greyed\", \"struck\"]") == (SleepLook::Greyed | SleepLook::Struck) && sleep("[\"struck\"]") == SleepLook::Struck && sleep("[\"normal\"]") == SleepLook::Normal, "a list adds up");
        Check(sleep("\"blue\"") == -1 && sleep("[]") == -1 && sleep("[\"greyed\", \"blue\"]") == -1 && sleep("[\"normal\", \"struck\"]") == -1 && sleep("3") == -1, "a sleeping look that is none: the setting's");
        CT::User neon; Check(CT::ReadUser("{ \"colors\": { \"neon\": \"#F05A8C\", \"success\": \"#8FE3B0\", \"danger\": \"#FF0011\", \"line\": \"#2C3040\" } }", neon, why), "the state inks and the line are known keys");
        const auto lit = CT::Build(nullptr, &neon, [](const std::wstring&) { return std::optional<CT::Rgb>(); });
        Check(lit.live.neon == 0xF05A8C && lit.live.success == 0x8FE3B0 && lit.live.danger == 0xFF0011 && lit.live.warning == -1, "state inks reach the look; an absent one stays off");
        CT::User empty; Check(CT::ReadUser("{ \"colors\": { \"_note\": \"x\" } }", empty, why), "« _ » keys are notes");
    }
    // ---- HSL shift (Chrome's semantics) -------------------------------------------------------------------------
    {
        const double keep[3] = {-1, -1, -1}; const CT::Rgb c{.2f, .4f, .6f}; const auto same = CT::HslShift(c, keep);
        Check(Near(same.r, c.r) && Near(same.g, c.g) && Near(same.b, c.b), "-1 everywhere leaves the colour");
        const double black[3] = {-1, -1, 0}; const auto k = CT::HslShift(c, black);
        Check(Near(k.r, 0) && Near(k.g, 0) && Near(k.b, 0), "lightness 0 is black");
        const double white[3] = {-1, -1, 1}; const auto w = CT::HslShift(c, white);
        Check(Near(w.r, 1) && Near(w.g, 1) && Near(w.b, 1), "lightness 1 is white");
    }
    // ---- A Chrome theme laid on the ramp ------------------------------------------------------------------------
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
    const std::wstring folder = std::wstring(tmp) + L"fae-chrome-theme-test"; std::error_code ec; std::filesystem::remove_all(folder, ec);
    std::filesystem::create_directories(std::filesystem::path(folder + L"\\images"));
    Write(folder + L"\\images\\theme_frame.png", "not really a png");
    Write(folder + L"\\manifest.json", "{ \"manifest_version\": 3, \"name\": \"Test\", \"version\": \"1\", \"theme\": { "
        "\"images\": { \"theme_frame\": \"images/theme_frame.png\", \"theme_toolbar\": \"../outside.png\" }, "
        "\"colors\": { \"frame\": [255, 255, 255], \"toolbar\": [239, 239, 239], \"tab_text\": [59, 59, 59], \"tab_background_text\": [255, 255, 255] } } }");
    ExtensionPackage::Manifest m; std::string error;
    Check(ExtensionPackage::ReadManifest(folder, m, error) && m.theme, "the theme's manifest is read");
    CT::Theme t; Check(CT::ReadTheme(folder, m, "fr", t), "the theme is read");
    Check(!t.frameImage.empty() && t.toolbarImage.empty(), "theme_frame found; a path out of the folder is refused");
    {
        const auto look = CT::Build(&t, nullptr, NoAverage);
        Check(look.frameImage == t.frameImage && look.themeName == L"Test", "the theme's picture and name");
        Check(At(look.live.ramp, 23) == 0xFFFFFF && At(look.live.ramp, 29) == 0xEFEFEF, "frame -> canvas level, toolbar -> plate level");
        Check(At(look.live.ramp, 255) == 0x3B3B3B, "white tabs: the dark tab_text is the one that reads on both");
    }
    {   // a see-through address field shows the toolbar
        auto glass = t; glass.toolbar = CT::Rgb{0, 0, 0}; glass.omniboxBackground = CT::Rgb{1, 1, 1}; glass.omniboxAlpha = .2f;
        Check(At(CT::Build(&glass, nullptr, NoAverage).live.ramp, 33) == 0x333333, "omnibox_background's alpha is over the toolbar");
    }
    {
        CT::User u; Check(CT::ReadUser("{ \"colors\": { \"frame\": \"#10202A\" }, \"radius\": { \"field\": 16 } }", u, error), "an override file");
        const auto look = CT::Build(&t, &u, NoAverage);
        Check(look.frameImage.empty(), "the file's frame colour replaces the theme's picture");
        Check(At(look.live.ramp, 23) == 0x10202A, "the file's frame wins over the theme's");
        Check(look.radius[1] == 16 && look.radius[0] == 10, "a radius from the file, the others kept");
    }
    {
        CT::User u; Check(CT::ReadUser("{ \"colors\": { \"accent\": \"#7FE0C0\" } }", u, error), "an accent-only file");
        const auto look = CT::Build(nullptr, &u, NoAverage);
        Check(look.live.ramp.empty() && look.live.peach == 0x7FE0C0, "only the accent: Nuit violette's ramp, the file's accent");
    }
    {
        const auto look = CT::Build(nullptr, nullptr, NoAverage);
        Check(look.live.ramp.empty() && look.frameImage.empty() && look.live.peach < 0, "nothing: Nuit violette as it is");
    }
    {   // every radius name follows the theme's four; a number never rounds more than a sharpened theme
        namespace R = NativeChrome::Design::Radius;
        Check(R::Cap(8) == 8 && R::Cap(16, 40, 32) == 16 && R::button == 10, "Nuit violette: nothing capped");
        R::control = R::field = R::panel = R::popup = 0;
        Check(R::button == 0 && R::r8 == 0 && R::tab == 0 && R::page == 0 && R::r12 == 0 && R::surface == 0, "all at 0: every name is square");
        Check(R::Cap(8) == 0 && R::Cap(8, 40, 24) == 0 && R::Cap(5, 10, 10) == 5, "a written radius is square, a circle stays a circle");
        R::control = 10; R::field = 14; R::panel = R::popup = 12;
    }
    std::filesystem::remove_all(folder, ec);
    std::printf(failures ? "%d of %d checks failed\n" : "all passed (%d checks)\n", failures ? failures : checks, checks);
    return failures ? 1 : 0;
}
