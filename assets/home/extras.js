T => {
  "use strict";
  // Draws what Fae says (window._fx<token>) and posts what the person does. No state of its own but the panel; a
  // timeout only while a clock runs on a visible page.
  const post = m => window.chrome && chrome.webview && chrome.webview.postMessage("fae-home:" + T + ":x:" + m);
  let S = null, W = {}, wall = null, wallImg = null, tick = 0, open = false;
  const el = (tag, attrs, ...kids) => {
    const e = document.createElement(tag);
    for (const k in attrs || {}) { if (k.startsWith("on")) e[k] = attrs[k]; else if (k === "text") e.textContent = attrs[k]; else e.setAttribute(k, attrs[k]); }
    e.append(...kids.filter(Boolean)); return e;
  };
  const root = el("div", { id: "fx" }), widgets = el("div", { id: "fx-widgets" }), panel = el("div", { id: "fx-panel", role: "dialog", hidden: "" });
  const cog = el("button", { id: "fx-cog", type: "button" });
  cog.innerHTML = '<svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="3.2"/><path d="M19 12a7 7 0 0 0-.1-1.2l2-1.5-2-3.4-2.3 1a7 7 0 0 0-2-1.2L14.3 3h-4.6l-.3 2.7a7 7 0 0 0-2 1.2l-2.3-1-2 3.4 2 1.5a7 7 0 0 0 0 2.4l-2 1.5 2 3.4 2.3-1a7 7 0 0 0 2 1.2l.3 2.7h4.6l.3-2.7a7 7 0 0 0 2-1.2l2.3 1 2-3.4-2-1.5c.1-.4.1-.8.1-1.2z"/></svg>';
  cog.onclick = () => show(!open);
  root.append(widgets, panel, cog);
  // ASCII focuses its search field on any click of its canvas and types into it: the extras keep their own.
  for (const k of ["pointerdown", "keydown"]) root.addEventListener(k, e => e.stopPropagation());
  root.addEventListener("keydown", e => { if (e.key === "Escape" && open) { show(false); cog.focus(); } });
  document.body.append(root);

  const show = on => { open = on; panel.hidden = !on; cog.setAttribute("aria-expanded", on); if (on) { drawPanel(); const f = panel.querySelector("button,input"); if (f) f.focus(); } };
  const clockText = ms => { const s = Math.ceil(ms / 1000), h = Math.floor(s / 3600), p = n => String(n).padStart(2, "0"); return (h ? h + ":" : "") + p(Math.floor(s / 60) % 60) + ":" + p(s % 60); };
  const left = c => c.end ? Math.max(0, c.end - Date.now()) : c.left;
  const button = (text, message, main, id) => el("button", { type: "button", text, onclick: () => post(message), class: main ? "fx-main" : "", "data-id": id || message });

  const clockCard = (which, title, side, c, done) => {
    const card = el("section", { class: "fx-card" + (done ? " fx-done" : ""), id: "fx-" + which },
      el("p", { class: "fx-head" }, el("span", { text: title }), el("span", { text: side })),
      el("p", { class: "fx-big", text: clockText(left(c)), "data-clock": which, role: "timer" }),
      el("div", { class: "fx-row" },
        c.end ? button(W.pause, which + ":pause", true) : button(W.start, which + ":start", true),
        button(W.reset, which + ":reset"),
        which === "pomo" && button(W.skip, "pomo:skip")));
    return card;
  };
  const weatherCard = () => el("section", { class: "fx-card", id: "fx-weather" },
    el("p", { class: "fx-head" }, el("span", { text: S.place || W.weather })),
    !S.place ? el("p", { class: "fx-note", text: W.nocity })
      : S.sky === "ok" ? el("div", null, el("p", { class: "fx-big", text: S.temp + " °C" }), el("p", { text: S.skyText }))
      : S.sky === "error" ? el("div", null, el("p", { class: "fx-note", text: W.error }), button(W.retry, "weather"))
      : el("p", { class: "fx-note", text: W.busy }),
    el("p", { class: "fx-note", text: W.credit }));

  const drawWidgets = () => {
    const keep = widgets.contains(document.activeElement) && document.activeElement.dataset.id;
    const phase = [W.work, W.short, W.long][S.phase];
    widgets.replaceChildren(...[
      S.weather && weatherCard(),
      S.timer && clockCard("timer", W.timer, !S.countdown.end && S.countdown.left === 0 ? W.done : "", S.countdown, !S.countdown.end && S.countdown.left === 0),
      S.pomodoro && clockCard("pomo", phase, Math.min(S.done + (S.phase === 0 ? 1 : 0), S.cycles) + " / " + S.cycles, S.pomo, false)
    ].filter(Boolean));
    if (keep) { const b = widgets.querySelector('[data-id="' + keep + '"]') || widgets.querySelector("#fx-" + keep.split(":")[0] + " button"); if (b) b.focus(); }
  };

  const toggle = (key, label, on) => el("label", null, el("span", { text: label }), el("input", { type: "checkbox", "data-id": key, onchange: e => post("set:" + key + ":" + (e.target.checked ? 1 : 0)), ...(on ? { checked: "" } : {}) }));
  const range = (key, label, max) => el("label", null, el("span", { text: label }), el("input", {
    type: "range", min: 0, max, value: S[key], "data-id": key,
    oninput: e => { S[key] = +e.target.value; drawWall(); }, onchange: e => post("set:" + key + ":" + e.target.value)
  }));
  const hms = (key, label) => {
    const parts = [Math.floor(S[key] / 3600), Math.floor(S[key] / 60) % 60, S[key] % 60];
    const boxes = parts.map((v, i) => el("input", { type: "number", min: 0, max: i ? 59 : 99, value: v, "data-id": key + i, "aria-label": label + " " + [W.h, W.m, W.s][i], title: [W.h, W.m, W.s][i] }));
    const send = () => { const t = boxes.reduce((a, b) => a * 60 + Math.max(0, Math.floor(+b.value || 0)), 0); if (t > 0) post("set:" + key + ":" + Math.min(t, 359999)); };
    boxes.forEach(b => b.onchange = send);
    return el("label", null, el("span", { text: label }), el("span", { class: "fx-row" }, ...boxes));
  };
  const drawPanel = () => {
    const keep = panel.contains(document.activeElement) && document.activeElement.dataset.id;
    const typed = panel.querySelector("#fx-city"), city = typed ? typed.value : "", top = panel.scrollTop;
    const input = el("input", { type: "text", id: "fx-city", "data-id": "city", placeholder: W.city, "aria-label": W.city, maxlength: 80, value: city });
    const search = () => { const v = input.value.trim(); if (v.length > 1) post("city:" + v); };
    input.onkeydown = e => { if (e.key === "Enter") search(); };
    panel.setAttribute("aria-label", W.title);
    panel.replaceChildren(...[
      el("div", { class: "fx-head" }, el("h2", { text: W.title }), el("button", { type: "button", text: "✕", "aria-label": W.close, onclick: () => show(false) })),
      !S.private && el("h3", { text: W.wallpaper }),
      !S.private && el("div", { class: "fx-row" }, button(W.choose, "pick"), S.hasWallpaper && button(W.remove, "remove")),
      S.message && el("p", { class: "fx-note", role: "alert", text: S.message }),
      S.hasWallpaper && range("dim", W.dim, 90),
      S.hasWallpaper && range("blur", W.blur, 40),
      el("h3", { text: W.widgets }),
      !S.private && toggle("weather", W.weather, S.weather),
      S.weather && el("div", { class: "fx-row" }, input, el("button", { type: "button", text: W.search, onclick: search, "data-id": "search" })),
      S.weather && S.found === "busy" && el("p", { class: "fx-note", text: W.busy }),
      S.weather && (S.found === "none" || S.found === "error") && el("p", { class: "fx-note", role: "alert", text: S.found === "none" ? W.none : W.error }),
      S.weather && el("div", { id: "fx-places" }, ...S.places.map((p, i) => button(p[1] ? p[0] + " — " + p[1] : p[0], "place:" + i))),
      toggle("timer", W.timer, S.timer),
      S.timer && hms("duration", W.duration),
      toggle("pomodoro", W.pomodoro, S.pomodoro),
      S.pomodoro && hms("work", W.work),
      S.pomodoro && hms("short", W.short),
      S.pomodoro && hms("long", W.long),
      S.pomodoro && el("label", null, el("span", { text: W.cycles }), el("input", { type: "number", min: 1, max: 12, value: S.cycles, "data-id": "cycles", onchange: e => post("set:cycles:" + e.target.value) })),
      S.pomodoro && toggle("auto", W.auto, S.auto)
    ].filter(Boolean));
    panel.scrollTop = top;
    if (keep) { const f = panel.querySelector('[data-id="' + keep + '"]'); if (f) f.focus(); }
  };

  const drawWall = () => {
    if (!wall) return;
    const b = S.blur;   // the picture overflows by twice the blur, so its edges never fade into the background
    Object.assign(wallImg.style, { left: -2 * b + "px", top: -2 * b + "px", width: "calc(100% + " + 4 * b + "px)", height: "calc(100% + " + 4 * b + "px)", filter: b ? "blur(" + b + "px)" : "none" });
    wall.lastChild.style.opacity = S.dim / 100;
  };

  const run = () => {
    clearTimeout(tick);
    if (document.hidden || !S) return;
    let next = 0;
    for (const [which, c, on] of [["timer", S.countdown, S.timer], ["pomo", S.pomo, S.pomodoro]]) {
      if (!on || !c.end) continue;
      const p = widgets.querySelector('[data-clock="' + which + '"]'), ms = left(c);
      if (p) p.textContent = clockText(ms);
      if (ms > 0) { const to = ms % 1000 || 1000; next = next ? Math.min(next, to) : to; }   // at the second's edge
    }
    if (next) tick = setTimeout(run, next + 5);
  };
  document.addEventListener("visibilitychange", run);

  window["_fx" + T] = state => {
    const boot = !!state.words;
    if (boot) {
      W = state.words;
      for (const k in state.theme) document.documentElement.style.setProperty(k, state.theme[k]);
      if (state.font) root.append(el("style", { text: '@font-face{font-family:"Fae Geist";src:url(' + state.font + ')}' }));
      cog.title = W.title; cog.setAttribute("aria-label", W.title);
      if (state.wallpaper && !wall) {
        wallImg = el("img", { src: state.wallpaper, alt: "" });
        wall = el("div", { id: "fx-wall", "aria-hidden": "true" }, wallImg, el("div"));
        document.body.prepend(wall); document.documentElement.classList.add("fx-has-wall");
      }
    }
    if (!W.title) return;
    S = state;
    drawWall(); drawWidgets(); run();
    if (state.open) show(true); else if (open) drawPanel();
  };
  post("ready");
}
