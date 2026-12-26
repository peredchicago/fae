#pragma once
// Home page extras (wallpaper, weather, countdown, Pomodoro): state, its file, timer arithmetic and the gate of the
// page's messages. Pure: no window, no network, the clock is passed in (tests/home_extras_test.cpp). The host is
// src/home-extras-integration.h, the page assets/home/extras.js.
#include <algorithm>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>
#include "strict-json.h"

namespace HomeExtras {

// A countdown: running (end = wall-clock ms) or stopped (left ms; -1: the whole duration).
struct Clock { long long end = 0, left = -1; bool Running() const { return end > 0; } };
enum Phase { Work = 0, ShortBreak = 1, LongBreak = 2 };

struct State {
    int dim = 40, blur = 0;              // wallpaper: % of black over it, gaussian px
    bool weather = false, timer = false, pomodoro = false;
    std::string place; std::string lat, lon;   // as the search service wrote them (checked: Coordinate)
    int duration = 300;                  // s
    Clock countdown;
    int work = 1500, shortBreak = 300, longBreak = 900, cycles = 4; bool autoStart = false;
    int phase = Work, done = 0;          // done: work periods finished in this round
    Clock pomo;
    int Seconds(int p) const { return p == Work ? work : p == ShortBreak ? shortBreak : longBreak; }
};

inline constexpr int MaxSeconds = 359999;   // 99:59:59
// A pomodoro nobody came back to stops instead of cycling for ever (browser closed overnight).
inline constexpr long long AbandonedMs = 12LL * 3600 * 1000;

inline long long Left(const Clock& c, int seconds, long long now) {
    if (c.Running()) return std::max(0LL, c.end - now);
    return c.left < 0 ? seconds * 1000LL : c.left;
}
inline void Start(Clock& c, int seconds, long long now) {
    if (c.Running()) return;
    long long left = Left(c, seconds, now); if (left <= 0) left = seconds * 1000LL;   // « start » after the end: again
    c.end = now + left; c.left = -1;
}
inline void Pause(Clock& c, long long now) { if (!c.Running()) return; c.left = std::max(0LL, c.end - now); c.end = 0; }
inline void Reset(Clock& c) { c = Clock{}; }

// The phase after the current one; `done` counts the work periods.
inline void Advance(State& s) {
    if (s.phase == Work) { ++s.done; s.phase = s.done >= s.cycles ? LongBreak : ShortBreak; }
    else { if (s.phase == LongBreak) s.done = 0; s.phase = Work; }
}
struct Ended { bool timer = false, pomodoro = false; };
// Everything that reached its end by `now`. With auto-start the next phase begins where the last one ended, so the
// schedule does not drift while the tab was closed.
inline Ended Settle(State& s, long long now) {
    Ended e;
    if (s.countdown.Running() && now >= s.countdown.end) { s.countdown = Clock{0, 0}; e.timer = true; }
    while (s.pomo.Running() && now >= s.pomo.end) {
        const long long end = s.pomo.end; e.pomodoro = true;
        if (now - end > AbandonedMs) { s.phase = Work; s.done = 0; s.pomo = Clock{}; break; }
        Advance(s);
        s.pomo = s.autoStart ? Clock{end + s.Seconds(s.phase) * 1000LL, -1} : Clock{};
    }
    return e;
}
// The next wall-clock moment something ends (0: nothing runs, so no timer is armed).
inline long long NextEnd(const State& s) {
    const long long a = s.countdown.end, b = s.pomo.end;
    return !a ? b : !b ? a : std::min(a, b);
}

inline bool Number(const std::string& v, long long lo, long long hi, long long& out) {
    if (v.empty() || v.size() > 18) return false;
    char* end = nullptr; const long long n = std::strtoll(v.c_str(), &end, 10);
    if (!end || *end || n < lo || n > hi) return false;
    out = n; return true;
}
// A latitude / longitude that can be written into the request's address as it is.
inline bool Coordinate(const std::string& v, double limit) {
    if (v.empty() || v.size() > 24 || v.find_first_not_of("-0123456789.") != std::string::npos) return false;
    char* end = nullptr; const double d = std::strtod(v.c_str(), &end);
    return end && !*end && d >= -limit && d <= limit;
}

// One setting, from the file and from the page alike: unknown keys and values out of range change nothing.
inline bool Set(State& s, const std::string& key, const std::string& value) {
    long long n = 0;
    auto num = [&](int& field, int lo, int hi) { if (!Number(value, lo, hi, n)) return false; field = (int)n; return true; };
    auto flag = [&](bool& field) { if (value != "0" && value != "1") return false; field = value == "1"; return true; };
    // A duration changed by hand starts that clock afresh.
    auto seconds = [&](int& field, Clock& c, bool current) { const int was = field; if (!num(field, 1, MaxSeconds)) return false; if (current && was != field) c = Clock{}; return true; };
    if (key == "dim") return num(s.dim, 0, 90);
    if (key == "blur") return num(s.blur, 0, 40);
    if (key == "weather") return flag(s.weather);
    if (key == "timer") { if (!flag(s.timer)) return false; if (!s.timer) s.countdown = Clock{}; return true; }
    if (key == "pomodoro") { if (!flag(s.pomodoro)) return false; if (!s.pomodoro) { s.pomo = Clock{}; s.phase = Work; s.done = 0; } return true; }
    if (key == "duration") return seconds(s.duration, s.countdown, true);
    if (key == "work") return seconds(s.work, s.pomo, s.phase == Work);
    if (key == "short") return seconds(s.shortBreak, s.pomo, s.phase == ShortBreak);
    if (key == "long") return seconds(s.longBreak, s.pomo, s.phase == LongBreak);
    if (key == "cycles") return num(s.cycles, 1, 12);
    if (key == "auto") return flag(s.autoStart);
    return false;
}

inline std::string Write(const State& s) {
    std::ostringstream o;
    o << "dim=" << s.dim << "\nblur=" << s.blur << "\nweather=" << s.weather << "\ntimer=" << s.timer << "\npomodoro=" << s.pomodoro
      << "\nplace=" << s.place << "\nlat=" << s.lat << "\nlon=" << s.lon
      << "\nduration=" << s.duration << "\nwork=" << s.work << "\nshort=" << s.shortBreak << "\nlong=" << s.longBreak << "\ncycles=" << s.cycles << "\nauto=" << s.autoStart
      // the clocks last: a duration read after them would reset them
      << "\ncountdown-end=" << s.countdown.end << "\ncountdown-left=" << s.countdown.left
      << "\nphase=" << s.phase << "\ndone=" << s.done << "\npomo-end=" << s.pomo.end << "\npomo-left=" << s.pomo.left << '\n';
    return o.str();
}
inline State Read(const std::string& text) {
    State s; std::istringstream in(text); std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find('='); if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1); long long n = 0;
        const long long latest = 100000000000000LL, most = MaxSeconds * 1000LL;
        if (k == "place") s.place = v.substr(0, 200);
        else if (k == "lat") { if (Coordinate(v, 90)) s.lat = v; }
        else if (k == "lon") { if (Coordinate(v, 180)) s.lon = v; }
        else if (k == "countdown-end") { if (Number(v, 0, latest, n)) s.countdown.end = n; }
        else if (k == "countdown-left") { if (Number(v, -1, most, n)) s.countdown.left = n; }
        else if (k == "pomo-end") { if (Number(v, 0, latest, n)) s.pomo.end = n; }
        else if (k == "pomo-left") { if (Number(v, -1, most, n)) s.pomo.left = n; }
        else if (k == "phase") { if (Number(v, 0, 2, n)) s.phase = (int)n; }
        else if (k == "done") { if (Number(v, 0, 12, n)) s.done = (int)n; }
        else Set(s, k, v);
    }
    return s;
}

// The buttons of the two clocks: « timer|pomo » : « start|pause|reset|skip ».
inline bool Press(State& s, const std::string& which, const std::string& button, long long now) {
    const bool timer = which == "timer"; if (!timer && which != "pomo") return false;
    if (timer ? !s.timer : !s.pomodoro) return false;
    Clock& c = timer ? s.countdown : s.pomo; const int seconds = timer ? s.duration : s.Seconds(s.phase);
    if (button == "start") Start(c, seconds, now);
    else if (button == "pause") Pause(c, now);
    else if (button == "reset") { Reset(c); if (!timer) { s.phase = Work; s.done = 0; } }
    else if (button == "skip" && !timer) { const bool ran = c.Running(); Advance(s); c = Clock{}; if (ran) Start(c, s.Seconds(s.phase), now); }
    else return false;
    return true;
}

// SECURITY BOUNDARY. A page message is one of these only when it carries this process's token (written into Fae's own
// home documents and nowhere else), AND comes from a home tab, AND from our own about:blank document. `payload` is
// what follows « fae-home:<token>:x: ».
inline bool Gate(const std::wstring& token, bool homeTab, const std::wstring& source, const std::wstring& message, std::wstring& payload) {
    if (token.size() < 32 || !homeTab || source != L"about:blank") return false;
    const std::wstring head = L"fae-home:" + token + L":x:";
    if (message.compare(0, head.size(), head) != 0) return false;
    payload = message.substr(head.size()); return true;
}

// No weather request unless the widget is on, a place is chosen and the window is not private.
inline bool MayFetchWeather(const State& s, bool privateWindow) { return s.weather && !privateWindow && Coordinate(s.lat, 90) && Coordinate(s.lon, 180); }

struct Place { std::string name, detail, lat, lon; };
// Open-Meteo geocoding answer. False: not an answer (offline, an error page); true with no place: nothing found.
inline bool ParsePlaces(const std::string& json, std::vector<Place>& out) {
    StrictJson::Value v; out.clear();
    if (!StrictJson::Parse(json, v) || !v.IsObject() || v.Get("error")) return false;
    const auto* list = v.Get("results"); if (!list) return v.Get("generationtime_ms") != nullptr;
    if (!list->IsArray()) return false;
    for (const auto& r : list->items) {
        const auto* name = r.Get("name"); const auto* lat = r.Get("latitude"); const auto* lon = r.Get("longitude");
        if (!name || !name->IsString() || !lat || !lat->IsNumber() || !lon || !lon->IsNumber()) continue;
        Place p; p.name = name->string.substr(0, 100);
        for (const char* k : {"admin1", "country"}) if (const auto* d = r.Get(k); d && d->IsString() && !d->string.empty()) p.detail += (p.detail.empty() ? "" : ", ") + d->string.substr(0, 60);
        char a[32], b[32]; std::snprintf(a, sizeof a, "%.5f", lat->number); std::snprintf(b, sizeof b, "%.5f", lon->number);
        p.lat = a; p.lon = b;
        for (auto* text : {&p.name, &p.detail}) for (char& c : *text) if ((unsigned char)c < 32) c = ' ';
        if (Coordinate(p.lat, 90) && Coordinate(p.lon, 180) && out.size() < 6) out.push_back(std::move(p));
    }
    return true;
}
inline bool ParseForecast(const std::string& json, double& temperature, int& code) {
    StrictJson::Value v; if (!StrictJson::Parse(json, v)) return false;
    const auto* c = v.Get("current"); if (!c) return false;
    const auto* t = c->Get("temperature_2m"); const auto* w = c->Get("weather_code");
    if (!t || !t->IsNumber() || !w || !w->IsNumber() || t->number < -120 || t->number > 70) return false;
    temperature = t->number; code = (int)w->number; return true;
}
// WMO weather code → the seven words the widget knows.
enum class Sky { Clear, Cloudy, Fog, Drizzle, Rain, Snow, Storm };
inline Sky SkyOf(int code) {
    if (code <= 1) return Sky::Clear; if (code <= 3) return Sky::Cloudy; if (code <= 48) return Sky::Fog; if (code <= 57) return Sky::Drizzle;
    if (code <= 67) return Sky::Rain; if (code <= 77) return Sky::Snow; if (code <= 82) return Sky::Rain; if (code <= 86) return Sky::Snow;
    return Sky::Storm;
}

}  // namespace HomeExtras
