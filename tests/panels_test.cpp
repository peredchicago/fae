// What the new panels decide, without a window. Build like the other tests; no argument.
#include <cstdio>
#include "../src/origin-prompt.h"
#include "../src/translate.h"
#include "../src/find-bar.h"

static int checks = 0, bad = 0;
#define OK(c) do { ++checks; if (!(c)) { ++bad; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main() {
    namespace OP = NativeChrome::OriginPrompt; namespace FB = NativeChrome::FindBar; I18n::SetForProcess(I18n::Locale::Fr);
    {   // a site's question: refuse and always are kept, once is not; closing it refuses this time only
        OP::Spec s; s.kind = OP::Kind::Permission; s.origin = L"carte.example"; s.permissions = {OP::Permission::Geolocation};
        const auto answer = [&](int button) { NativeChrome::Modal::Result r; r.button = button; return OP::Map(s, r); };
        const auto m = OP::Build(s, true); OK(m.title == L"Donner votre position à carte.example ?" && m.buttons.size() == 3 && m.width == 392);
        OK(answer(OP::Id::Cancel).action == OP::Action::Block && answer(OP::Id::Cancel).remember);
        OK(answer(OP::Id::Accept).action == OP::Action::Allow && !answer(OP::Id::Accept).remember);
        OK(answer(OP::Id::Always).action == OP::Action::Allow && answer(OP::Id::Always).remember);
        OK(answer(-1).action == OP::Action::Dismiss && !answer(-1).remember);
        s.permissions = {OP::Permission::Notifications}; OK(OP::Build(s, true).buttons.size() == 2 && answer(OP::Id::Accept).remember);
    }
    OK(OP::SiteOf(L"https://compte.example") == L"compte.example" && OP::SiteOf(L"http://compte.example") == L"http://compte.example");   // an address that is not secure keeps saying so
    {   // a page already in the person's language is left alone, a few foreign words notwithstanding
        const auto read = [](const char* json, size_t n) { return Translate::ReadAnswer(json, n, "fr"); };
        OK(!read(R"([["La Seine est un fleuve français long de 774 kilomètres","fr"],["Seine","en"]])", 2).foreign);
        OK(read(R"([["La Seine est un fleuve français","en"],["Seine","fr"]])", 2).foreign);
        OK(read(R"([["Une moitié du texte","en"],["L'autre moitié d'ici","fr"]])", 2).foreign);
        OK(!read(R"([["un","fr"]])", 2).ok);
    }
    OK(FB::CounterText(1, 412, FB::State::Found) == L"1 sur 412");
    std::printf("panels: %d checks, %d failures\n", checks, bad); return bad ? 1 : 0;
}
