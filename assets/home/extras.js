T => {
  "use strict";
  // Draws what Fae says (window._fx<token>) and posts what the person does. No state of its own but the sheet; a
  // timeout only while a clock runs on a visible page.
  const post = m => window.chrome && chrome.webview && chrome.webview.postMessage("fae-home:" + T + ":x:" + m);
  let S = null, W = {}, wall = null, wallImg = null, tick = 0, open = false;
  const el = (tag, attrs, ...kids) => {
    const e = document.createElement(tag);
    for (const k in attrs || {}) { if (k.startsWith("on")) e[k] = attrs[k]; else if (k === "text") e.textContent = attrs[k]; else if (attrs[k] !== false) e.setAttribute(k, attrs[k]); }
    e.append(...kids.filter(Boolean)); return e;
  };
  const svg = (d, stroke) => {
    const ns = "http://www.w3.org/2000/svg", s = document.createElementNS(ns, "svg"), p = document.createElementNS(ns, "path");
    s.setAttribute("viewBox", stroke === 2 ? "0 0 24 24" : "0 0 16 16"); s.setAttribute("aria-hidden", "true"); p.setAttribute("d", d);
    if (stroke === 1) { p.style.fill = "none"; p.style.stroke = "currentColor"; p.style.strokeWidth = 1.4; }
    s.append(p); return s;
  };
  const ICONS = { start: "M4 2.5v11l9-5.5z", pause: "M4 3h3v10H4zM9 3h3v10H9z", skip: "M3 3v10l7-5zM11 3h2v10h-2z", reset: "M3 8a5 5 0 1 0 1.5-3.5M3 2.5V5h2.5" };
  const COG = "M12 15.2a3.2 3.2 0 1 0 0-6.4 3.2 3.2 0 0 0 0 6.4zM19 12a7 7 0 0 0-.1-1.2l2-1.5-2-3.4-2.3 1a7 7 0 0 0-2-1.2L14.3 3h-4.6l-.3 2.7a7 7 0 0 0-2 1.2l-2.3-1-2 3.4 2 1.5a7 7 0 0 0 0 2.4l-2 1.5 2 3.4 2.3-1a7 7 0 0 0 2 1.2l.3 2.7h4.6l.3-2.7a7 7 0 0 0 2-1.2l2.3 1 2-3.4-2-1.5c.1-.4.1-.8.1-1.2z";
  const root = el("div", { id: "fx" }), widgets = el("div", { id: "fx-widgets" }), panel = el("div", { id: "fx-panel", role: "dialog", hidden: "" });
  const live = el("p", { class: "fx-sr", "aria-live": "polite" });
  const cog = el("button", { id: "fx-cog", type: "button" }); cog.append(svg(COG, 2));
  cog.onclick = e => show(true, e.detail === 0);
  root.append(widgets, cog, panel, live);
  // ASCII focuses its search field on any click of its canvas and types into it: the extras keep their own.
  for (const k of ["pointerdown", "keydown"]) root.addEventListener(k, e => e.stopPropagation());
  addEventListener("keydown", e => { if (e.key === "Escape" && open) { e.preventDefault(); show(false); cog.focus(); } }, true);
  document.body.append(root);
  // The page's search field opens the address field's own list (tabs, bookmarks, history, actions): Fae draws it under
  // the field, which keeps the keyboard. Enter is the form's own submit: Fae knows which row is lit.
  const q = document.getElementById("q"), box = q && (q.form || q); let listed = false;
  const unlist = () => { if (listed) { listed = false; post("unlist"); } };
  if (q) {
    q.addEventListener("input", () => {
      if (!q.value.trim() || q.value.length > 2048) return unlist();
      const r = box.getBoundingClientRect(), k = devicePixelRatio; listed = true;
      post("list:" + [r.left, r.top, r.right, r.bottom].map(v => Math.round(v * k)).join(",") + ":" + q.value);
    });
    q.addEventListener("keydown", e => {
      if (!listed || e.isComposing) return;
      if (e.key === "ArrowDown" || e.key === "ArrowUp") { e.preventDefault(); post("move:" + (e.key === "ArrowDown" ? 1 : -1)); }
      else if (e.key === "Escape") { e.preventDefault(); unlist(); }
    });
    q.addEventListener("blur", unlist); addEventListener("resize", unlist);
  }

  // The slab keeps to the right of what the page centres (search field, clock, dock). No room there: a strip under it,
  // whose height the page leaves free (--fx-reserve: extras.css for « Calme », layout() for the ASCII drawing).
  const SLAB = 288 + 24 + 16, SHEET = 420;
  let reserve = 0;
  const place = () => {
    const centre = [...document.querySelectorAll(".recherche,.search,.clock,.dock")], some = widgets.childElementCount > 0;
    const strip = some && centre.length > 0 && innerWidth / 2 + Math.max(...centre.map(e => e.offsetWidth)) / 2 > innerWidth - SLAB - (open ? SHEET : 0);
    const page = document.documentElement;
    root.classList.toggle("fx-strip", strip); page.classList.toggle("fx-has-slab", some && !strip);
    const height = strip && widgets.offsetHeight ? widgets.offsetHeight + 16 : 0;
    if (height === reserve) return;
    reserve = height; page.classList.toggle("fx-has-strip", height > 0); page.style.setProperty("--fx-reserve", height + "px");
    dispatchEvent(new Event("resize"));   // the drawing lays itself out again
  };
  addEventListener("resize", place);
  const sized = new ResizeObserver(place);
  for (const e of document.querySelectorAll(".recherche,.search,.clock,.dock")) sized.observe(e);

  const show = (on, keyboard, target) => {
    open = on; panel.hidden = !on; root.classList.toggle("fx-open", on); cog.setAttribute("aria-expanded", on); place();
    if (!on) return;
    panel.classList.toggle("fx-instant", !!keyboard || !!(S && S.reduce));
    drawPanel(); const f = (target && panel.querySelector(target)) || panel.querySelector("#fx-close"); if (f) f.focus();
  };
  const clockText = ms => { const s = Math.ceil(ms / 1000), h = Math.floor(s / 3600), p = n => String(n).padStart(2, "0"); return (h ? h + ":" : "") + p(Math.floor(s / 60) % 60) + ":" + p(s % 60); };
  const left = c => c.end ? Math.max(0, c.end - Date.now()) : c.left;
  const ended = s => !s.countdown.end && s.countdown.left === 0;
  const icon = (what, message) => el("button", { type: "button", class: "fx-icon", "aria-label": W[what], title: W[what], onclick: () => post(message), "data-id": message }, svg(ICONS[what], what === "reset" ? 1 : 0));
  const button = (text, message) => el("button", { type: "button", text, onclick: () => post(message), "data-id": message });
  const cell = (id, name, note, ...body) => el("section", { class: "fx-cell", id: "fx-" + id },
    el("p", { class: "fx-name" }, el("span", { text: name }), el("span", { text: note || "" })), ...body);

  const clockCell = (which, name, note, c, total, over) => {
    const ms = left(c), started = c.end || ms < total;
    return cell(which, name, note,
      el("div", { class: "fx-figure" },
        el("p", { class: "fx-big", text: clockText(ms), "data-clock": which, "data-total": total, role: "timer", "aria-live": "off" }),
        el("div", { class: "fx-buttons" },
          c.end ? icon("pause", which + ":pause") : icon("start", which + ":start"),
          icon("reset", which + ":reset"),
          which === "pomo" && icon("skip", "pomo:skip"))),
      over && el("p", { class: "fx-detail", text: W.done }),
      started && el("div", { class: "fx-progress" + (!c.end && !over ? " fx-paused" : ""), style: "width:" + 100 * (1 - ms / total) + "%" }));
  };
  const weatherCell = () => {
    const known = S.temp !== undefined;
    return cell("weather", S.place || W.weather, known && S.sky === "error" ? S.at : "",
      !S.place ? el("div", { class: "fx-figure" }, el("p", { class: "fx-detail", text: W.nocity }),
          el("button", { type: "button", text: W.pick, "data-id": "choose-city", onclick: e => show(true, e.detail === 0, "#fx-city") }))
        : known ? el("div", null, el("p", { class: "fx-big", text: S.temp + " °C" }), el("p", { class: "fx-detail", text: S.skyText }))
        : S.sky === "error" ? el("div", null, el("p", { class: "fx-detail", text: W.error }), button(W.retry, "weather"))
        : el("p", { class: "fx-detail", text: W.busy }));
  };

  const drawWidgets = () => {
    const keep = widgets.contains(document.activeElement) && document.activeElement.dataset.id;
    widgets.replaceChildren(...[
      S.weather && weatherCell(),
      S.timer && clockCell("timer", W.timer, "", S.countdown, S.duration * 1000, ended(S)),
      S.pomodoro && clockCell("pomo", [W.work, W.short, W.long][S.phase], Math.min(S.done + (S.phase === 0 ? 1 : 0), S.cycles) + " / " + S.cycles,
        S.pomo, [S.work, S.short, S.long][S.phase] * 1000, false)
    ].filter(Boolean));
    place();
    if (keep) { const cellId = keep.split(":")[0]; const b = widgets.querySelector('[data-id="' + keep + '"]') || widgets.querySelector("#fx-" + cellId + " button"); if (b) b.focus(); }
  };

  const check = (key, label, on) => el("input", { type: "checkbox", role: "switch", "aria-label": label, "data-id": key, checked: on, onchange: e => post("set:" + key + ":" + (e.target.checked ? 1 : 0)) });
  const slider = (key, label, max, step, unit) => {
    const value = el("span", { class: "fx-value", text: S[key] + unit });
    return el("label", null, el("span", { text: label }), el("input", {
      type: "range", min: 0, max, step, value: S[key], "data-id": key,
      oninput: e => { S[key] = +e.target.value; value.textContent = S[key] + unit; drawWall(); }, onchange: e => post("set:" + key + ":" + e.target.value)
    }), value);
  };
  // A box that is not a whole number in its range is marked and nothing is sent: the last valid value stays.
  const whole = (box, max) => { const ok = /^\d+$/.test(box.value) && +box.value <= max; box.classList.toggle("fx-bad", !ok); return ok; };
  const hms = (key, label) => {
    const parts = [Math.floor(S[key] / 3600), Math.floor(S[key] / 60) % 60, S[key] % 60];
    const boxes = parts.map((v, i) => el("input", { type: "number", min: 0, max: i ? 59 : 99, value: v, "data-id": key + i, "aria-label": label + " " + [W.h, W.m, W.s][i], title: [W.h, W.m, W.s][i] }));
    boxes.forEach(b => b.onchange = () => {
      if (!boxes.map((x, i) => whole(x, i ? 59 : 99)).every(Boolean)) return;
      const t = boxes.reduce((a, x) => a * 60 + +x.value, 0);
      if (t > 0) post("set:" + key + ":" + t); else b.classList.add("fx-bad");
    });
    return el("div", { class: "fx-line" }, el("span", { text: label }), el("span", { class: "fx-times" }, ...boxes));
  };
  const section = (name, control, ...rows) => el("section", null, el("div", { class: "fx-line" }, el("h3", { text: name }), control), ...rows);
  const drawPanel = () => {
    const keep = panel.contains(document.activeElement) && document.activeElement.dataset.id;
    const typed = panel.querySelector("#fx-city"), city = typed ? typed.value : "", top = panel.scrollTop;
    const input = el("input", { type: "text", id: "fx-city", "data-id": "city", placeholder: W.city, "aria-label": W.city, maxlength: 80, value: city });
    const search = () => { const v = input.value.trim(); if (v.length > 1) post("city:" + v); };
    input.onkeydown = e => { if (e.key === "Enter") search(); };
    panel.setAttribute("aria-label", W.sheet);
    panel.replaceChildren(...[
      el("header", null, el("h2", { text: W.sheet }), el("button", { type: "button", id: "fx-close", text: "✕", "aria-label": W.close, title: W.close, "data-id": "close", onclick: () => { show(false); cog.focus(); } })),
      !S.private && section(W.wallpaper, null,
        el("div", { class: "fx-buttons" }, button(W.choose, "pick"), S.hasWallpaper && button(W.remove, "remove")),
        S.message && el("p", { class: "fx-alert", role: "alert", text: S.message }),
        S.hasWallpaper && slider("dim", W.dim, 80, 5, " %"),
        S.hasWallpaper && slider("blur", W.blur, 40, 2, " px")),
      !S.private && section(W.weather, check("weather", W.weather, S.weather),
        S.weather && el("div", { class: "fx-line" }, input, el("button", { type: "button", text: W.search, onclick: search, "data-id": "search" })),
        S.weather && S.found === "busy" && el("p", { class: "fx-detail", text: W.busy }),
        S.weather && (S.found === "none" || S.found === "error") && el("p", { class: "fx-alert", role: "alert", text: S.found === "none" ? W.none : W.error }),
        S.weather && el("div", { id: "fx-places" }, ...S.places.map((p, i) => button(p[1] ? p[0] + " — " + p[1] : p[0], "place:" + i))),
        S.weather && el("p", { class: "fx-credit", text: W.credit })),
      section(W.timer, check("timer", W.timer, S.timer), S.timer && hms("duration", W.duration)),
      section(W.pomodoro, check("pomodoro", W.pomodoro, S.pomodoro),
        ...(S.pomodoro ? [hms("work", W.work), hms("short", W.short), hms("long", W.long),
          el("label", null, el("span", { text: W.cycles }), el("input", { type: "number", min: 1, max: 12, value: S.cycles, "data-id": "cycles", onchange: e => { if (whole(e.target, 12) && +e.target.value > 0) post("set:cycles:" + e.target.value); else e.target.classList.add("fx-bad"); } })),
          el("label", null, el("span", { text: W.auto }), check("auto", W.auto, S.auto))] : []))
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
      if (p) { p.textContent = clockText(ms); const bar = p.closest("section").querySelector(".fx-progress"); if (bar) bar.style.width = 100 * (1 - ms / p.dataset.total) + "%"; }
      if (ms > 0) { const to = ms % 1000 || 1000; next = next ? Math.min(next, to) : to; }   // at the second's edge
    }
    if (next) tick = setTimeout(run, next + 5);
  };
  document.addEventListener("visibilitychange", run);

  window["_fx" + T] = state => {
    if (state.words) {   // once per document
      W = state.words;
      for (const k in state.theme) document.documentElement.style.setProperty(k, state.theme[k]);
      if (state.font) root.append(el("style", { text: '@font-face{font-family:"Fae Geist";src:url(' + state.font + ')}' }));
      cog.title = W.sheet; cog.setAttribute("aria-label", W.sheet);
      if (state.wallpaper && !wall) {
        wallImg = el("img", { src: state.wallpaper, alt: "" });
        wall = el("div", { id: "fx-wall", "aria-hidden": "true" }, wallImg, el("div"));
        document.body.prepend(wall); document.documentElement.classList.add("fx-has-wall");
      }
    }
    if (!W.sheet) return;
    // Only the end of a clock is announced, never its seconds.
    if (S && ended(state) && !ended(S)) live.textContent = W.done;
    else if (S && S.pomo.end && state.phase !== S.phase && left(S.pomo) < 1500) live.textContent = [W.work, W.short, W.long][state.phase];
    S = state;
    drawWall(); drawWidgets(); run();
    if (state.open) show(true); else if (open) drawPanel();
  };
  post("ready");
}
