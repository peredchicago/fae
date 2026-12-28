// The strong password under a sign-up's field: what the page's world may report, what is called back, the list's rows
// (src/form-memory.h, src/field-list.h). The pages themselves are tried in the real browser.
#include "../src/form-memory.h"
#include "../src/field-list.h"
#include <cstdio>

static int failures = 0;
static void Check(bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++failures; }
static std::wstring Event(const std::wstring& payload) { return L"{\"name\":\"browserForms\",\"payload\":" + Vault::JsonString(payload) + L",\"executionContextId\":7}"; }

int main() {
    using namespace Forms;
    const std::wstring geo = L",\"x\":\"10\",\"y\":\"10\",\"w\":\"200\",\"h\":\"30\",\"d\":\"1\",\"vw\":\"800\",\"vh\":\"600\"}";
    const std::wstring head = L"{\"k\":\"type\",\"o\":\"https://compte.exemple.test\",\"s\":\"3\",\"by\":\"focus\",\"pw\":\"1\",\"f\":\"new\"";
    Report r; long long context = 0;
    Check(ParseReport(Event(head + L",\"v\":\"\",\"mn\":\"8\",\"mx\":\"16\",\"sh\":\"1\",\"g\":\"1\"" + geo), r, context) && context == 7 && r.field == L"new" && r.password && r.focus && r.guess && r.minLength == 8 && r.maxLength == 16 && r.shape == 1, "report: a sign-up's field and the page's limits");
    Check(!ParseReport(Event(head + L",\"v\":\"secret\",\"mn\":\"0\",\"mx\":\"0\",\"sh\":\"0\",\"g\":\"0\"" + geo), r, context), "report: a password field never sends its value");
    Check(!ParseReport(Event(head + L",\"v\":\"\",\"mn\":\"0\",\"mx\":\"0\",\"sh\":\"9\",\"g\":\"0\"" + geo), r, context) && !ParseReport(Event(head + L",\"v\":\"\"" + geo), r, context), "report: an unknown shape or missing limits are refused");
    std::wstring user;
    Check(ParseReadyAnswer(0, L"{\"result\":{\"type\":\"string\",\"value\":\"ok:camille@exemple.test\"}}", user) && user == L"camille@exemple.test", "ready: the form's username");
    Check(ParseReadyAnswer(0, L"{\"result\":{\"type\":\"string\",\"value\":\"ok:\"}}", user) && user.empty(), "ready: a form without one");
    Check(!ParseReadyAnswer(0, L"{\"result\":{\"type\":\"string\",\"value\":\"stale\"}}", user) && !ParseReadyAnswer(-1, L"{}", user) && !ParseReadyAnswer(0, L"{\"result\":{\"type\":\"string\",\"value\":\"ok:x\"},\"exceptionDetails\":{}}", user), "ready: another field, a failure or an exception: nothing typed");
    Check(InsertTextParams(L"a\"b") == L"{\"text\":\"a\\\"b\"}", "typing: escaped");
    using namespace NativeChrome::FieldList;
    Content c; c.generated = L"aB3dEf-gH7jKm-nP4rSt"; c.footer = L"Gérer";
    const auto items = Items(c);
    Check(c.Count() == 2 && items.size() == 3 && items[0].kind == Item::Kind::Generated && items[0].row == 0 && items[2].row == 1, "list: the offer, then the footer");
    Check(RowSpoken(c, 0).find(c.generated) == std::wstring::npos && !RowSpoken(c, 0).empty() && !RowSpoken(c, 1).empty() && RowSpoken(c, 2).empty() && ArrivalSpoken(c).find(c.generated) == std::wstring::npos, "list: said, but never the password itself");
    Content old; old.accounts = {L"camille"}; old.footer = L"Gérer"; Check(old.Count() == 2 && Items(old)[0].kind == Item::Kind::Account, "list: the accounts as before");
    std::printf("%d failed\n", failures); return failures ? 1 : 0;
}
