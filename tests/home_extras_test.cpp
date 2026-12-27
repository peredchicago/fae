// Home extras, the pure part (src/home-extras.h): the message gate (security), the clocks, the Pomodoro cycle, the
// state file and the service answers.
#include <cstdio>
#include "home-extras.h"
using namespace HomeExtras;

static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); ++failed; } } while (0)

int main() {
    // The gate: token AND home tab AND about:blank.
    const std::wstring token(32, L'a'), good = L"fae-home:" + token + L":x:timer:start"; std::wstring p;
    CHECK(Gate(token, true, L"about:blank", good, p) && p == L"timer:start");
    CHECK(!Gate(token, false, L"about:blank", good, p));
    CHECK(!Gate(token, true, L"https://evil.example/", good, p));
    CHECK(!Gate(token, true, L"data:text/html,x", good, p));
    CHECK(!Gate(token, true, L"about:blank#x", good, p));
    CHECK(!Gate(token, true, L"about:blank", L"fae-home:" + std::wstring(32, L'b') + L":x:pick", p));
    CHECK(!Gate(token, true, L"about:blank", L"x" + good, p));
    CHECK(!Gate(L"", true, L"about:blank", L"fae-home::x:pick", p));

    // Countdown to the second, pause, resume, end once.
    State s; s.timer = true; CHECK(Set(s, "duration", "90"));
    long long t = 1000000;
    CHECK(Press(s, "timer", "start", t)); CHECK(Left(s.countdown, s.duration, t + 30000) == 60000);
    CHECK(Press(s, "timer", "pause", t + 30000)); CHECK(Left(s.countdown, s.duration, t + 999999) == 60000); CHECK(NextEnd(s) == 0);
    CHECK(Press(s, "timer", "start", t + 100000)); CHECK(NextEnd(s) == t + 160000);
    CHECK(!Settle(s, t + 159999).timer); CHECK(Settle(s, t + 160000).timer); CHECK(!Settle(s, t + 170000).timer);
    CHECK(Left(s.countdown, s.duration, t + 170000) == 0);
    CHECK(Press(s, "timer", "start", t + 200000)); CHECK(Left(s.countdown, s.duration, t + 200000) == 90000);
    CHECK(Press(s, "timer", "reset", t)); CHECK(!s.countdown.Running() && s.countdown.left == -1);
    CHECK(!Press(s, "timer", "skip", t)); CHECK(!Press(s, "pomo", "start", t));   // off: nothing runs

    // Survives the file.
    Press(s, "timer", "start", t); s.place = "Saint-Étienne"; s.lat = "45.43389"; s.lon = "4.39000"; s.weather = true;
    State r = Read(Write(s));
    CHECK(r.countdown.end == s.countdown.end && r.duration == 90 && r.timer && r.place == s.place && r.lat == s.lat);
    s.countdown = Clock{0, 45000}; CHECK(Read(Write(s)).countdown.left == 45000);
    CHECK(Read("junk\nduration=abc\ndim=500\nlat=1&x=2\ncountdown-end=-5\n").duration == 300);
    CHECK(Read("lat=1&x=2\n").lat.empty() && Read("dim=500").dim == 40);

    // Pomodoro, manual: work, short, work, long, work (2 cycles).
    State m; m.pomodoro = true; Set(m, "work", "3"); Set(m, "short", "1"); Set(m, "long", "2"); Set(m, "cycles", "2");
    const int phases[] = {ShortBreak, Work, LongBreak, Work}; long long now = 5000;
    for (int i = 0; i < 4; ++i) {
        Press(m, "pomo", "start", now); now = m.pomo.end;
        CHECK(Settle(m, now).pomodoro); CHECK(m.phase == phases[i]); CHECK(!m.pomo.Running());
    }
    CHECK(m.done == 0);
    // Auto-start keeps the schedule across a long absence: 3+1+3+2 = 9 s per round.
    Set(m, "auto", "1"); Press(m, "pomo", "reset", 0); Press(m, "pomo", "start", 0 + 1);
    Settle(m, 1 + 9000 * 3 + 3500);                     // 3 rounds, the work and 0.5 s of the short break
    CHECK(m.phase == ShortBreak && m.done == 1 && m.pomo.end == 1 + 9000 * 3 + 4000);
    CHECK(Settle(m, m.pomo.end + AbandonedMs * 2).pomodoro); CHECK(!m.pomo.Running() && m.phase == Work);
    // Skip while running goes on running; while stopped stays stopped.
    Press(m, "pomo", "start", 10); Press(m, "pomo", "skip", 20); CHECK(m.phase == ShortBreak && m.pomo.Running());
    Press(m, "pomo", "pause", 30); Press(m, "pomo", "skip", 40); CHECK(m.phase == Work && !m.pomo.Running());
    // Turning a widget off stops its clock.
    Press(m, "pomo", "start", 50); Set(m, "pomodoro", "0"); CHECK(NextEnd(m) == 0);

    // Weather: never while off, private or without a place.
    State w; CHECK(!MayFetchWeather(w, false)); w.lat = "48.85"; w.lon = "2.35"; CHECK(!MayFetchWeather(w, false));
    w.weather = true; CHECK(MayFetchWeather(w, false)); CHECK(!MayFetchWeather(w, true));
    std::vector<Place> places;
    CHECK(ParsePlaces("{\"results\":[{\"name\":\"Lyon\",\"latitude\":45.75,\"longitude\":4.85,\"country\":\"France\"}],\"generationtime_ms\":1}", places));
    CHECK(places.size() == 1 && places[0].lat == "45.75000" && places[0].detail == "France");
    CHECK(ParsePlaces("{\"generationtime_ms\":0.5}", places) && places.empty());
    CHECK(!ParsePlaces("", places)); CHECK(!ParsePlaces("<html>", places)); CHECK(!ParsePlaces("{\"error\":true}", places));
    double temp = 0; int code = 0;
    CHECK(ParseForecast("{\"current\":{\"temperature_2m\":-3.4,\"weather_code\":71}}", temp, code) && temp == -3.4 && SkyOf(code) == Sky::Snow);
    CHECK(!ParseForecast("{\"current\":{}}", temp, code)); CHECK(!ParseForecast("", temp, code));

    std::printf(failed ? "%d failed\n" : "home extras: all ok\n", failed);
    return failed != 0;
}
