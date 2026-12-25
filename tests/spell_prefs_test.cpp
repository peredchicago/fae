// g++ -std=c++17 -static -municode tests/spell_prefs_test.cpp -o build/spell_prefs_test.exe
#include "../src/spell-prefs.h"
#include <cstdio>
int wmain() {
    const char* cases[][2] = {
        {"", R"({"spellcheck":{"dictionaries":["fr","en-US"]}})"},
        {"{}", R"({"spellcheck":{"dictionaries":["fr","en-US"]}})"},
        {R"({"a":{"spellcheck":1},"b":"\"{"})", R"({"spellcheck":{"dictionaries":["fr","en-US"]},"a":{"spellcheck":1},"b":"\"{"})"},
        {R"({"a":1,"spellcheck":{"dictionaries":["fr"],"dictionary":""},"z":[1]})", R"({"a":1,"spellcheck":{"dictionaries":["fr","en-US"],"dictionary":""},"z":[1]})"},
        {R"({"spellcheck":{"dictionary":""}})", R"({"spellcheck":{"dictionaries":["fr","en-US"],"dictionary":""}})"},
        {R"({"cut":{"a":)", R"({"cut":{"a":)"}, {"[1]", "[1]"}};
    int bad = 0;
    for (auto& c : cases) { const auto got = SpellPrefs::WithLanguages(c[0]); if (got != c[1] || SpellPrefs::WithLanguages(got) != got) { ++bad; std::printf("FAIL %s\n got %s\n", c[0], got.c_str()); } }
    std::printf("spell prefs: %d failed\n", bad); return bad != 0;
}
