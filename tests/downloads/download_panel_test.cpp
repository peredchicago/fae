// Download history: model checks, short reasons' room, toolbar icon.
// Usage: download_panel_test.exe <repo root> <output folder>
#ifndef UNICODE
#define UNICODE
#endif
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <sstream>
#include "../../src/download-panel.h"

using namespace NativeChrome;
using namespace NativeChrome::Downloads;
static int failures = 0;
static void Expect(bool ok, const char* what) { if (!ok) { std::fprintf(stderr, "FAIL %s\n", what); ++failures; } }

// Engine state → row (the bug: a download the engine holds after its last byte stayed « 100 % » forever).
static void HeldChecks() {
    using namespace Engine;
    Expect(MapEngineState(Completed, 0, false) == State::Completed && MapEngineState(InProgress, 0, false) == State::InProgress && MapEngineState(InProgress, 0, true) == State::Paused, "engine states: completed, in progress, paused by the user");
    Expect(MapEngineState(Interrupted, ReasonUserPaused, false) == State::Paused && MapEngineState(Interrupted, ReasonUserCanceled, false) == State::Cancelled, "engine interrupts: paused, cancelled");
    Expect(MapEngineState(Interrupted, 10, false) == State::Failed && MapEngineState(Interrupted, 1, false) == State::Failed, "engine interrupts: anything else fails (blocked reasons keep the B07 path)");
    const std::int64_t mb = 57430695;
    // The card only on a real hold (the false « À confirmer » for every download on a slow machine was the bug).
    // H(full since, marked since, insecure, markable): every byte in, in progress, not paused.
    auto H = [&](std::int64_t full, std::int64_t marked, bool insecure, bool markable) { return HeldReason(InProgress, mb, mb, false, full, marked, insecure, markable); };
    Expect(H(-1, -1, false, true) == HeldBy::None && H(MarkedFallbackMs - 1, -1, false, true) == HeldBy::None, "no zone mark yet, the engine's pass still runs: no card, however long below the fallback (measured: a slow reputation completes by itself at 16 s)");
    Expect(H(2500, MarkGraceMs - 1, false, true) == HeldBy::None && H(2500, MarkGraceMs, false, true) == HeldBy::Mark && H(240000, 200000, false, true) == HeldBy::Mark, "the zone mark there (its pass over) and still in progress past the grace: a real hold (measured: a finished download completes within 15 ms of its mark)");
    Expect(H(HoldGraceMs - 1, -1, true, true) == HeldBy::None && H(HoldGraceMs, -1, true, true) == HeldBy::Insecure, "an insecure source in progress past the grace: a real hold at once (measured: never a mark)");
    Expect(H(UnmarkedFallbackMs - 1, -1, false, false) == HeldBy::None && H(UnmarkedFallbackMs, -1, false, false) == HeldBy::Fallback, "no mark can ever come (no streams, policy): the card after the fallback");
    Expect(H(MarkedFallbackMs, -1, false, true) == HeldBy::Fallback && UnmarkedFallbackMs > 16000 && MarkedFallbackMs > UnmarkedFallbackMs, "a mark could come but never did: the card after the long fallback (never a row stuck at 100 %); both past the 16 s reputation timeout");
    Expect(HeldReason(Completed, mb, mb, false, 240000, 200000, true, true) == HeldBy::None && HeldReason(Interrupted, mb, mb, false, 240000, 200000, true, true) == HeldBy::None, "a completed or interrupted download is never held");
    Expect(HeldReason(InProgress, mb - 1, mb, false, 240000, 200000, true, true) == HeldBy::None && HeldReason(InProgress, 5, 0, false, 240000, 200000, true, true) == HeldBy::None && HeldReason(InProgress, mb, mb, true, 240000, 200000, true, true) == HeldBy::None, "missing bytes, unknown size or a user pause: never held");
    Expect(HeldForDecision(InProgress, mb, mb, false, 2500, 1500, false, true) && !HeldForDecision(InProgress, mb, mb, false, 2500, -1, false, true), "HeldForDecision is HeldReason != None");
    Item held; held.state = State::InProgress; held.held = true;
    Expect(ActionsFor(held).first == Action::Discard && ActionsFor(held).second == Action::Keep, "held actions: Supprimer, Conserver");
    // The Designer's states (2026-11-26): each hold kind has its sentence; checking: « Vérification… », Cancel without Pause.
    Expect(HeldBodyId(HeldBy::Mark) == I18n::Id::downloads_held_body && HeldBodyId(HeldBy::None) == I18n::Id::downloads_held_body, "SmartScreen's hold (the zone mark) keeps its sentence");
    {   // QA 16/12 Téléchargements 15: the sentence names the button (« Conserver » / « Keep »).
        const auto language = I18n::Current();
        I18n::SetForProcess(I18n::Locale::Fr); const std::wstring fr = TR(downloads_held_body);
        I18n::SetForProcess(I18n::Locale::En); const std::wstring en = TR(downloads_held_body);
        I18n::SetForProcess(language);
        Expect(fr.find(L"Conservez-le seulement si vous faites confiance au site.") != std::wstring::npos && fr.find(L"Gardez") == std::wstring::npos && en.find(L"Keep it only if you trust the site.") != std::wstring::npos, "held card: « Conservez-le » / « Keep it », as its « Conserver » / « Keep » button");
    }
    Expect(HeldBodyId(HeldBy::Insecure) == I18n::Id::downloads_held_body_insecure && HeldBodyId(HeldBy::Fallback) == I18n::Id::downloads_held_body_unchecked, "an insecure hold and the fallback hold have their own sentences");
    Item insecure = held; insecure.heldBy = HeldBy::Insecure; insecure.total = insecure.received = 2048; Item unchecked = insecure; unchecked.heldBy = HeldBy::Fallback;
    Item checking; checking.state = State::InProgress; checking.checking = true; checking.received = checking.total = 2048;
    Expect(ActionsFor(checking).first == Action::None && ActionsFor(checking).second == Action::Cancel, "checking: no Pause, Cancel kept in its place");
    Item both = checking; both.held = true;
    Expect(ActionsFor(both).first == Action::Discard && ActionsFor(both).second == Action::Keep, "a held row is never shown as checking");
    Item receiving; receiving.state = State::InProgress; receiving.received = 1024; receiving.total = 2048;
    Expect(ActionsFor(receiving).first == Action::Pause && ActionsFor(receiving).second == Action::Cancel, "receiving bytes: unchanged (Pause, Cancel, the bytes)");
    Expect(std::wcscmp(IconFor(Action::Discard), L"trash") == 0 && std::wcscmp(IconFor(Action::Keep), L"check") == 0, "held actions' drawer glyphs");
}

// A file removed while the engine checks or holds it (measured with EICAR: the antivirus removes it, the engine keeps the
// download « in progress, every byte in » with no file): « Retiré pendant l’analyse », the Designer's row.
static void RemovedChecks() {
    Expect(RemovedConfirmMs == 500, "removed: confirmed by two looks 500 ms apart");
    Expect(!RemovedDuringCheck(false, true, 60000, false), "removed: never when the file was not seen at its path first (not written yet)");
    Expect(!RemovedDuringCheck(true, true, -1, false) && !RemovedDuringCheck(true, true, RemovedConfirmMs - 1, false) && RemovedDuringCheck(true, true, RemovedConfirmMs, false), "removed: gone at two looks 500 ms apart (a rename or a slow disk is not a removal)");
    Expect(!RemovedDuringCheck(true, false, 5000, false), "removed: not when the file is back at its path");
    Expect(!RemovedDuringCheck(true, true, 5000, true), "removed: never on a download we keep ourselves (« Conserver » moves names)");
    Expect(Engine::Verdict(Engine::ReasonFileMalicious) && Engine::Verdict(Engine::ReasonFileSecurityCheckFailed) && Engine::Verdict(Engine::ReasonFileBlockedByPolicy) && !Engine::Verdict(Engine::ReasonUserCanceled) && !Engine::Verdict(0),
           "removed: the engine's own verdicts (dangerous, scan failed, policy) win; our own cancel is not one");
    Item row; row.id = 7; row.path = L"C:\\Users\\a\\Downloads\\setup.exe"; row.state = State::Failed; row.canResume = false; row.total = row.received = 68;
    row.reason = ReasonCode(I18n::Id::download_removed_during_check);
    Expect(GeneratedReason(row.reason) && *GeneratedReason(row.reason) == I18n::Id::download_removed_during_check && RemovedDuringCheckRow(row), "removed: stored as a stable code in the history (« @download_removed_during_check »)");
    const auto actions = ActionsFor(row);
    Expect(actions.first == Action::None && actions.second == Action::Remove, "removed: only the remove cross (no Conserver, no Ouvrir, no Réessayer)");
    row.canResume = true;
    Expect(ActionsFor(row).first == Action::Retry, "(control: a resumable failure would offer Retry; the removed row is never resumable)");
    row.canResume = false;
    const auto language = I18n::Current();   // the checks after these keep the process language they found
    for (auto lang : {I18n::Locale::Fr, I18n::Locale::En}) {
        I18n::SetForProcess(lang);
        const std::wstring want = lang == I18n::Locale::En ? L"Removed during the scan" : L"Retiré pendant l’analyse";
        Expect(FailureText(row.reason) == want, lang == I18n::Locale::En ? "removed: the row and UI Automation read « Removed during the scan »" : "removed: the row and UI Automation read « Retiré pendant l’analyse »");
        Expect(FailureText(row.reason).find(TR(downloads_failed)) == std::wstring::npos && FailureText(row.reason).find(L"·") == std::wstring::npos, "removed: its own status line, no « Échec · » nor « Bloqué · » prefix");
        Expect(std::wcscmp(IconFor(Action::Remove), L"close") == 0 && std::wcscmp(TipFor(Action::Remove), TR(downloads_action_remove)) == 0, "removed: its cross is the existing Remove (the hover cross of the other finished rows)");
    }
    I18n::SetForProcess(language);
}
// « Conserver » (the bug: the kept file vanished. Measured on WebView2 158: after a cancel the engine removes its file by
// name when its own pass on the file ends, seconds late when that pass still ran, sometimes after the file was given back).
static void KeepChecks() {
    using namespace Keep;
    const int InP = Engine::InProgress, Int = Engine::Interrupted, Done = Engine::Completed;
    Expect(PathState(false, 2, false) == At::Gone && PathState(false, 3, false) == At::Gone, "keep: the engine's file is gone only when its name is not found");
    Expect(PathState(false, 5, false) == At::Pending && PathState(false, 32, false) == At::Pending && PathState(true, 0, false) == At::Pending, "keep: a name still listed that cannot be opened (removal pending) is not gone");
    Expect(PathState(true, 0, true) == At::Left, "keep: a file that opens at the path");
    // Before the cancel: the engine is let go only once its own pass on the file is over (its zone mark), or at the cap.
    Expect(BeforeCancel(InP, 0, false, 0) == Before::Wait && BeforeCancel(InP, 0, false, PassCapMs - 1) == Before::Wait, "keep: no cancel while the engine's own pass still runs (no zone mark yet)");
    Expect(BeforeCancel(InP, 0, true, 0) == Before::Cancel && BeforeCancel(InP, 0, false, PassCapMs) == Before::Cancel, "keep: the cancel once the zone mark is there, or at the cap");
    Expect(PassCapMs >= 10000, "keep: the cap is past the late removals measured (up to 9.3 s)");
    Expect(BeforeCancel(Done, 0, false, 10) == Before::Ended, "keep: the engine finished it by itself: an ordinary finished download");
    Expect(BeforeCancel(Int, 6, true, 10) == Before::Ended && BeforeCancel(Int, 8, false, 10) == Before::Ended && BeforeCancel(Int, 9, false, 10) == Before::Ended, "keep: the engine blocked it (malicious, policy, check failed): its verdict stands, nothing is kept");
    Expect(BeforeCancel(Int, Engine::ReasonUserCanceled, false, 10) == Before::LetGo && BeforeCancel(Int, Engine::ReasonUserShutdown, false, 10) == Before::LetGo, "keep: the engine let go without a verdict (closed tab, shutdown): the path is watched as after our cancel");
    // After the cancel: no short limit before the first removal, each removal undone, our name kept for the guard.
    Expect(Look(false, At::Left, 0, GuardMarkedMs) == Next::Wait && Look(false, At::Pending, 0, GuardMarkedMs) == Next::Wait, "keep: the engine's file still there: wait (no limit), our name holds the bytes");
    Expect(Look(false, At::Gone, 0, GuardMarkedMs) == Next::GiveBack && Look(true, At::Gone, 30000, GuardMarkedMs) == Next::GiveBack, "keep: every removal of the path is undone at once, the first and any later one");
    Expect(Look(true, At::Left, 0, GuardMarkedMs) == Next::Guard && Look(true, At::Left, GuardMarkedMs - 1, GuardMarkedMs) == Next::Guard && Look(true, At::Left, GuardMarkedMs, GuardMarkedMs) == Next::Settle, "keep: our name goes only after the guard since the last give-back");
    Expect(Look(true, At::Pending, GuardMarkedMs - 1, GuardMarkedMs) == Next::Guard, "keep: a pending removal during the guard is waited for");
    Expect(GuardMs(true) == GuardMarkedMs && GuardMs(false) == GuardForcedMs && GuardMarkedMs >= 60000 && GuardForcedMs > GuardMarkedMs, "keep: 60 s of guard, longer when the cap forced the cancel");
    Expect(LookAfterMs(1) == StepMs && LookAfterMs(600) == 1000, "keep: looked at every 100 ms, then once a second after a minute");
    Expect(EngineStub(0, 49667) && !EngineStub(0, 0) && !EngineStub(10, 49667) && !EngineStub(-1, 49667), "keep: only an empty file where our bytes are not empty is the engine's leftover (never a file with content)");
    Expect(AtExit(false, At::Gone, false) == Exit::NextStart && AtExit(false, At::Left, false) == Exit::NextStart && AtExit(false, At::Left, true) == Exit::NextStart, "keep at exit: the engine still up (another window of this profile) or crashed: our name stays for the next start, whatever the path");
    Expect(AtExit(true, At::Gone, false) == Exit::GiveBackThenSettle && AtExit(true, At::Left, true) == Exit::GiveBackThenSettle, "keep at exit: the engine ended cleanly, its file removed (or an empty file left): given back from our name, then settled");
    Expect(AtExit(true, At::Left, false) == Exit::Settle, "keep at exit: the engine ended cleanly, the file in place (its removal undone, or never possible): settled");
    Expect(AtExit(true, At::Pending, false) == Exit::NextStart, "keep at exit: a removal pending at the path: the next start's sweep");
    Expect(ExitWaitMs == 5000, "keep at exit: the engine's end waited for 5 s at most");
    Expect(InsecureSource(L"http://insecure.test:8080/a.exe") && InsecureSource(L"HTTP://Example.org/x") && InsecureSource(L"http://user@files.example/x.bin"), "keep: a plain http file from another host is an insecure-download hold");
    Expect(!InsecureSource(L"https://example.org/a.exe") && !InsecureSource(L"http://127.0.0.1:5000/a.exe") && !InsecureSource(L"http://localhost/a.exe") && !InsecureSource(L"http://[::1]:80/a") && !InsecureSource(L"blob:https://x/1") && !InsecureSource(L"http://"), "keep: https, this computer, other schemes: not insecure");
    Item held; held.state = State::InProgress; held.held = true;
    Expect(ActionsFor(held).first == Action::Discard && ActionsFor(held).second == Action::Keep, "held: « Supprimer », « Conserver »");
}

static void ModelChecks() {
    Expect(Bytes(52848230, 209715200) == L"50.4 of 200MB", "bytes in total's unit");
    Expect(Bytes(512, 2048) == L"0.5 of 2KB", "sub-unit received");
    Expect(Bytes(3 * 1024 * 1024, 0) == L"3MB", "unknown total");
    Expect(Bytes(1536LL * 1024 * 1024, 4LL * 1024 * 1024 * 1024) == L"1.5 of 4GB", "gigabytes");
    Expect(Remaining(14) == L"14 s" && Remaining(0) == L"1 s" && Remaining(723) == L"13 min" && Remaining(3723) == L"1h 03m", "remaining time");
    Expect(FileName(L"C:\\Users\\a\\Downloads\\orca-windows-setup.exe") == L"orca-windows-setup.exe", "file name");
    Expect(FolderLabel(L"C:\\Users\\a\\Downloads\\orca-windows-setup.exe") == L"In \u2026/Downloads", "folder label");
    Expect(FolderLabel(L"D:\\file.zip") == L"In D:", "drive root");
    Expect(ParseIsoTime(L"1970-01-01T00:00:14Z") == 14000, "iso epoch");
    Expect(ParseIsoTime(L"2024-05-01T12:00:00.250Z") == 1714564800250LL, "iso fraction");
    Expect(ParseIsoTime(L"2024-05-01T14:00:00+02:00") == 1714564800000LL, "iso offset");
    Expect(ParseIsoTime(L"") == 0 && ParseIsoTime(L"soon") == 0, "iso invalid");
    // History round trip: only finished rows, unicode intact, malformed lines skipped.
    std::vector<Item> items(4);
    items[0].state = State::InProgress; items[0].path = L"C:\\d\\partial.bin";
    items[1].state = State::Completed; items[1].path = L"C:\\d\\Caf\u00e9 \U0001F600.pdf"; items[1].total = 1234; items[1].uri = L"https://x.test/a";
    items[2].state = State::Failed; items[2].path = L"C:\\d\\b.zip"; items[2].received = 10; items[2].reason = L"Network error";
    items[3].state = State::Cancelled; items[3].path = L"C:\\d\\c.iso";
    std::stringstream io; WriteHistory(io, items);
    std::string text = io.str() + "Z\t1\tbad\turi\nC\tx\tC:\\bad\t\nC\t5\t\xff\xfe\t\n";
    std::istringstream in(text); int next = 7; auto read = ReadHistory(in, next);
    Expect(read.size() == 3, "history keeps finished rows only");
    Expect(read.size() == 3 && read[0].path == items[1].path && read[0].total == 1234 && read[0].uri == items[1].uri && read[0].id == 7, "history completed row");
    Expect(read.size() == 3 && read[1].state == State::Failed && read[1].reason == L"Network error" && read[2].state == State::Cancelled, "history states");
    Expect(next == 10, "history ids continue");
    std::istringstream bad("other 2\nC\t1\tC:\\x\t\n"); next = 1; Expect(ReadHistory(bad, next).empty(), "unknown version ignored");
    // Actions per state follow the design frame.
    Item item; item.state = State::InProgress; Expect(ActionsFor(item).first == Action::Pause && ActionsFor(item).second == Action::Cancel, "in-progress actions");
    item.state = State::Completed; Expect(ActionsFor(item).first == Action::ShowInFolder && ActionsFor(item).second == Action::Open, "completed actions");
    item.missing = true; Expect(ActionsFor(item).first == Action::None && ActionsFor(item).second == Action::Remove, "deleted file actions");
    // A row click opens only a finished download whose file is still there.
    {   Item r; r.state = State::Completed; const bool done = DownloadsUI::Openable(r); r.missing = true; const bool gone = DownloadsUI::Openable(r); r.missing = false;
        bool others = false; for (auto st : {State::InProgress, State::Paused, State::Failed, State::Cancelled}) { r.state = st; others = others || DownloadsUI::Openable(r); }
        Expect(done && !gone && !others, "row click opens only a finished download whose file is still there"); }
    // Reveal: staggered entrance, faster joint exit, continuous on interruption.
    RowReveal reveal; const auto t0 = Motion::Time{} + std::chrono::seconds(10);
    reveal.Set(true, t0, false);
    Expect(reveal.Layer(0, t0).opacity == 0 && reveal.Layer(0, t0).blur == Reveal::maxBlur && reveal.Layer(0, t0).offset == Reveal::maskTravel, "reveal starts hidden, blurred, offset");
    const auto mid = t0 + Motion::Milliseconds(60);
    Expect(reveal.Layer(0, mid).opacity > reveal.Layer(1, mid).opacity && reveal.Layer(1, mid).opacity > reveal.Layer(2, mid).opacity, "mask leads, actions follow");
    Expect(reveal.NextWake(mid).frames, "reveal requests frames");
    const auto settled = t0 + Reveal::enter + Reveal::stagger * 2;
    Expect(reveal.Layer(2, settled).opacity == 1 && reveal.Layer(2, settled).blur == 0 && reveal.Layer(2, settled).offset == 0, "reveal settles crisp");
    Expect(!reveal.NextWake(settled).delay, "settled reveal is idle");
    const auto before = reveal.Layer(1, mid).opacity; reveal.Set(false, mid, false);
    Expect(reveal.Layer(1, mid).opacity == before, "exit continues from current value");
    Expect(reveal.Layer(0, mid + Reveal::exit).opacity == 0 && reveal.Layer(2, mid + Reveal::exit).opacity == 0, "exit completes together");
    RowReveal reduced; reduced.Set(true, t0, true);
    Expect(reduced.Layer(2, t0 + Motion::Milliseconds(50)).offset == 0 && reduced.Layer(2, t0 + Motion::Milliseconds(50)).blur == 0, "reduced motion: fade only");
    // Geometry from the design frame.
    Expect(Panel::MaskSolid() == Panel::ActionBox(0, 0).left - Design::Space::sm && Panel::MaskStart() == Panel::MaskSolid() - 88, "mask spans the name before the actions");
    Expect(Panel::Close().left == 312 && Panel::Close().right == 336, "the drawer's × and the section carets share the right margin");
    // Periods: local calendar days (offset +1h here), unknown start = oldest.
    const std::int64_t day = 86400000LL, hour = 3600000LL, noon = 20000 * day + 11 * hour; // local 12:00
    Expect(PeriodOf(noon - 11 * hour, noon, hour) == Period::Today, "same local day");
    Expect(PeriodOf(noon - 13 * hour, noon, hour) == Period::Yesterday, "previous local day");
    Expect(PeriodOf(noon - 7 * day, noon, hour) == Period::LastWeek && PeriodOf(noon - 8 * day, noon, hour) == Period::LastMonth, "week boundary");
    Expect(PeriodOf(noon - 30 * day, noon, hour) == Period::LastMonth && PeriodOf(noon - 31 * day, noon, hour) == Period::LastYear && PeriodOf(noon - 40 * day, noon, hour) == Period::LastYear, "30-day boundary: 30 days ago in « 30 derniers jours », 31 in « Plus ancien »");
    Expect(PeriodOf(noon - 2 * day, noon, hour) == Period::LastWeek, "7-day section starts after yesterday");
    {   // The labels say the limits (QA 16/12 Téléchargements 15): no « Last year » over rows years old.
        const auto language = I18n::Current();
        I18n::SetForProcess(I18n::Locale::Fr);
        Expect(std::wstring(PeriodLabel(Period::LastWeek)) == L"7 derniers jours" && std::wstring(PeriodLabel(Period::LastMonth)) == L"30 derniers jours" && std::wstring(PeriodLabel(Period::LastYear)) == L"Plus ancien", "section labels (fr): 7 derniers jours, 30 derniers jours, Plus ancien");
        I18n::SetForProcess(I18n::Locale::En);
        Expect(std::wstring(PeriodLabel(Period::LastWeek)) == L"Last 7 days" && std::wstring(PeriodLabel(Period::LastMonth)) == L"Last 30 days" && std::wstring(PeriodLabel(Period::LastYear)) == L"Older", "section labels (en): Last 7 days, Last 30 days, Older");
        I18n::SetForProcess(language);
    }
    Expect(PeriodOf(0, noon, hour) == Period::LastYear, "unknown start");
    // History v2 keeps the start time; v1 files still load.
    std::vector<Item> dated(1); dated[0].state = State::Completed; dated[0].path = L"C:\\d\\a.zip"; dated[0].total = 9; dated[0].started = 1714564800000LL;
    std::stringstream v2; WriteHistory(v2, dated); int id2 = 1; auto back = ReadHistory(v2, id2);
    Expect(back.size() == 1 && back[0].started == 1714564800000LL && back[0].path == dated[0].path, "history v2 start time");
    std::istringstream v1("browser-downloads 1\r\nC\t9\tC:\\d\\old.zip\thttps://x.test\t\n"); int id1 = 1; auto old = ReadHistory(v1, id1);
    Expect(old.size() == 1 && old[0].started == 0 && old[0].path == L"C:\\d\\old.zip", "history v1 compatible");
    // Curves and layout.
    Expect(Curves::drawer.At(0) == 0 && Curves::drawer.At(1) == 1 && Curves::drawer.At(.25f) > .5f, "drawer curve starts fast");
    // Morph spring: from rest (first 120 Hz frame moves < 2%), monotonic, lands exactly.
    {
        const auto& m = DrawerMotion::morphSpring; const float frame = 1000.f / 120 / DrawerMotion::morph.count();
        bool monotonic = true; float last = 0; for (int i = 1; i <= 200; ++i) { const float v = m.At(i / 200.f); monotonic = monotonic && v >= last && v <= 1.0001f; last = v; }
        Expect(m.At(0) == 0 && m.At(frame) < .02f && monotonic && m.At(1) == 1 && std::abs(m.At(.999f) - 1) < .002f, "morph spring starts from rest and settles without overshoot");
        Expect(DrawerMotion::morph.count() >= 400 && DrawerMotion::morph.count() <= 520, "morph settle time");
    }
    Expect(std::abs(Curves::emphasized.At(.5f) - Motion::Eased(.5f, Motion::Curve::Icon)) < .002f, "bezier matches the existing icon curve");
    Expect(Panel::Height(4, true) == 322 && Panel::Height(9, true) == 322 && Panel::Height(0) == 132, "popover: the title, four rows, View all");
    HeldChecks();
    KeepChecks();
    RemovedChecks();
}

static void IconChecks() {
    using namespace NativeChrome::DownloadIcon;
    const auto t0 = Motion::Time{} + std::chrono::seconds(50);
    auto at = [&](double ms) { return t0 + std::chrono::duration_cast<Motion::Clock::duration>(std::chrono::duration<double, std::milli>(ms)); };
    const double frame = 1000.0 / Fps;
    Expect(RingFrames == 82 && ArrowFrames == 120, "icon frame layout matches the generator");
    Model m; Expect(m.At(t0).idle && !m.NextWake(t0).delay, "idle: static icon, no frames");
    m.Update(true, 0, false, t0, false);
    Expect(!m.At(t0).idle && m.At(t0).ring == 0 && m.At(t0).arrow == 0, "start leaves from the tray pose");
    Expect(m.At(at(7 * frame + 1)).ring == 7 && m.At(at(7 * frame + 1)).arrow == 7, "start morph plays in time");
    Expect(m.At(at(20 * frame)).ring == Morph, "waiting: grey ring, no fill");
    const int a1 = m.At(at(20 * frame)).arrow, a2 = m.At(at(40 * frame)).arrow;
    Expect(a1 > Morph && a2 > a1 && a2 < LoopEnd, "arrow loops on its own clock");
    m.Update(true, .5f, false, at(40 * frame), false);
    Expect(m.At(at(41 * frame)).ring == Morph + Steps / 2 && m.At(at(41 * frame)).arrow != m.At(at(55 * frame)).arrow, "fill follows progress while the arrow keeps moving");
    // Completion at frame 60: the loop restarts at 14 + 78 = 92 -> done waits for that boundary.
    m.Update(false, 1, true, at(60 * frame), false);
    Expect(m.At(at(61 * frame)).ripple >= 0 && m.At(at(61 * frame)).ring == FillEnd, "completed: full ring + ripple right away");
    // Success (user request): from the loop boundary (92) the arrow morphs into the check (24 frames),
    // holds 3 s with the ring full, morphs back, then the usual done (ring unrolls, arrow rises).
    Expect(m.At(at(91 * frame)).ring == FillEnd && m.At(at(91 * frame)).success < 0, "success waits for the loop boundary (arrow at rest)");
    Expect(m.At(at(92 * frame + 1)).success == 0 && m.At(at(92 * frame + 1)).ring == FillEnd, "morph starts from the arrow at rest, ring held full");
    Expect(m.At(at(98 * frame + 1)).success == 6 && m.At(at(104 * frame + 1)).success == 12 && m.At(at(110 * frame + 1)).success == 18, "arrow -> check morph plays in time (quarter, half, three quarters)");
    const double hold = 116 * frame;   // 92 + 24
    Expect(m.At(at(hold + 1)).success == SuccessMorph, "check reached after 400 ms");
    Expect(m.At(at(hold + 2999)).success == SuccessMorph && m.At(at(hold + 2999)).ring == FillEnd, "check holds for 3 s");
    Expect(m.NextWake(at(hold + 100)).delay && m.NextWake(at(hold + 100)).delay->count() > 2800, "holding: one wake at the end of the 3 s, no frames");
    Expect(m.At(at(hold + 3000 + 12 * frame + 1)).success == 12, "check -> arrow morph back after the hold");
    const double back = hold + 3000 + 24 * frame;
    Expect(m.At(at(back + 1)).success < 0 && m.At(at(back + 2 * frame)).ring > FillEnd && m.At(at(back + 2 * frame)).arrow > LoopEnd, "then the usual done (ring unrolls, arrow rises)");
    m.Settle(at(back + 30 * frame));
    Expect(m.At(at(back + 30 * frame)).idle && !m.Active() && !m.NextWake(at(back + 30 * frame)).delay, "back to the static icon, no stale success, no more frames");
    // Cancel: the start, reversed, without ripple.
    Model c; c.Update(true, .3f, false, t0, false); c.Update(false, .3f, false, at(30 * frame), false);
    Expect(c.At(at(31 * frame)).ripple < 0, "cancel: no ripple");
    { bool any = false; for (int f = 30; f < 140; ++f) any = any || c.At(at(f * frame)).success >= 0; Expect(!any, "cancel / failure: never the success check"); }
    Expect(c.At(at(93 * frame)).ring < Morph && c.At(at(93 * frame)).ring > 0, "cancel: ring rolls back into the tray");
    // A new download while leaving starts right after.
    // A new download during the success: the check morphs back from where it is (frame 8 at 100),
    // then progress resumes straight from the arrow at rest (no tray morph).
    Model q; q.Update(true, 0, false, t0, false); q.Update(false, 1, true, at(20 * frame), false);
    Expect(q.At(at(100 * frame + 1)).success == 8, "success morph under way");
    q.Update(true, .25f, false, at(100 * frame + 1), false);
    Expect(q.At(at(104 * frame + 2)).success == 4, "interrupted: the check morphs back from where it was");
    q.Settle(at(109 * frame + 2));
    Expect(q.Active() && !q.At(at(109 * frame + 2)).idle && q.At(at(109 * frame + 2)).success < 0 && q.At(at(109 * frame + 2)).ring == Morph + Steps / 4, "then progress for the new download");
    // Interrupted during the hold: back from the full check.
    Model h; h.Update(true, 0, false, t0, false); h.Update(false, 1, true, at(20 * frame), false);
    h.Update(true, 0, false, at(116 * frame + 1500), false);
    Expect(h.At(at(116 * frame + 1500 + 1)).success == SuccessMorph && h.At(at(116 * frame + 1500 + 12 * frame + 1)).success == 12, "new download during the hold: morph back from the check at once");
    // Reduced motion: the final check, static, for 3 s; then idle. A new download replaces it at once.
    Model rs; rs.Update(true, .5f, false, t0, true); rs.Update(false, 1, true, at(100), true);
    Expect(rs.At(at(101)).success == SuccessMorph && rs.At(at(3099)).success == SuccessMorph, "reduced motion: static check for 3 s (no morph frames)");
    rs.Settle(at(3101)); Expect(rs.At(at(3101)).idle && !rs.Active(), "reduced motion: idle after 3 s");
    Model ri; ri.Update(true, .5f, false, t0, true); ri.Update(false, 1, true, at(100), true); ri.Update(true, .1f, false, at(500), true);
    Expect(ri.At(at(501)).success < 0 && !ri.At(at(501)).idle, "reduced motion: a new download replaces the check at once");
    // Reduced motion: no morph, no loop, no ripple; progress still shown.
    Model r; r.Update(true, .5f, false, t0, true);
    Expect(r.At(t0).ring == Morph + Steps / 2 && r.At(at(500)).arrow == Morph && !r.NextWake(t0).delay, "reduced motion: static ring with progress");
    // The x4 ripple stays inside the repainted rectangle (16 DIP icon, button centre).
    {
        const float reachDip = Ripple::reach * 16 / 256, ringDip = (Ripple::radius * Ripple::grow + Ripple::stroke * Ripple::grow / 2) * 16 / 256;
        Expect(Ripple::grow == 4 && reachDip > ringDip && reachDip < 40, "ripple reach covers the x4 ring and its blur");
    }
    // Composition: grey ink like the other icons, fill opaque, the cut-out removes both.
    const uint32_t opaque = 0xFF949494u, none = 0, blue = 0xFF3E67FFu;
    std::vector<uint32_t> out;
    Compose(&opaque, &none, &none, &none, 1, out); Expect((out[0] >> 24) == 128 && (out[0] & 255) == 128, "track: white at 50%");
    Compose(&opaque, &blue, &none, &none, 1, out); Expect(out[0] == blue, "fill covers the track");
    const uint32_t cut = 0xFFFFFFFFu;
    Compose(&opaque, &blue, &cut, &none, 1, out); Expect(out[0] == 0, "cut-out is transparent");
    // Profile accent: the fill takes the window's ink from its own coverage; the
    // grey track/arrow and the cut-out are untouched; half coverage stays half (antialiasing kept).
    const float green[3] = {0x6F / 255.f, 0xD0 / 255.f, 0x87 / 255.f};
    Compose(&opaque, &blue, &none, &none, 1, out, green); Expect(out[0] == 0xFF6FD087u, "tinted fill: profile ink (#6FD087), opaque");
    const uint32_t halfBlue = 0x801F3480u;   // premultiplied #3E67FF at 50 %
    Compose(&none, &halfBlue, &none, &none, 1, out, green); Expect((out[0] >> 24) == 128 && ((out[0] >> 8) & 255) == 104, "tinted edge keeps its coverage (premultiplied)");
    Compose(&opaque, &none, &none, &none, 1, out, green); Expect((out[0] >> 24) == 128 && (out[0] & 255) == 128, "track stays the grey ink under a tint");
    Compose(&opaque, &blue, &cut, &none, 1, out, green); Expect(out[0] == 0, "cut-out stays transparent under a tint");
    // Success check (arrow layer) in the profile ink: opaque at full mix, the grey ink at 0, half way in between.
    const uint32_t arrowPx = 0xFFFFFFFFu;
    Compose(&none, &none, &none, &arrowPx, 1, out, green, 1); Expect(out[0] == 0xFF6FD087u, "success check: profile ink, opaque");
    Compose(&none, &none, &none, &arrowPx, 1, out, green, 0); Expect((out[0] >> 24) == 128 && (out[0] & 255) == 128, "mix 0: the usual grey arrow");
    Compose(&none, &none, &none, &arrowPx, 1, out, green, .5f); Expect((out[0] >> 24) == 191 && ((out[0] >> 8) & 255) == 168, "mix .5: half way grey -> ink (premultiplied)");
    const float orange[3] = {0xFB / 255.f, 0x95 / 255.f, 0x4A / 255.f};
    Compose(&opaque, &blue, &none, &arrowPx, 1, out, orange, 1); Expect(out[0] == 0xFFFB954Au, "another profile ink (orange) over the full ring");
}

// ---- QA 16/12 Téléchargements 3: a failure's short reason, its sentence and code in a tooltip (hover and keyboard) ----
static int FailureTipChecks() {
    using namespace NativeChrome; using namespace NativeChrome::Downloads; namespace UI = NativeChrome::DownloadsUI;
    int failures = 0; auto expect = [&](bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++failures; };
    I18n::SetForProcess(I18n::Locale::En);
    std::vector<Item> items(3);
    items[0].id = 1; items[0].state = State::Failed; items[0].path = L"C:\\d\\full.zip"; items[0].reason = ReasonFor(Engine::FileNoSpace); items[0].uri = L"https://example.test/full.zip";
    items[1].id = 2; items[1].state = State::Failed; items[1].path = L"C:\\d\\old.zip"; items[1].reason = L"Disk quota exceeded";   // stored by an old version
    items[2].id = 3; items[2].state = State::Cancelled; items[2].path = L"C:\\d\\stopped.bin";
    expect(FailureText(items[0].reason) == L"Disk full" && FailureText(items[0].reason).find(L"Failed") == std::wstring::npos, "T3: the row shows the short reason alone (no « Failed · »)");
    const auto help = FailureTip(items[0]);
    expect(help.sentence == L"There isn\u2019t enough space left on drive C. Free up some space, then try again." && help.code == L"Code: FILE_NO_SPACE", "T3: the tooltip names the real drive, then « Code: FILE_NO_SPACE »");
    { Item d = items[0]; d.path = L"e:\\photos\\full.zip"; expect(FailureTip(d).sentence.find(L":.") == std::wstring::npos && FailureTip(d).sentence.find(L"drive E.") != std::wstring::npos, "QA N1 lot: the drive is its letter alone (« drive E. », never « E:. »)"); }
    { Item d = items[0]; d.path = L"\\\\server\\share\\full.zip"; expect(FailureTip(d).sentence.empty(), "T3: no drive letter (network path): no sentence naming a drive"); }
    { Item d = items[0]; d.reason = ReasonFor(Engine::FileAccessDenied); d.path = L"D:\\Work\\Reports\\a.pdf"; expect(FailureTip(d).sentence == L"Windows won\u2019t save to \u201cReports\u201d. Try again and choose another folder.", "T3: « Protected folder » names the folder, never its path"); }
    expect(FailureTip(items[1]).sentence.empty() && FailureTip(items[2]).code == L"Code: USER_CANCELED", "T3: text from an old version has no tooltip; a cancel has its own, with USER_CANCELED");
    {   Item b = items[0]; b.reason = ReasonFor(Engine::ReasonFileBlockedByPolicy);
        expect(FailureText(b.reason) == L"Blocked \u00b7 security policy" && FailureTip(b).sentence == L"A security policy blocks this download. Ask your administrator if you need this file.", "T3: a block keeps its line; its tooltip adds the next step"); }
    return failures;
}

// ---- QA 16/12 Téléchargements N1: a « Conserver » whose file could not be placed: kept aside, or not kept ----
static int KeptAsideChecks() {
    using namespace NativeChrome; using namespace NativeChrome::Downloads; namespace UI = NativeChrome::DownloadsUI;
    int failures = 0; auto expect = [&](bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++failures; };
    I18n::SetForProcess(I18n::Locale::En);
    std::vector<Item> items(3);
    items[0].id = 1; items[0].state = State::Failed; items[0].path = L"C:\\Users\\x\\Downloads\\report.pdf"; items[0].uri = L"https://example.test/report.pdf"; items[0].reason = KeptReason(false); items[0].kept = L"C:\\p\\kept-downloads\\aside\\1-1-report.pdf"; items[0].total = items[0].received = 4096;
    items[1] = items[0]; items[1].id = 2; items[1].path = L"C:\\Users\\x\\Downloads\\setup.exe"; items[1].reason = KeptReason(true); items[1].kept = L"C:\\p\\kept-downloads\\aside\\1-2-setup.exe";
    items[2].id = 3; items[2].state = State::Failed; items[2].path = L"C:\\Users\\x\\Downloads\\photos.zip"; items[2].uri = L"https://example.test/photos.zip"; items[2].reason = NotKeptReason(112);
    expect(KeptAside(items[0]) && KeptAside(items[1]) && !KeptAside(items[2]), "N1: kept aside = a keep's cause with its hidden copy");
    { Item no = items[0]; no.kept.clear(); expect(!KeptAside(no), "N1: without its hidden copy, never « kept aside »"); }
    expect(ActionsFor(items[0]).first == Action::None && ActionsFor(items[0]).second == Action::SaveAs && RetryFor(items[0]) == Action::None, "N1: a kept-aside row offers « Save as… » only (no Remove, no Retry)");
    expect(FailureText(items[0].reason) == L"Kept aside \u00b7 name taken" && FailureText(items[1].reason) == L"Kept aside \u00b7 removed" && FailureText(items[2].reason) == L"Not kept \u00b7 copy failed", "N1: the second lines");
    const auto taken = FailureTip(items[0]), removed = FailureTip(items[1]), notKept = FailureTip(items[2]);
    expect(taken.sentence == L"Another file already has this name in \u201cDownloads\u201d, and Fae couldn\u2019t choose another one. Your file is kept aside: Save as\u2026 to put it where you want." && taken.code == L"Code: KEEP_NAME_TAKEN", "N1: KEEP_NAME_TAKEN's tooltip names the folder, then its code");
    expect(removed.sentence.rfind(L"A program (often your antivirus) removed the file from \u201cDownloads\u201d", 0) == 0 && removed.sentence.find(L"Your antivirus may remove it again.") != std::wstring::npos && removed.code == L"Code: KEEP_REMOVED", "N1: KEEP_REMOVED's tooltip");
    expect(notKept.sentence == L"Fae couldn\u2019t keep this file. Download it again." && notKept.code == L"Code: KEEP_COPY_FAILED (112)" && ActionsFor(items[2]).first == Action::Retry && ActionsFor(items[2]).second == Action::Remove, "N1: not kept: an ordinary failure, the Windows code, « Retry » from its address, « Remove »");
    { Item n = items[2]; n.uri.clear(); expect(FailureTip(n).sentence == TR(download_tip_no_address) && ActionsFor(n).first == Action::None, "N1: not kept without an address: never « Download it again »"); }
    expect(NotKeptReason(0) == L"@download_not_kept#KEEP_COPY_FAILED", "N1: no Windows code: the code alone");
    { Item f = items[0]; f.keptSaveFailed = L"Desktop"; expect(FailureTip(f).sentence.rfind(L"Couldn\u2019t save to \u201cDesktop\u201d. Another file", 0) == 0, "N1: « Save as… » failed: the tooltip says where first"); }
    {   std::stringstream io; std::vector<Item> rows = items; for (auto& r : rows) r.started = 10; rows[1].mime.clear(); WriteHistory(io, rows); int next = 1; const auto back = ReadHistory(io, next);
        expect(back.size() == 3 && back[0].kept == items[0].kept && back[1].kept == items[1].kept && back[1].mime.empty() && back[2].kept.empty() && KeptAside(back[0]) && KeptAside(back[1]), "N1: the hidden copy is kept in the list file (a trailing field)");
        Item moved = items[0]; moved.started = 10; moved.kept = L"C:\\other"; expect(!SameRow(rows[0], moved), "N1: another hidden copy is another row state (merged as a change)"); }
    { Item f = items[0]; f.keptSaveFailed = L"Desktop"; std::stringstream io; WriteHistory(io, {f}); expect(io.str().find("Desktop") == std::string::npos, "N1: a failed Save as is not written"); }
    {   // review 1a: 60 newer finished rows, the kept-aside row the oldest: the 50-row limit drops the others, never it
        std::vector<Item> many; for (int i = 0; i < 60; ++i) { Item c; c.id = 100 + i; c.state = State::Completed; c.path = L"C:\\d\\f" + std::to_wstring(i) + L".bin"; c.started = 1000 - i; many.push_back(c); }
        Item k = items[0]; k.id = 99; k.started = 1; many.push_back(k);
        auto hasKept = [](const std::vector<Item>& rows) { for (const auto& r : rows) if (KeptAside(r)) return true; return false; };
        std::stringstream io; WriteHistory(io, many); int next = 1; const auto back = ReadHistory(io, next);
        expect(back.size() == 51 && hasKept(back), "N1 review 1a: written and read back: 50 rows plus the kept-aside one");
        std::stringstream big; big << "browser-downloads 2\n"; for (int i = 0; i < 60; ++i) big << "C\t1\t" << (1000 - i) << "\tC:\\d\\g" << i << ".bin\t\t\n";
        big << "F\t4096\t1\tC:\\d\\report.pdf\thttps://example.test/r\t@download_kept_name_taken#KEEP_NAME_TAKEN\t\tC:\\p\\kept-downloads\\aside\\1-1-report.pdf\n";
        next = 1; const auto read = ReadHistory(big, next); expect(read.size() == 51 && hasKept(read), "N1 review 1a: a file of 61 rows: read, the kept-aside row past the limit too");
        int id = 500; const auto merged = MergeHistory({}, many, {}, id); expect(merged.size() == 51 && hasKept(merged), "N1 review 1a: merged: the limit never drops the kept-aside row");
    }
    {   // review 5: a copy path from the list file is used only directly inside this profile's kept-downloads
        const std::wstring rootK = L"C:\\p\\kept-downloads";
        expect(KeptCopyPlace(rootK + L"\\aside\\1-1-report.pdf", rootK) && KeptCopyPlace(rootK + L"\\1-1-report.pdf", rootK) && KeptCopyPlace(L"c:\\P\\Kept-Downloads\\ASIDE\\x.bin", rootK),
               "N1 review 5: a plain file in kept-downloads\\aside or kept-downloads itself is accepted");
        bool refused = true;
        for (const wchar_t* bad : {L"C:\\Users\\x\\Documents\\report.pdf", L"C:\\p\\kept-downloads\\aside\\..\\..\\secret.txt", L"C:\\p\\kept-downloads\\aside\\sub\\x.pdf",
                                   L"C:\\p\\kept-downloads\\aside\\x.pdf:stream", L"C:\\p\\kept-downloads\\1-1-report.pdf.path", L"C:\\p\\kept-downloads\\aside\\..",
                                   L"C:\\p\\kept-downloads\\aside\\", L"C:/p/kept-downloads/aside/x.pdf", L"\\\\server\\share\\x.pdf", L"C:\\p\\kept-downloads\\aside\\x.pdf.", L"x.pdf", L""})
            if (KeptCopyPlace(bad, rootK)) { refused = false; std::printf("     accepted: %ls\n", bad); }
        expect(refused && !KeptCopyPlace(rootK + L"\\aside\\x.pdf", L""), "N1 review 5: any other path (another folder, .., a subfolder, a stream, a note, slashes, a network path) is refused");
        Item g = items[0]; CopyGone(g);
        expect(!KeptAside(g) && g.kept.empty() && g.reason == L"@download_kept_copy_gone#KEEP_COPY_GONE" && FailureText(g.reason) == L"Copy gone" && ActionsFor(g).first == Action::Retry && ActionsFor(g).second == Action::Remove
               && FailureTip(g).sentence == L"The copy kept aside is gone (often removed by your antivirus). Download the file again." && FailureTip(g).code == L"Code: KEEP_COPY_GONE",
               "N1 review 2/5 (Designer 17/12): a copy gone or refused: « Copy gone », its sentence and code, « Retry », « Remove »");
        { Item n = g; n.uri.clear(); expect(FailureTip(n).sentence == TR(download_tip_no_address) && ActionsFor(n).first == Action::None, "N1: copy gone without an address: never « Download the file again »"); }
    }
    {   // review (target): row ids are per profile; a later answer acts only in the same profile and on the same copy
        std::vector<Item> listA{items[0]}, listB{items[0]};
        listB[0].kept = L"C:\\q\\kept-downloads\\aside\\9-1-other.pdf";   // profile B: the same id, another copy
        const KeptTarget t{items[0].id, L"C:\\p", items[0].kept};
        expect(FindKeptTarget(listA, L"c:\\P", t) == &listA[0], "N1 review: the target found in its own profile (case ignored)");
        expect(!FindKeptTarget(listB, L"C:\\q", t) && !FindKeptTarget(listB, L"C:\\p", t), "N1 review: « Try again » in another profile, or the same id with another copy: nothing");
        Item done = listA[0]; done.state = State::Completed; done.kept.clear(); std::vector<Item> saved{done};
        expect(!FindKeptTarget(saved, L"C:\\p", t) && !FindKeptTarget(listA, L"C:\\p", KeptTarget{}), "N1 review: a row no longer kept aside, or no target: nothing");
    }
    {   // review 3: a refused delete says why and what to do; a failed Save as says it aloud, with its cause when known
        expect(DeleteCopyFailedDetail(32) == L"Another program (often your antivirus) is still using it. It stays kept aside." && DeleteCopyFailedDetail(33) == DeleteCopyFailedDetail(32)
               && DeleteCopyFailedDetail(5) == L"Windows refused to delete it. It stays kept aside. Try again, or move it with Save as\u2026", "N1 review 3 (Designer 17/12): the refused delete's detail: a program holds it, or Windows refused (no code)");
        expect(DeleteCopyHeld(32) && DeleteCopyHeld(33) && !DeleteCopyHeld(5) && !DeleteCopyHeld(0), "N1 review 3: « Try again » on the notice only when a program holds the copy");
        expect(SaveKeptFailedSaid(L"D:\\Bureau\\report.pdf", 112) == L"Couldn\u2019t save to \u201cBureau\u201d. There isn\u2019t enough space left on drive D. Free up some space, then try again."
               && SaveKeptFailedSaid(L"D:\\Bureau\\report.pdf", 5) == L"Couldn\u2019t save to \u201cBureau\u201d. Windows won\u2019t save to \u201cBureau\u201d. Try again and choose another folder."
               && SaveKeptFailedSaid(L"D:\\Bureau\\report.pdf", 2) == L"Couldn\u2019t save to \u201cBureau\u201d.", "N1 review 3: a failed Save as said aloud: the tooltip's sentence, then the drive full or the folder refused");
    }
    expect(Panel::KeptTextRight() == Panel::ActionBox(0, 1).left - Design::Space::md && Panel::KeptTextRight() - Panel::textLeft > 200, "N1: the kept-aside row's text zone, left of its one button");
    return failures;
}

// QA 16/12 Téléchargements 1: which rows offer « Réessayer » (from the address) and which only « Retirer ».
static void RetryChecks() {
    auto row = [](State s, const wchar_t* uri, const std::wstring& reason = L"", bool resume = false) { Item i; i.state = s; i.uri = uri; i.reason = reason; i.canResume = resume; i.path = L"C:\\d\\f.zip"; return i; };
    const wchar_t* web = L"https://example.test/f.zip";
    Expect(ActionsFor(row(State::Cancelled, web)).first == Action::Retry && ActionsFor(row(State::Cancelled, web)).second == Action::Remove, "T1: a cancelled download offers Réessayer, then Retirer");
    Expect(ActionsFor(row(State::Cancelled, L"HTTP://example.test/f.zip")).first == Action::Retry, "T1: http too, whatever its case");
    Expect(ActionsFor(row(State::Cancelled, L"blob:https://example.test/1")).first == Action::None && ActionsFor(row(State::Cancelled, L"data:text/plain,a")).first == Action::None
           && ActionsFor(row(State::Cancelled, L"")).first == Action::None && ActionsFor(row(State::Cancelled, L"file:///C:/f.zip")).first == Action::None, "T1: no retry without an http/https address");
    Expect(ActionsFor(row(State::Failed, web, ReasonFor(Engine::NetworkFailed))).first == Action::Retry && ActionsFor(row(State::Failed, web, ReasonFor(Engine::ReasonUserShutdown))).first == Action::Retry
           && ActionsFor(row(State::Failed, web, ReasonFor(Engine::FileNoSpace))).first == Action::Retry && ActionsFor(row(State::Failed, web, ReasonFor(Engine::ServerFailed))).first == Action::Retry, "T1: failures and « Coupé à la fermeture » offer Réessayer");
    bool blocked = true;
    for (int r : {Engine::ReasonFileMalicious, Engine::ReasonFileSecurityCheckFailed, Engine::ReasonFileBlockedByPolicy, Engine::NetworkInvalidRequest}) blocked = blocked && ActionsFor(row(State::Failed, web, ReasonFor(r))).first == Action::None;
    blocked = blocked && ActionsFor(row(State::Failed, web, ReasonCode(I18n::Id::download_removed_during_check))).first == Action::None && ActionsFor(row(State::Failed, web, ReasonCode(I18n::Id::downloads_unavailable))).first == Action::None;
    Expect(blocked, "T1: a safety block, a file removed during the scan, an invalid link, an unknown address: Retirer only (never bypassed)");
    Expect(ActionsFor(row(State::Failed, web, ReasonFor(Engine::FileAccessDenied))).first == Action::RetryElsewhere && ActionsFor(row(State::Failed, web, ReasonFor(Engine::FileNameTooLong))).first == Action::RetryElsewhere
           && ActionsFor(row(State::Failed, web, ReasonFor(Engine::FileTooLarge))).first == Action::RetryElsewhere, "T3: a protected folder, a name too long, a drive too small: « Réessayer ailleurs… »");
    Expect(ActionsFor(row(State::Failed, L"", ReasonFor(Engine::NetworkFailed), true)).first == Action::Retry, "T1: the engine's own resume stays when it can");
    Expect(ActionsFor(row(State::Failed, web, ReasonFor(Engine::FileAccessDenied), true)).first == Action::RetryElsewhere && ActionsFor(row(State::Failed, L"", ReasonFor(Engine::FileAccessDenied), true)).first == Action::None,
           "T3: a protected folder never offers the engine's resume into the same place (the engine says it can resume there)");
    Expect(std::wstring(TipFor(Action::RetryElsewhere)) == L"Retry elsewhere\u2026" && std::wstring(IconFor(Action::RetryElsewhere)) == L"retry", "T3: « Retry elsewhere… », the same icon");
    // Review of #206, point 1: a tooltip never promises a Réessayer the row does not offer.
    const std::wstring noAddress = TR(download_tip_no_address);
    auto promises = [](const std::wstring& s) { return s.find(L"Retry") != std::wstring::npos || s.find(L"try again") != std::wstring::npos || s.find(L"Try again") != std::wstring::npos; };
    Expect(FailureTip(row(State::Cancelled, L"blob:https://example.test/1")).sentence == noAddress && FailureTip(row(State::Cancelled, L"")).sentence == noAddress
           && FailureTip(row(State::Cancelled, web)).sentence == std::wstring(TR(download_tip_canceled)), "review 1: a cancel without an http/https address says its address was not kept");
    Expect(FailureTip(row(State::Failed, L"data:text/plain,a", ReasonFor(Engine::ReasonUserShutdown))).sentence == noAddress
           && FailureTip(row(State::Failed, web, ReasonFor(Engine::ReasonUserShutdown))).sentence == std::wstring(TR(download_tip_stopped_on_close)), "review 1: « Coupé à la fermeture » without an address: no « Réessayer » promised");
    Expect(FailureTip(row(State::Failed, L"", ReasonFor(Engine::NetworkFailed), true)).sentence == std::wstring(TR(download_tip_network)), "review 1: the engine's own resume keeps « Try again in a moment »");
    bool honest = true; std::string broken;
    for (const wchar_t* uri : {L"blob:https://example.test/1", L"", L"https://example.test/f.zip"})
        for (int r = 1; r < static_cast<int>(std::size(Engine::Codes)); ++r) {
            Item i = row(State::Failed, uri, ReasonFor(r));
            const auto s = FailureTip(i).sentence;
            if (RetryFor(i) == Action::None && promises(s)) { honest = false; broken += " " + std::to_string(r); }
        }
    for (auto id : {I18n::Id::downloads_unavailable, I18n::Id::download_error_not_sent, I18n::Id::download_removed_during_check})
        if (promises(FailureTip(row(State::Failed, L"blob:x", ReasonCode(id))).sentence)) honest = false;
    Expect(honest, ("review 1: no sentence says Retry / try again on a row without Réessayer" + broken).c_str());
    // Review of #206, point 3: the click shows the in-progress look at once, with only ×; saved as « Coupé à la fermeture ».
    {   Item r = row(State::InProgress, web); r.retrying = true; r.total = 4096; r.started = 7;
        Expect(ActionsFor(r).first == Action::None && ActionsFor(r).second == Action::Cancel, "review 3: a retry waiting for the site offers × only");
        std::stringstream io; WriteHistory(io, {r}); int next = 1; const auto back = ReadHistory(io, next);
        Expect(back.size() == 1 && back[0].state == State::Failed && back[0].reason == ReasonFor(Engine::ReasonUserShutdown) && back[0].total == 4096, "review 3: written as « Coupé à la fermeture », never as anything else");
        int nid = 50; const auto merged = MergeHistory({r}, {r}, back, nid);
        Expect(merged.size() == 1 && merged[0].retrying && merged[0].state == State::InProgress, "review 3: a save keeps the waiting row as it is on screen");
        Item s = Saved(r); Expect(!s.retrying && s.state == State::Failed, "review 3: Saved() is « Coupé à la fermeture »"); }
}

int wmain(int argc, wchar_t** argv) {
    // This drawer's design copy is English: its strings are checked in an English process, set explicitly
    // (never the OS language). The French wording is checked in tests/i18n_test.cpp.
    I18n::SetForProcess(I18n::Locale::En);
    ModelChecks();
    RetryChecks();
    IconChecks();
    if (argc >= 3) {
        if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 2;
        const std::wstring root = argv[1], out = argv[2];
        failures += FailureTipChecks();
        failures += KeptAsideChecks();
        // Text fit (French and English): the empty state and a blocked download's line fit whole in their room
        // (no ellipsis), measured with the panel's own text stack; French captures at 96 and 120 DPI.
        {
            Chrome measure; Expect(SUCCEEDED(measure.InitOffscreen(root, 96, 300, 100)), "text fit: offscreen chrome");
            const float blockedRoom = (Panel::width - Panel::padding) - (Panel::textLeft + Panel::detailIcon + Panel::iconGap), emptyRoom = Panel::width - 2 * Panel::padding;
            for (auto lang : {I18n::Locale::Fr, I18n::Locale::En}) {
                I18n::SetForProcess(lang); const bool en = lang == I18n::Locale::En;
                const float blocked = measure.TextWidth(FailureText(ReasonCode(I18n::Id::download_blocked_check_failed)), Panel::detailText, false, true, -.14f);
                const float empty = measure.TextWidth(TR(downloads_empty), Panel::line, false, false, -.16f);
                std::printf("text fit (%s): blocked line %.1f / %.1f DIP, empty state %.1f / %.1f DIP\n", en ? "en" : "fr", blocked, blockedRoom, empty, emptyRoom);
                Expect(blocked <= blockedRoom, en ? "text fit (en): the blocked download line fits whole" : "text fit (fr): the blocked download line fits whole");
                bool reasons = true; for (const auto& id : GeneratedReasons) { const float w = measure.TextWidth(FailureText(ReasonCode(id)), Panel::detailText, false, true, -.14f); if (w > blockedRoom) { reasons = false; std::wprintf(L"too wide: %ls %.1f\n", FailureText(ReasonCode(id)).c_str(), w); } }
                Expect(reasons, en ? "text fit (en): every short failure reason fits its 178 DIP (QA 16/12 T3)" : "text fit (fr): every short failure reason fits its 178 DIP (QA 16/12 T3)");
                Expect(empty <= emptyRoom, en ? "text fit (en): the empty state fits whole" : "text fit (fr): the empty state fits whole");
            }
            measure.Dispose();
            I18n::SetForProcess(I18n::Locale::Fr);
            I18n::SetForProcess(I18n::Locale::En);
        }
        // Real toolbar (Chrome::Paint) with the animated icon, cropped to the button.
        {
            using namespace NativeChrome::DownloadIcon;
            const auto t0 = Motion::Time{} + std::chrono::seconds(50);
            auto at = [&](double frames) { return t0 + std::chrono::duration_cast<Motion::Clock::duration>(std::chrono::duration<double>(frames / Fps)); };
            struct Shot { const wchar_t* name; double when; float fraction; bool complete; };
            const Shot shots[] = {{L"icon-0-idle", -1, 0, false}, {L"icon-1-start", 7, 0, false}, {L"icon-2-waiting", 30, 0, false},
                                  {L"icon-3-bob-low", 14 + 39, 0, false}, {L"icon-4-40pct", 60, .4f, false}, {L"icon-5-ripple", 72, 1, true}, {L"icon-5b-ripple-30", 70 + 11, 1, true}, {L"icon-5c-ripple-60", 70 + 22, 1, true},
                                  {L"icon-6-done", 92 + 12, 1, true}};
            for (const auto& shot : shots) {
                Chrome chrome; if (FAILED(chrome.InitOffscreen(root, 180, 360, 84))) { Expect(false, "toolbar offscreen"); continue; }
                Motion::Time now = t0;
                if (shot.when >= 0) {
                    chrome.downloadIcon.Update(true, shot.fraction, false, t0, false);
                    if (shot.fraction > 0) chrome.downloadIcon.Update(true, shot.fraction, false, at(40), false);
                    if (shot.complete) chrome.downloadIcon.Update(false, 1, true, at(70), false);
                    now = at(shot.when);
                }
                std::vector<std::wstring> titles{L"Example"};
                auto* target = chrome.RenderTarget(); (void)target;
                chrome.Paint(titles, 0, L"", false, 0, 0, nullptr, now);
                Expect(SUCCEEDED(chrome.SavePng((out + L"\\" + shot.name + L".png").c_str())), "save toolbar shot");
            }
        }
        CoUninitialize();
    }
    if (failures) { std::fprintf(stderr, "%d download panel check(s) failed\n", failures); return 1; }
    std::printf("download panel checks passed\n");
    return 0;
}
