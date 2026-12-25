#pragma once
// Fae's icons, their ONE source: a 20 grid, a 1.6 stroke with round ends, closed shapes filled at 18 %.
// `closed`: filled 18 % and stroked; `line`: stroked only; `solid`: filled only. Drawn at 20 DIP in the bars and menus,
// 18 in buttons, 16 in dense rows. A surface names an icon (« histo »), or hands `FaeIcons::Key("histo")`-style literals
// (« fae:histo ») to the glyph painters that take a `const char*` (Chrome::PathGlyph, PopupKit::GlyphCache, DialogKit).
// The former names (« downloads », « favicon »…) are aliases: see Aliases.
#include "svg-path.h"
#include <d2d1.h>
#include <wincodec.h>
#include <cstring>
#include <cwchar>
#include <map>

namespace NativeChrome::FaeIcons {
inline constexpr float grid = 20, stroke = 1.6f, tint = .18f;
struct Shape { const wchar_t* name; const char *closed, *line, *solid; };
inline constexpr Shape Shapes[] = {
    {L"retour", nullptr, "M16.5 10H4M9 4.5 3.5 10 9 15.5", nullptr},
    {L"suivant", nullptr, "M3.5 10H16M11 4.5l5.5 5.5-5.5 5.5", nullptr},
    {L"recharger", nullptr, "M15.6 7.2A6.25 6.25 0 1 0 16.25 10.5M16.25 3.25v4.25H12", nullptr},
    {L"loupe", "M3.5 8.75a5.25 5.25 0 1 1 10.5 0a5.25 5.25 0 1 1 -10.5 0z", "M12.75 12.75l4 4", nullptr},
    {L"cadenas", "M6 9h8a1.5 1.5 0 0 1 1.5 1.5v4.5a1.5 1.5 0 0 1 -1.5 1.5h-8a1.5 1.5 0 0 1 -1.5 -1.5v-4.5a1.5 1.5 0 0 1 1.5 -1.5z", "M7 9V6.5a3 3 0 0 1 6 0V9", nullptr},
    {L"etoile", "M10 2.9l2.2 4.46 4.9.71-3.55 3.46.84 4.9L10 14.1l-4.4 2.33.84-4.9L2.9 8.07l4.9-.71z", nullptr, nullptr},
    {L"son", "M3 7.75h3L10 4.5v11l-4-3.25H3z", "M12.75 7.5a3.6 3.6 0 0 1 0 5M15 5.25a6.8 6.8 0 0 1 0 9.5", nullptr},
    {L"muet", "M3 7.75h3L10 4.5v11l-4-3.25H3z", "M13 8l4 4M17 8l-4 4", nullptr},
    {L"ext", "M3.5 7.25H7V5.75a2 2 0 0 1 4 0v1.5h3.25V10h.5a2 2 0 0 1 0 4h-.5v2.75H3.5z", nullptr, nullptr},
    {L"plume", "M5.5 14.5c0-7 4.5-11 11-11 0 6.5-4 11-11 11z", "M3 17l8.25-8.25", nullptr},
    {L"histo", "M3.25 10a6.75 6.75 0 1 1 13.5 0a6.75 6.75 0 1 1 -13.5 0z", "M10 6v4.25l2.75 1.75", nullptr},
    {L"tele", nullptr, "M10 3v9M6 8.25l4 4 4-4M3.5 12.75v3.75h13v-3.75", nullptr},
    {L"reg", "M9.5 6a2.5 2.5 0 1 1 5 0a2.5 2.5 0 1 1 -5 0zM5.5 14a2.5 2.5 0 1 1 5 0a2.5 2.5 0 1 1 -5 0z", "M3 6h6.5M14.5 6H17M3 14h2.5M10.5 14H17", nullptr},
    {L"dossier", "M3 5.25A1.25 1.25 0 0 1 4.25 4h3l2 2.25h6.5A1.25 1.25 0 0 1 17 7.5v7.25A1.25 1.25 0 0 1 15.75 16H4.25A1.25 1.25 0 0 1 3 14.75z", nullptr, nullptr},
    {L"pause", nullptr, "M7.25 4.5v11M12.75 4.5v11", nullptr},
    {L"lire", "M6.5 4.25v11.5L15.5 10z", nullptr, nullptr},
    {L"croix", nullptr, "M5 5l10 10M15 5 5 15", nullptr},
    {L"plus", nullptr, "M10 4v12M4 10h12", nullptr},
    {L"moins", nullptr, "M4 10h12", nullptr},
    {L"droite", nullptr, "M7.5 4.5l5.5 5.5-5.5 5.5", nullptr},
    {L"gauche", nullptr, "M12.5 4.5 7 10l5.5 5.5", nullptr},
    {L"bas", nullptr, "M4.5 7.5 10 13l5.5-5.5", nullptr},
    {L"haut", nullptr, "M4.5 12.5 10 7l5.5 5.5", nullptr},
    {L"fenetre", "M4.5 4h11a1.5 1.5 0 0 1 1.5 1.5v9a1.5 1.5 0 0 1 -1.5 1.5h-11a1.5 1.5 0 0 1 -1.5 -1.5v-9a1.5 1.5 0 0 1 1.5 -1.5z", "M3 7.75h14", nullptr},
    {L"oeil", "M2.5 10S5.25 5.25 10 5.25 17.5 10 17.5 10 14.75 14.75 10 14.75 2.5 10 2.5 10z", "M7.75 10a2.25 2.25 0 1 1 4.5 0a2.25 2.25 0 1 1 -4.5 0z", nullptr},
    {L"prive", "M2.5 10S5.25 5.25 10 5.25 17.5 10 17.5 10 14.75 14.75 10 14.75 2.5 10 2.5 10z", "M7.75 10a2.25 2.25 0 1 1 4.5 0a2.25 2.25 0 1 1 -4.5 0zM4.5 16l11-12", nullptr},
    {L"onglet", "M3 16V9h2V5.25A1.25 1.25 0 0 1 6.25 4h6.5A1.25 1.25 0 0 1 14 5.25V9h3v7z", nullptr, nullptr},
    {L"profil", "M7 6.5a3 3 0 1 1 6 0a3 3 0 1 1 -6 0zM3.75 16.5c.4-3.2 2.7-4.75 6.25-4.75s5.85 1.55 6.25 4.75z", nullptr, nullptr},
    {L"cle", "M3.5 13.25a3.25 3.25 0 1 1 6.5 0a3.25 3.25 0 1 1 -6.5 0z", "M9.25 10.75 16.5 3.5M13 7l2.75 2.75", nullptr},
    {L"imprimer", "M6 11.25h8v5.5h-8z", "M6 7V3.5h8V7M6 13.5H3.5V7h13v6.5H14", nullptr},
    {L"epingle", "M7.5 3.5h5l-.5 5 2.5 3h-9l2.5-3z", "M10 11.5V17", nullptr},
    {L"copier", "M8.5 7h6.5a1.5 1.5 0 0 1 1.5 1.5v6.5a1.5 1.5 0 0 1 -1.5 1.5h-6.5a1.5 1.5 0 0 1 -1.5 -1.5v-6.5a1.5 1.5 0 0 1 1.5 -1.5z", "M4.5 13h-.25A.75.75 0 0 1 3.5 12.25v-8a.75.75 0 0 1 .75-.75h8a.75.75 0 0 1 .75.75v.25", nullptr},
    {L"lien", nullptr, "M8 12l4-4M9 5.75l1.6-1.6a3.7 3.7 0 0 1 5.25 5.25L14.25 11M11 14.25l-1.6 1.6a3.7 3.7 0 0 1-5.25-5.25L5.75 9", nullptr},
    {L"globe", "M3.25 10a6.75 6.75 0 1 1 13.5 0a6.75 6.75 0 1 1 -13.5 0z", "M3.25 10h13.5M10 3.25c-3.7 3.75-3.7 9.75 0 13.5 3.7-3.75 3.7-9.75 0-13.5z", nullptr},
    {L"appa", nullptr, "M3.25 10a6.75 6.75 0 1 1 13.5 0a6.75 6.75 0 1 1 -13.5 0z", "M10 3.25a6.75 6.75 0 0 1 0 13.5z"},
    {L"bouclier", "M10 3.25 16 5.5V10c0 3.5-2.25 5.75-6 7-3.75-1.25-6-3.5-6-7V5.5z", nullptr, nullptr},
    {L"maison", "M3.5 9 10 3.5 16.5 9v7.5h-13z", "M8 16.5V12h4v4.5", nullptr},
    {L"vitesse", "M4.75 15.5a7 7 0 1 1 10.5 0z", "M10 11.5l3-3.75", nullptr},
    {L"lieu", "M10 17.25c3.6-3.6 5.25-6.1 5.25-8.6a5.25 5.25 0 0 0-10.5 0c0 2.5 1.65 5 5.25 8.6z", "M8.25 8.5a1.75 1.75 0 1 1 3.5 0a1.75 1.75 0 1 1 -3.5 0z", nullptr},
    {L"micro", "M10 2.75h0a2.5 2.5 0 0 1 2.5 2.5v4a2.5 2.5 0 0 1 -2.5 2.5h-0a2.5 2.5 0 0 1 -2.5 -2.5v-4a2.5 2.5 0 0 1 2.5 -2.5z", "M4.75 9.5a5.25 5.25 0 0 0 10.5 0M10 14.75v2.5", nullptr},
    {L"camera", "M4.25 5.5h7a1.5 1.5 0 0 1 1.5 1.5v6a1.5 1.5 0 0 1 -1.5 1.5h-7a1.5 1.5 0 0 1 -1.5 -1.5v-6a1.5 1.5 0 0 1 1.5 -1.5zM12.75 9l4.5-2.5v7l-4.5-2.5z", nullptr, nullptr},
    {L"cloche", "M4 14c1.25-1.25 1.5-2.5 1.5-5a4.5 4.5 0 0 1 9 0c0 2.500.25 3.75 1.500 5z", "M8.500 16.750h3", nullptr},
    {L"info", "M3.25 10a6.75 6.75 0 1 1 13.5 0a6.75 6.75 0 1 1 -13.5 0z", "M10 9.250v4M10 6.500v.1", nullptr},
    {L"clavier", "M4 5h12a1.5 1.5 0 0 1 1.5 1.5v7a1.5 1.5 0 0 1 -1.5 1.5h-12a1.5 1.5 0 0 1 -1.5 -1.5v-7a1.5 1.5 0 0 1 1.5 -1.5z", "M5.500 8h.1M8.500 8h.1M11.500 8h.1M14.500 8h.1M6.500 12h7", nullptr},
    {L"hermes", "M3.25 10a6.75 6.75 0 1 1 13.5 0a6.75 6.75 0 1 1 -13.5 0z", nullptr, "M7.5 10a2.5 2.5 0 1 1 5 0a2.5 2.5 0 1 1 -5 0z"},
    {L"zoom", "M3.5 8.75a5.25 5.25 0 1 1 10.5 0a5.25 5.25 0 1 1 -10.5 0z", "M12.750 12.750l4 4M8.750 6.500V11M6.500 8.750H11", nullptr},
    {L"ranger", nullptr, "M4 6h12M4 10h12M4 14h7", nullptr},
    {L"ok", nullptr, "M4 10.5l4 4 8.5-9", nullptr},
    {L"etoileplein", nullptr, "M10 2.9l2.2 4.46 4.9.71-3.55 3.46.84 4.9L10 14.1l-4.4 2.33.84-4.9L2.9 8.07l4.9-.71z", "M10 2.9l2.2 4.46 4.9.71-3.55 3.46.84 4.9L10 14.1l-4.4 2.33.84-4.9L2.9 8.07l4.9-.71z"},
    {L"cadenasouvert", "M6 9h8a1.5 1.5 0 0 1 1.5 1.5v4.5a1.5 1.5 0 0 1 -1.5 1.5h-8a1.5 1.5 0 0 1 -1.5 -1.5v-4.5a1.5 1.5 0 0 1 1.5 -1.5z", "M7 9V6.5a3 3 0 0 1 5.9-.75", nullptr},
    {L"corbeille", "M5.25 6.25 6 16.5h8l.75-10.25z", "M3.5 6.25h13M7.75 6V3.75h4.5V6M8.5 9v4.75M11.5 9v4.75", nullptr},
    {L"crayon", "M3.5 16.5l.75-3.75L13 4l3 3-8.750 8.750z", "M11 6l3 3", nullptr},
    {L"alerte", "M10 3.5 17.25 16H2.75z", "M10 8.25v3.5M10 13.900v.1", nullptr},
    {L"fichier", "M5 3.25h6.25L15 7v9.750H5z", "M11 3.500V7.250h3.750", nullptr},
    {L"dossierplus", "M3 5.25A1.25 1.25 0 0 1 4.25 4h3l2 2.25h6.5A1.25 1.25 0 0 1 17 7.5v7.25A1.25 1.25 0 0 1 15.75 16H4.25A1.25 1.25 0 0 1 3 14.75z", "M10 9v4.500M7.750 11.250h4.500", nullptr},
    {L"ouvrir", nullptr, "M11.500 3.750h4.750V8.500M16 4 9.500 10.500M14.500 11.500v4.750h-11v-11h4.750", nullptr},
    {L"suite", nullptr, "M4.750 5l5 5-5 5M10.500 5l5 5-5 5", nullptr},
    {L"cercleok", "M3.25 10a6.75 6.75 0 1 1 13.5 0a6.75 6.75 0 1 1 -13.5 0z", "M7 10.250l2.250 2.250L13.250 8", nullptr},
    {L"cerclebang", "M3.25 10a6.75 6.75 0 1 1 13.5 0a6.75 6.75 0 1 1 -13.5 0z", "M10 6.500v4.250M10 13.250v.1", nullptr},
    {L"minuteur", "M4 11a6 6 0 1 1 12 0a6 6 0 1 1 -12 0z", "M10 8v3.250l2 1.250M8 2.750h4", nullptr},
    {L"fleche", nullptr, "M10 3.500v13M4.750 11.250 10 16.500l5.250-5.250", nullptr},
    {L"signet", "M5.500 3.500h9V16.500L10 13.250 5.500 16.500z", nullptr, nullptr},
    {L"ecran", "M4.5 4.5h11a1.5 1.5 0 0 1 1.5 1.5v8a1.5 1.5 0 0 1 -1.5 1.5h-11a1.5 1.5 0 0 1 -1.5 -1.5v-8a1.5 1.5 0 0 1 1.5 -1.5z", "M7 17.750h6", nullptr},
    {L"cote", "M4.5 4.5h11a1.5 1.5 0 0 1 1.5 1.5v8a1.5 1.5 0 0 1 -1.5 1.5h-11a1.5 1.5 0 0 1 -1.5 -1.5v-8a1.5 1.5 0 0 1 1.5 -1.5z", "M10 4.500v11", nullptr},
    {L"dessus", "M4.5 4.5h11a1.5 1.5 0 0 1 1.5 1.5v8a1.5 1.5 0 0 1 -1.5 1.5h-11a1.5 1.5 0 0 1 -1.5 -1.5v-8a1.5 1.5 0 0 1 1.5 -1.5z", "M3 10h14", nullptr},
    {L"image", "M4.5 4.5h11a1.5 1.5 0 0 1 1.5 1.5v8a1.5 1.5 0 0 1 -1.5 1.5h-11a1.5 1.5 0 0 1 -1.5 -1.5v-8a1.5 1.5 0 0 1 1.5 -1.5z", "M3.500 13.500l4-4 3 3 2-2 4 4", nullptr},
    {L"plein", nullptr, "M3.500 7.500v-4h4M12.500 3.500h4v4M16.500 12.500v4h-4M7.500 16.500h-4v-4", nullptr},
    {L"texte", nullptr, "M4 5.500V4h12v1.500M10 4v12M8 16h4", nullptr},
    {L"coller", "M6 4.5h8a1.5 1.5 0 0 1 1.5 1.5v9.5a1.5 1.5 0 0 1 -1.5 1.5h-8a1.5 1.5 0 0 1 -1.5 -1.5v-9.5a1.5 1.5 0 0 1 1.5 -1.5z", "M7.750 3h4.500v3h-4.500z", nullptr},
    {L"ciseaux", "M3.25 14.5a2.25 2.25 0 1 1 4.5 0a2.25 2.25 0 1 1 -4.5 0zM12.25 14.5a2.25 2.25 0 1 1 4.5 0a2.25 2.25 0 1 1 -4.5 0z", "M6.750 12.600 14 3M13.250 12.600 6 3", nullptr},
    {L"annuler", nullptr, "M7 4 3.500 7.500 7 11M3.750 7.500H12a4.250 4.250 0 0 1 0 8.500H7", nullptr},
    {L"code", nullptr, "M6.500 5.500l-4 4.500 4 4.500M13.500 5.500l4 4.500-4 4.500M11.250 4 8.750 16", nullptr},
    {L"livre", "M10 6C8.500 4.750 6.250 4.250 3.250 4.500v10.500c3-.250 5.250.250 6.750 1.500 1.500-1.250 3.750-1.750 6.750-1.500V4.500C13.750 4.250 11.500 4.750 10 6z", "M10 6v10.500", nullptr},
    {L"trois", nullptr, nullptr, "M4.750 8.500a1.500 1.500 0 1 0 0 3 1.500 1.500 0 0 0 0-3zM10 8.500a1.500 1.500 0 1 0 0 3 1.500 1.500 0 0 0 0-3zM15.250 8.500a1.500 1.500 0 1 0 0 3 1.500 1.500 0 0 0 0-3z"},
};
struct Alias { const wchar_t *from, *to; };
inline constexpr Alias Aliases[] = {
    {L"back", L"retour"}, {L"back-mask", L"retour"}, {L"forward", L"suivant"}, {L"reload", L"recharger"}, {L"reload-mask", L"recharger"}, {L"retry", L"recharger"},
    {L"search", L"loupe"}, {L"search-mask", L"loupe"}, {L"lock", L"cadenas"}, {L"lock-open", L"cadenasouvert"}, {L"star", L"etoile"}, {L"star-fill", L"etoileplein"},
    {L"downloads", L"tele"}, {L"downloads-mask", L"tele"}, {L"history", L"histo"}, {L"settings", L"reg"}, {L"folder", L"dossier"}, {L"folder-closed", L"dossier"},
    {L"folder-plus", L"dossierplus"}, {L"pause", L"pause"}, {L"detail-pause", L"pause"}, {L"resume", L"lire"}, {L"tab-close", L"croix"}, {L"detail-close", L"croix"},
    {L"caret", L"bas"}, {L"overflow", L"suite"}, {L"open", L"ouvrir"}, {L"open-out", L"ouvrir"}, {L"copy", L"copier"}, {L"check", L"ok"}, {L"check-circle", L"cercleok"},
    {L"danger", L"cerclebang"}, {L"warning", L"alerte"}, {L"edit", L"crayon"}, {L"eye-mask", L"oeil"}, {L"favicon", L"globe"}, {L"favicon-mask", L"globe"},
    {L"file", L"fichier"}, {L"home-mask", L"maison"}, {L"private", L"prive"}, {L"shield-mask", L"bouclier"}, {L"tabs", L"onglet"}, {L"tabs-mask", L"onglet"},
    {L"timer", L"minuteur"}, {L"trash", L"corbeille"}, {L"bookmarks", L"signet"}, {L"arrow-down", L"fleche"}, {L"close", L"croix"}, {L"close-mask", L"croix"},
};
inline const Shape* Find(const wchar_t* name) {
    if (!name) return nullptr;
    for (const auto& a : Aliases) if (!std::wcscmp(a.from, name)) { name = a.to; break; }
    for (const auto& s : Shapes) if (!std::wcscmp(s.name, name)) return &s;
    return nullptr;
}
// « fae:histo »: an icon handed to a painter of `const char*` glyphs; null for path data and for the logo's key.
inline const Shape* OfKey(const char* d) {
    if (!d || std::strncmp(d, "fae:", 4)) return nullptr;
    wchar_t name[24]{}; for (int i = 0; i < 23 && d[4 + i]; ++i) name[i] = static_cast<wchar_t>(d[4 + i]);
    return Find(name);
}

struct Geometry { ID2D1PathGeometry *closed = nullptr, *line = nullptr, *solid = nullptr; };
inline ID2D1StrokeStyle* RoundStroke(ID2D1Factory* factory) {
    static ID2D1Factory* owner = nullptr; static ID2D1StrokeStyle* style = nullptr;
    if (owner != factory) { if (style) style->Release(); style = nullptr; owner = factory;
        factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND), nullptr, 0, &style); }
    return style;
}
// The icon in a `size` DIP square centred in `box`, straight into `t` (vector). `weight`: the stroke, on the 20 grid.
inline void Draw(ID2D1RenderTarget* t, ID2D1Factory* factory, ID2D1SolidColorBrush* brush, const Shape& s, D2D1_RECT_F box, float size, D2D1_COLOR_F color, float weight = stroke) {
    if (!t || !factory || !brush || size <= 0 || color.a <= 0) return;
    static ID2D1Factory* owner = nullptr; static std::map<const Shape*, Geometry> shapes;   // UI thread; the process has one factory
    if (owner != factory) { for (auto& g : shapes) for (auto* p : {g.second.closed, g.second.line, g.second.solid}) if (p) p->Release(); shapes.clear(); owner = factory; }
    auto it = shapes.find(&s);
    if (it == shapes.end()) it = shapes.emplace(&s, Geometry{DialogKit::SvgGeometry(factory, s.closed), DialogKit::SvgGeometry(factory, s.line), DialogKit::SvgGeometry(factory, s.solid)}).first;
    const auto& g = it->second; const float k = size / grid;
    D2D1_MATRIX_3X2_F old; t->GetTransform(&old);
    t->SetTransform(D2D1::Matrix3x2F::Scale(k, k) * D2D1::Matrix3x2F::Translation((box.left + box.right - size) / 2, (box.top + box.bottom - size) / 2) * old);
    auto* round = RoundStroke(factory);
    if (g.closed) { auto c = color; c.a *= tint; brush->SetColor(c); t->FillGeometry(g.closed, brush); }
    brush->SetColor(color);
    if (g.solid) t->FillGeometry(g.solid, brush);
    if (g.closed) t->DrawGeometry(g.closed, brush, weight, round);
    if (g.line) t->DrawGeometry(g.line, brush, weight, round);
    t->SetTransform(old);
}
// The same as a white `px` square mask for `t`, rasterised once in software: a surface that shows it again fills the mask
// with a colour, and never tessellates a path on the graphics card.
inline ID2D1Bitmap* Mask(ID2D1RenderTarget* t, ID2D1Factory* factory, IWICImagingFactory* wic, const Shape& s, UINT px) {
    if (!t || !factory || !wic || !px || px > 512) return nullptr;
    IWICBitmap* image = nullptr; ID2D1RenderTarget* soft = nullptr; ID2D1SolidColorBrush* white = nullptr; ID2D1Bitmap* out = nullptr;
    if (SUCCEEDED(wic->CreateBitmap(px, px, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &image)) &&
        SUCCEEDED(factory->CreateWicBitmapRenderTarget(image, D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96), &soft)) &&
        SUCCEEDED(soft->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &white))) {
        const float side = static_cast<float>(px); soft->BeginDraw(); soft->Clear(D2D1::ColorF(0, 0, 0, 0));
        Draw(soft, factory, white, s, {0, 0, side, side}, side, D2D1::ColorF(1, 1, 1, 1));
        if (SUCCEEDED(soft->EndDraw())) t->CreateBitmapFromWicBitmap(image, nullptr, &out);
    }
    if (white) white->Release();
    if (soft) soft->Release();
    if (image) image->Release();
    return out;
}
}  // namespace NativeChrome::FaeIcons
