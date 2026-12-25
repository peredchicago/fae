// Passwords import from a .csv (src/password-csv.h): the Chrome / Brave export format (header names, any column
// order, quotes, commas and line breaks in fields, UTF-8 BOM), https only, duplicates skipped. Fictitious accounts only.
#include "../src/password-csv.h"
#include <cstdio>

static int failures = 0;
static void Check(bool ok, const char* what) { if (!ok) { ++failures; std::printf("FAIL: %s\n", what); } }

int main() {
    using namespace PasswordCsv;
    std::vector<Row> rows;
    // Chrome / Brave: name,url,username,password,note, CRLF, a BOM, quoted fields with a comma, a quote and a line break.
    const std::string chrome = "\xEF\xBB\xBFname,url,username,password,note\r\n"
                               "exemple.test,https://compte.exemple.test/login,camille@exemple.test,\"Fictif,\"\"2026\"\"\",\r\n"
                               "autre.test,https://autre.exemple.test/,dominique,\"ligne1\nligne2\",\"une note, avec virgule\"\r\n";
    Check(Parse(chrome, rows) && rows.size() == 2, "chrome: two records");
    if (rows.size() == 2) {
        Check(rows[0].url == L"https://compte.exemple.test/login" && rows[0].user == L"camille@exemple.test" && rows[0].password == L"Fictif,\"2026\"", "chrome: comma and doubled quote inside a quoted field");
        Check(rows[1].user == L"dominique" && rows[1].password == L"ligne1\nligne2", "chrome: line break inside a quoted field");
    }
    // Columns in another order, LF only, no trailing line break, UTF-8 text, a blank line.
    Check(Parse("password,username,url\nmotdepasse-é,léa,https://exemple.test\n\npw2,,https://exemple.test:8443/a", rows) && rows.size() == 2, "any column order, LF, blank line, last record without a line break");
    if (rows.size() == 2) {
        Check(rows[0].url == L"https://exemple.test" && rows[0].user == L"léa" && rows[0].password == L"motdepasse-é", "columns found by name; UTF-8 decoded");
        Check(rows[1].user.empty() && rows[1].password == L"pw2", "an empty username is kept as empty");
    }
    Check(Parse(" URL , Username , Password \nhttps://x.test,a,b\n", rows) && rows.size() == 1, "header names: case and spaces ignored");
    // Not a password file.
    Check(!Parse("name,site\nx,y\n", rows) && rows.empty(), "no url/password columns: refused");
    Check(!Parse("", rows) && rows.empty(), "empty file: refused");
    Check(!Parse("url,password\nhttps://x.test,\"open quote\n", rows) && rows.empty(), "unterminated quote: refused, nothing kept");
    Check(Parse("url,password\n", rows) && rows.empty(), "header only: a valid file with no record");

    // Merge into the vault: https only, duplicates (vault and file) skipped, the vault's existing secret untouched.
    Vault::Store store;
    Check(store.Save(L"https://deja.exemple.test", L"camille", L"Ancien-fictif", 1) == Vault::Store::Saved::Added, "setup: one account already saved");
    Check(Parse("name,url,username,password,note\n"
                "a,https://deja.exemple.test/login,camille,Nouveau-fictif,\n"       // already in the vault: skipped
                "b,http://clair.exemple.test/,x,Fictif-1,\n"                         // http: skipped
                "c,android://abc@com.exemple/,y,Fictif-2,\n"                         // not a web origin: skipped
                "d,https://neuf.exemple.test/a,y,Fictif-3,\n"                        // imported
                "e,https://NEUF.exemple.test:443/b,y,Fictif-4,\n"                    // same origin + same user as d: skipped
                "f,https://neuf.exemple.test/,z,Fictif-5,\n"                         // same origin, other user: imported
                "g,https://vide.exemple.test/,w,,\n", rows) && rows.size() == 7,     // no password: skipped
          "merge: file parsed");
    const Counts c = Import(store, rows, 2);
    Check(c.imported == 2 && c.skipped == 5, "merge: 2 imported, 5 skipped");
    Check(rows.empty(), "merge: the rows are cleared");
    Check(store.Entries().size() == 3, "merge: the vault holds the old account and the two new ones");
    std::wstring secret;
    for (const auto& e : store.Entries()) if (e.origin == L"https://deja.exemple.test") Check(store.Reveal(e.id, e.origin, secret) && secret == L"Ancien-fictif", "merge: an existing account keeps its password");
    bool d = false; for (const auto& e : store.Entries()) if (e.origin == L"https://neuf.exemple.test" && e.user == L"y") d = store.Reveal(e.id, e.origin, secret) && secret == L"Fictif-3";
    Check(d, "merge: the first of two duplicates in the file is the one imported, bound to its canonical origin");
    Wipe(secret);

    if (failures) { std::printf("%d check(s) failed\n", failures); return 1; }
    std::printf("password csv: all checks passed\n");
    return 0;
}
