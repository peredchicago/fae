#pragma once
// Panneau latéral, variante A finale (#127
// planches « A finale 01 » à « 16 »). One column on the left replaces the tab row
// and the toolbar: profile, Back / Forward / Reload, the fold button, the address, the bookmarks grid, the tabs and
// the tools that open the real drawers. Two modes, complete (248) and compact (56, icons only).
// Pure C++17 (no Win32): the design values, the geometry both modes share with the hit test, the page box, the drawers'
// top, the fold animation and the hover-to-open timer. Unit-tested in tests/sidebar_test.cpp; drawn by Chrome
// (src/chrome.h, BuildSidebar / PaintSidebar), bound to the window in src/main.cpp (section « Panneau latéral »).
#include <algorithm>
#include <cmath>
#include <vector>

namespace NativeChrome { namespace Sidebar {

struct Box {
    float left = 0, top = 0, right = 0, bottom = 0;
    float Width() const { return right - left; }
    float Height() const { return bottom - top; }
    bool Empty() const { return right <= left || bottom <= top; }
    bool Contains(float x, float y) const { return x >= left && x < right && y >= top && y < bottom; }
};
inline Box Centered(float cx, float cy, float w, float h) { return {cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2}; }

enum class Mode { Complete, Compact };

// ---- design values (DIP) -------------------------------------------------------------------------------------
// Page zone (01 « Zone page », retouched): 4 on its right and bottom (the page's inset is 4 everywhere, and
// 4 before an open drawer). « Barre fenêtre »: 40 high in the complete layout, 32 in the compact one (« Favoris ·
// fenêtre étroite »); the window buttons 32 x 28, 4 apart, 2 inside the zone's 4,
// glyph 12 drawn with a 1.8 / 24 stroke in white 70 % (#FFFFFFB3). « Page web »: the page, its four corners 8.
namespace Zone {
inline constexpr float inset = 4, bar = 40, compactBar = 32, buttonW = 32, buttonH = 28, buttonGap = 4, buttonRight = inset + 2;
inline constexpr float glyph = 12, glyphStroke = 1.8f * glyph / 24, glyphAlpha = 0xB3 / 255.f; inline constexpr Design::Radius::Corner pageRadius{8};
// Docked drawers start at the page's level, right under the window bar: 40 in the complete layout (07 « Tiroir »),
// 32 in the compact one (24 nov.: design 11's 25 put « Historique » against the bar; the drawer keeps its own padding).
inline constexpr float drawerTop = 40, compactDrawerTop = compactBar;
}
// Complete column (01 « Panneau »): 248, padding 8, gap 10.
namespace Complete {
inline constexpr float essential = 48, essentialGap = 6;   // the pinned tiles
inline constexpr float width = 248, pad = 8, gap = 10;
// « Haut »: 32 high, gap 6: profile 32, the Back / Forward pair, Reload, a
// spacer, the fold button 28 (radius 6, glyph 16 white 70 %).
inline constexpr float row = 32, rowGap = 6, toggle = 28;
// « Adresse »: 32 high, #FFFFFF14, radius 6, padding 8, gap 6: lock 14, text 16/20 -0.01 em
// Copy 14, star 14, glyphs white 50 %.
inline constexpr float address = 32, addressPad = 8, addressGap = 6, addressGlyph = 14, addressFont = 16;
// Bookmarks grid, variant B: tiles 40
// high, radius 8, #FFFFFF0A (hover #FFFFFF14), gap 6, as many columns as keep a tile about 42 wide (5 in 232, 6 in 284,
// 7 in 344); favicon 18, a folder's glyph 16 white 70 %. The tiles share the row edge to edge (flex 1, basis 0)
// within the address field's margins; fewer bookmarks than a row holds share it too (3 in 232: 73.3 each; 25 nov.,
// « like Dia »); a last row that is not full shares the whole width too (26 nov.: 6 at 4 per row = 4, then 2 of
// half the width; it kept the rows' width on the left before). Same gap, same height (GridCell). Folded: two rows, then the 24 DIP
// row « Tous les favoris (N) » with a caret (padding 6, gap 6, 13/16 white 50 %, caret 12 white 50 %) when
// there are more. Unfolded: up to 5 rows (224) in a viewport that scrolls (a 32 DIP canvas fade at its bottom, a 3 DIP #FFFFFF33 bar radius 2 at its
// right, 4 from its top), then the row « Réduire » (caret up); the tabs keep at least half the height.
inline constexpr float tile = 40, tileGap = 6, tileNominal = 41.6f, toggleRow = 24, togglePad = 6, toggleFont = 13, toggleGlyph = 12;
inline constexpr int foldedRows = 2, openRows = 5;
inline constexpr float fade = 32, barWidth = 3, barInset = 4, barAlpha = 0x33 / 255.f;
// « Gérer les favoris  Ctrl+Maj+O » under the unfolded grid
// 6 under « Réduire », 28 high, #242424, radius 6, padding 6, gap 6: folder 14 #B3B3B3, label 13/16 #E6E6E6,
// the shortcut 12/16 #808080 on the right. It opens the Bookmarks drawer (Ctrl+Maj+O).
inline constexpr float manage = 28, managePad = 6, manageGap = 6, manageIcon = 14, manageFont = 13, manageKeyFont = 12;
// « Onglets »: a 1 DIP #FFFFFF0F line 4 in from each side and 8 above the rows; rows 32, radius 6,
// padding 8 (4 on the right with the close button), gap 8, favicon 16, title 14/18; 2 between rows.
inline constexpr float lineInset = 4, lineAfter = 8, tabRow = 32, tabGap = 2, tabPad = 8, tabIconGap = 8, favicon = 16;
inline constexpr float close = 24, closePadRight = 4, closeGlyph = 12;
// « Outils (tiroirs) »: a 1 DIP #FFFFFF0F top border, padding-top 8, buttons 32 high sharing the width, gap 2.
inline constexpr float toolsLead = 1 + 8, tool = 32, toolGap = 2;
// « Onglets » 18 (valeurs-onglets-panneau.md, Designer 16/12): in a short window the folded grid shows 2, then 1, then
// no row of tiles, so that the tabs keep 3 whole rows over the list's 24 DIP fade: 137 from the line above them
// (1 + 8 + 2 + 3 x 34 - 2 + 2 + 24), 126 without it (no row of tiles: the line goes, its 11 DIP back to the tabs). A row
// comes back 8 DIP above the height it left at (hysteresis). One set of thresholds whatever the number of bookmarks:
// a row of tiles is counted with « Tous les favoris (N) » under it (248 wide, 4 tools: 2 rows from 414, 1 from 368).
inline constexpr int keepRows = 3;
inline constexpr float listFade = 24, foldHysteresis = 8;
inline constexpr float keepWithLine = 1 + lineAfter + tabGap + keepRows * (tabRow + tabGap) - tabGap + tabGap + listFade;   // 137
inline constexpr float keepWithoutLine = keepRows * (tabRow + tabGap) - tabGap + tabGap + listFade;                         // 126
}
// Compact column (reference « Favoris · fenêtre étroite », the retouch, pasted on 02, 03, 10, 11, 12,
// « compact, 40 »): 40 wide, padding 4, gap 12; items 40 wide (they reach the column's edges).
namespace Compact {
inline constexpr float width = 40, pad = 4, gap = 12, item = 40;
// « Haut »: the profile without its plate, 32 x 26; gap 6; the fold button 28.
inline constexpr float profileW = 32, profileH = 26, topGap = 6, toggle = 28;
// « Favoris — grille »: tiles 40 x 36, radius 8, #FFFFFF0F, gap 4; all of them up to 5, else 4 then « » »
// (#FFFFFF0A, caret-double-right 16 white 70 %; open: #FFFFFF1F, white): all the bookmarks in a popover.
inline constexpr float tile = 36, tileGap = 4;
inline constexpr int tiles = 5;
// « Onglets »: a 1 DIP #FFFFFF0F top border, padding-top 8, rows 40 x 36, radius 6, favicon 16 centred, gap 2.
inline constexpr float tabsLead = 1 + 8, tabRow = 36, tabGap = 2;
// « Outils (tiroirs) »: a 1 DIP #FFFFFF0F top border, padding-top 8, buttons 40 x 32, gap 4.
inline constexpr float toolsLead = 1 + 8, tool = 32, toolGap = 4;
// « Barre fenêtre » (32 high): padding-left 4. « Navigation + adresse »: gap 6, the pair and Reload
// without plates, the address without background, the row's full height (360 x 32), padding 10, gap 6, lock 12,
// text 14/18 -0.01 em.
inline constexpr float barPad = 4, navGap = 6, addressLead = 0, addressW = 360, addressH = 32, addressPad = 10, addressGap = 6, addressGlyph = 12, addressFont = 14;
}
// « Popover — tous les favoris » (« compact, 40 »): 248 wide, padding 8, radius 8, #171717, border 1 #FFFFFF0F,
// 4 right of the column, its top on the « » » tile's; inside, the unfolded grid (5 rows then scrolling).
// The compact « » » popover; its foot (« Favoris · compact · Gérer les favoris (tiroir) »): 8 under the grid, a
// 1 DIP #262626 divider, 6, then the row (28, #242424, radius 6, padding 6 / 4, gap 8: folder 16 #B3B3B3, label 13/20
// white, the shortcut 12/16 #808080).
namespace Popover { inline constexpr float width = 248, pad = 8, border = 1, borderAlpha = 0x0F / 255.f, gapX = 4; inline constexpr Design::Radius::Corner radius{8};
inline constexpr float footGap = 8, divider = 1, dividerGap = 6, manage = 28, managePadL = 6, managePadR = 4, manageGap = 8, manageIcon = 16;
inline constexpr int columns = 5; }   // five per row in its 230 (tiles 41.2), as the design draws it
// Back / Forward: two 32 halves 3 from a 1 x 10 hairline (white 10 %); Reload 32.
namespace Nav {
inline constexpr float button = 32, pairGap = 3, hairline = 1, hairlineH = 10;
inline constexpr float pair = button * 2 + pairGap * 2 + hairline;   // 71
}
static_assert(Nav::pair == 71, "the pair is 71 wide");
// The page's edge is the column's (25 nov., #143: « the page covered the panel's right edge »): the docked complete
// column is laid out at the width it is presented at (the fold's, the edge drag's rubber band, the width spring's), never
// under the width its « Haut » row needs (profile, the pair, Reload 6 apart, then the fold button at least 3 from Reload:
// 194, the rubber band's narrowest above the 160 snap, Resize::Shown(160) = 194.1). Narrower than its layout (it folds
// or unfolds, a complete drag past 160 towards the window's edge) or while its pieces glide (§2), its paint stops at the
// page's edge and its last `edgeFade` DIP fade into the canvas (Chrome::PaintSidebar): never cut by the page.
namespace Complete {
inline constexpr float minimumLayout = pad + row + rowGap + Nav::pair + rowGap + Nav::button + rowGap / 2 + toggle + pad, edgeFade = 12;
// Truncated texts of the column (tab titles, « Tous les favoris (N) », « Gérer les favoris ») fade over their last 12 DIP.
inline constexpr float textFade = 12;
}
static_assert(Complete::minimumLayout == 194, "the « Haut » row: 8 + 32 + 6 + 71 + 6 + 32 + 3 + 28 + 8");
// The complete column over the page (03 « Panneau déplié par-dessus »): + a 1 DIP right border white 12 %
// (#FFFFFF1F), right corners 12, the window's whole height.
namespace Overlay { inline constexpr float border = 1, borderAlpha = 0x1F / 255.f; inline float &radius = Design::Radius::panel; }
// Rows and tiles (01, 02, 04, 05): fills and text opacities.
namespace Look {
inline constexpr float tabHover = 0x0A / 255.f;                     // white 4 %
inline constexpr float titleActive = 1, titleHover = 0xE6 / 255.f, titleRest = 0xB3 / 255.f, newTab = 0x80 / 255.f;
inline constexpr float tileRest = 0x0A / 255.f, tileHover = 0x14 / 255.f, compactTile = 0x0F / 255.f, moreRest = 0x0A / 255.f, moreOpen = 0x1F / 255.f, toggleText = .5f;
inline constexpr float line = 0x0F / 255.f;                         // separators (border)
inline constexpr float toolHover = 0x0A / 255.f, toolOpen = 0x1A / 255.f;   // 04, 07
inline constexpr float glyph = 0xB3 / 255.f, glyphMuted = 0x80 / 255.f, settingsGlyph = .5f;
inline constexpr float foldGlyph = .5f;   // « Basculer compact » at rest: white 50 % like Précédent / Suivant / Actualiser (#6, design updated)   // opacity .5
inline constexpr float draggedBorder = 0x26 / 255.f, origin = .3f, insertion = 2;   // 05; motion spec §1: lifted on #2A2A2A
inline constexpr float lifted = 0x3A / 255.f;   // a row dragged onto the page: its empty place's 1 DIP outline #3A3A3A
}
// Motion (16 « Valeurs »; 03 note): the width moves in 180 ms, titles fade first in 80 ms; the pointer rests 400 ms
// on the compact column (or the Focus edge) before the complete column opens over the page.
// The fold: a spring of .35 s (a thrown one .3 s, damping .85); titles out in 80 ms, in over 120 ms (motion spec §2).
namespace Timing { inline constexpr double foldResponse = .35, throwResponse = .30, titlesOutMs = 80, titlesInMs = 120, hoverMs = 400; }
// Below this window width the column is compact by itself (Designer, answer 11): the page keeps about 560. The
// user's choice is never overwritten; above it, the column comes back to that choice.
inline constexpr float autoCompactBelow = 800;
// Under this window width (DIP) the chat card goes over the page instead of pushing it (src/chat-host.h OverPage):
// its window then stays above the page windows (src/main.cpp KeepChatAbovePages).
inline constexpr float chatOverlayBelow = 900;
inline Mode Effective(Mode chosen, float windowWidth) { return windowWidth < autoCompactBelow ? Mode::Compact : chosen; }
// `panel`: the complete column's width, chosen by dragging its edge (Resize below; 248 by default).
inline float Width(Mode m, float panel = Complete::width) { return m == Mode::Complete ? panel : Compact::width; }

// ---- Resize
//  --------------------------------------------------------
// The column's right edge is a handle (6 DIP inside the column, along the page): ↔ cursor; a 2 DIP line hugging the
// page's left edge just outside it and following its rounded corners (an arc concentric with the page corner,
// radius 8 + 1 = 9, « M10 1A9 9 0 0 0 1 10V688A9 9 0 0 0 10 697 »), round caps, faded out at both ends
// (opacity 0 at each end, 100 % 12 DIP from it, measured vertically); #6B6B6B when hovered, the accent #3E67FF while
// dragging. Width 220 .. 360 (a hard stop, the pointer may go on); under 160 the column snaps to compact (40) and a
// release keeps it (the setting becomes « Panneau compact »); back past 160 it opens again at 220. Double-click: 248
// (from compact too). The width is remembered per profile (« side-width » in the profile's settings file).
namespace Resize {
inline constexpr float minimum = 220, maximum = 360, snap = 160, handle = 6, line = 2, fade = 12;
inline constexpr unsigned hover = 0x6B6B6B, drag = Design::Palette::lavender;
inline float Clamp(float w) { return std::clamp(w, minimum, maximum); }
struct State { Mode mode; float width; };
// The column under a pointer whose edge would be at `edge` (DIP from the window's left): compact under 160, else the
// width held between 220 and 360. Stateless: going back past 160 opens it at 220 again.
inline State At(float edge) { return edge < snap ? State{Mode::Compact, Clamp(edge)} : State{Mode::Complete, Clamp(edge)}; }
// Motion spec §5 (Designer): the width follows the pointer 1:1 between 220 and 360 and resists past either bound
// (rubber band: the further past, the less it follows); the compact decision is taken at the release on the PROJECTED
// width, position + momentum (Apple's projection, deceleration .99: (v / 1000) × .99 / .01): under 160 the column folds
// with the gesture's speed (damping .85, .3 s), so a quick flick left folds it even released at 230; otherwise it stays
// where it was released, a rubber-banded width springing back to its bound (damping 1, .3 s).
inline constexpr float rubberDimension = 120, rubberConstant = .55f, deceleration = .99f, settleResponse = .30f, throwDamping = .85f;
inline float Rubber(float over) { return over * rubberDimension * rubberConstant / (rubberDimension + rubberConstant * std::fabs(over)); }
inline float Shown(float raw) { return raw > maximum ? maximum + Rubber(raw - maximum) : raw < minimum ? minimum - Rubber(minimum - raw) : raw; }
inline float Project(float velocity) { return velocity / 1000 * deceleration / (1 - deceleration); }
// While dragging: a column that started compact stays compact until the pointer passes 160; then (and for a complete
// one) the complete column at the rubber-banded width.
inline State Dragging(float raw, bool startedCompact) { return startedCompact && raw < snap ? State{Mode::Compact, minimum} : State{Mode::Complete, Shown(raw)}; }
struct Release { Mode mode; float width; bool springBack; };
inline Release Released(float raw, float velocity) {
    if (raw + Project(velocity) < snap) return {Mode::Compact, Clamp(raw), false};
    return {Mode::Complete, Clamp(raw), raw < minimum || raw > maximum};
}
// The handle: `handle` DIP inside the column's right edge, along the page.
inline Box Handle(float column, const Box& page) { return {column - handle, page.top, column, page.bottom}; }
}

// Glyphs exported by the design (viewBox 256, Phosphor Bold) where the column needs a size or an opacity the 16 DIP
// 50 % icon bitmaps do not have: the fold button, the tools, the tab close,
// the « + », the address lock, Copy and the star (14 DIP).
namespace Glyph {
inline constexpr const char* fold = "fae:cote";
inline constexpr const char* history = "fae:histo";
inline constexpr const char* downloads = "fae:tele";
inline constexpr const char* settings = "fae:reg";
inline constexpr const char* close = "fae:croix";
inline constexpr const char* plus = "fae:plus";
inline constexpr const char* copy = "fae:lien";
inline constexpr const char* star = "fae:etoile";
// Annoter: Phosphor « pencil-simple » bold (an action, so its own icon and never the logo).
inline constexpr const char* annotate = "fae:crayon";
// Grid B: a folder tile (Phosphor folder fill, white 70 %), the toggle row carets (down, up),
// the compact « » » (caret-double-right).
inline constexpr const char* folder = "fae:dossier";
inline constexpr const char* caretDown = "fae:bas";
inline constexpr const char* caretUp = "fae:haut";
// « Onglets » 18: « Tous les favoris » opening the popover (Phosphor caret-right, regular).
inline constexpr const char* caretRight = "fae:droite";
inline constexpr const char* more = "fae:suite";
}

// ---- Vue partagée dans la colonne ----
// 1 « Repos » (panel, compact): tabs together in a split view stick together under one shared background
// #262626, radius 8, padding 2, no gap between them: a 1 DIP row holds a 10 x 1 #545454 line centred on the favicons
// (2 + 11 from the background's left; the favicon at 2 + 8: both centred 18 in). The displayed tab keeps the
// active row (#3E3E3E, title 500 white), the others stay normal (#B3B3B3). Compact: the same background around the icons,
// the line centred (the board draws 32 DIP cells; here the column's 40 x 36 rows, 2 inside the background, which keeps
// the column's 40). The block moves as one when a member is dragged (« la paire se déplace d'un bloc »).
// 2 « Survol du menu » (panel, compact): hovering a row of the split menu outlines the tabs it designates
// (the right-clicked tab and its target) with a 1 DIP inner #8C8C8C stroke on their row.
// Membership is the top bar's (Chrome::tabGroups; Chrome::DrawTabs): tab n joins tab n + 1 when both have the same non-zero
// group; a run of joined tabs is one block (a member away from the others is a block of one).
namespace Split {
inline constexpr float pad = 2, joint = 1, lineW = 10, lineH = 1, outlineW = 1; inline constexpr Design::Radius::Corner radius{8};
inline constexpr float compactMember = 34;   // a compact member tab: 36 x 34 (radius 6) inside the 40-wide block
inline constexpr float fill = 29 / 255.f, line = 0x54 / 255.f, outline = 0x8C / 255.f;   // #262626, #545454, #8C8C8C
// Frozen (the retouch, « Repos » / « Sélectionné »): the block is a 1 DIP #262626 outline without fill around its
// rows (radius 8, padding 2); when the pair is displayed both rows take #262626, corners 6 outside and 3 inside (like
// Précédent / Suivant), titles white 500; the displayed tab has no #3E3E3E of its own.
inline constexpr float frame = 0x26 / 255.f, frameW = 1, outer = 6, inner = 3;
}
enum class SplitPos { None, Single, First, Middle, Last };
struct SplitRow {
    int group = 0; SplitPos pos = SplitPos::None;
    bool Member() const { return group != 0; }
    bool JoinsPrevious() const { return pos == SplitPos::Middle || pos == SplitPos::Last; }
    bool JoinsNext() const { return pos == SplitPos::First || pos == SplitPos::Middle; }
};
// Per tab: its group (0 = none) and its place in its block, from the top bar's `tabGroups` (missing entries: no group).
inline std::vector<SplitRow> SplitRows(const std::vector<int>& groups, int count) {
    std::vector<SplitRow> rows(static_cast<size_t>(std::max(0, count)));
    const auto g = [&](int i) { return i >= 0 && i < count && i < static_cast<int>(groups.size()) ? groups[i] : 0; };
    for (int i = 0; i < count; ++i) {
        const int k = g(i); if (!k) continue;
        const bool prev = g(i - 1) == k, next = g(i + 1) == k;
        rows[i] = {k, prev ? (next ? SplitPos::Middle : SplitPos::Last) : (next ? SplitPos::First : SplitPos::Single)};
    }
    return rows;
}
// The block holding row `i`: [first, first + count) (a row outside any group is a block of one).
struct Block { int first = -1, count = 0; };
inline Block BlockOf(const std::vector<SplitRow>& rows, int i) {
    const int n = static_cast<int>(rows.size()); if (i < 0 || i >= n) return {};
    int a = i, b = i; while (a > 0 && rows[a].JoinsPrevious()) --a; while (b + 1 < n && rows[b].JoinsNext()) ++b;
    return {a, b - a + 1};
}
// Extra height before each row (and, at [n], before the « + » row) that the blocks add to the plain list (rows `gap`
// apart): the padding above a block, 1 instead of `gap` between joined rows, the padding under it.
inline std::vector<float> SplitShift(const std::vector<SplitRow>& rows, float gap) {
    std::vector<float> s(rows.size() + 1, 0.f); float y = 0;
    for (size_t i = 0; i <= rows.size(); ++i) {
        if (i > 0 && rows[i - 1].Member() && !rows[i - 1].JoinsNext()) y += Split::pad;
        if (i < rows.size()) { if (rows[i].JoinsPrevious()) y += Split::joint - gap; else if (rows[i].Member()) y += Split::pad; }
        s[i] = y;
    }
    return s;
}
// Reorder with blocks: dragging row `from` to DropSlot's `slot` moves its whole block, and never lands inside another block
// (it snaps to that block's nearer edge; halfway, the edge it comes from). `dest`: where the block's first row lands in the
// new order. `insert`: the row the drop line is drawn against (Chrome::sidebarInsert: below it when it is after `from`,
// above it otherwise; `from` itself when nothing moves). BlockMove(rows, from, m.insert) gives the same move again.
struct Move { int first = -1, count = 0, dest = -1, insert = -1; bool Moves() const { return count > 0 && dest >= 0 && dest != first; } };
inline Move BlockMove(const std::vector<SplitRow>& rows, int from, int slot) {
    const int n = static_cast<int>(rows.size()); Move m; if (from < 0 || from >= n) return m;
    const Block b = BlockOf(rows, from); m.first = b.first; m.count = b.count; m.dest = b.first; m.insert = from;
    if (slot < 0 || slot >= n || (slot >= b.first && slot < b.first + b.count)) return m;
    const bool down = slot >= b.first + b.count;
    int gap = down ? slot + 1 : slot;   // the boundary the block goes to: before old row `gap`
    if (gap > 0 && gap < n && rows[gap].JoinsPrevious()) {
        const Block o = BlockOf(rows, gap); const int top = o.first, bottom = o.first + o.count;
        const int toTop = gap - top, toBottom = bottom - gap;
        gap = toTop < toBottom ? top : toBottom < toTop ? bottom : (down ? top : bottom);
    }
    const int dest = gap <= b.first ? gap : gap - b.count;
    if (dest == b.first) return m;
    m.dest = dest; m.insert = down ? gap - 1 : gap;
    return m;
}
// Moves [first, first + count) so that it starts at `dest` in the new order (the host's tabs; Move::dest).
template <class T> void MoveRange(std::vector<T>& v, int first, int count, int dest) {
    const int n = static_cast<int>(v.size());
    if (first < 0 || count <= 0 || first + count > n || dest < 0 || dest + count > n || dest == first) return;
    if (dest < first) std::rotate(v.begin() + dest, v.begin() + first, v.begin() + first + count);
    else std::rotate(v.begin() + first, v.begin() + first + count, v.begin() + dest + count);
}
// The rows a highlighted split-menu row designates (Chrome::menuTargets) plus the right-clicked tab (`source`, -1 none):
// both are outlined while a target is designated; sorted, in range, once each.
inline std::vector<int> Designated(const std::vector<int>& targets, int source, int count) {
    std::vector<int> d; if (targets.empty()) return d;
    for (int i : targets) if (i >= 0 && i < count) d.push_back(i);
    if (d.empty()) return d;
    if (source >= 0 && source < count) d.push_back(source);
    std::sort(d.begin(), d.end()); d.erase(std::unique(d.begin(), d.end()), d.end());
    return d;
}

// ---- Geometry ------------------------------------------------------------------------------------------------
struct Input {
    Mode mode = Mode::Complete;   // the column's layout (complete also for the column opened over the page)
    float zoneLeft = -1;          // left of the page zone; -1: the column's width (docked)
    Mode zoneMode = Mode::Complete; // the window bar's layout (compact under the column opened over the page)
    bool zoneSet = false;         // zoneMode given (else the column's)
    float width = 1180, height = 740;
    bool grid = false;            // the grid exists (bookmarks bar « Toujours », or « Automatique » with bookmarks)
    int bookmarks = 0;            // bar bookmarks (0 with `grid`: the empty tile)
    bool gridOpen = false;        // complete: « Tous les favoris » unfolded
    float gridScroll = 0;         // complete, unfolded: the grid's own scroll
    int foldRows = -1;            // complete: the folded grid's rows shown so far (« Onglets » 18 hysteresis); -1: none yet
    int tabs = 0;                 // tab rows (the « + Nouvel onglet » row comes after them)
    int pinned = 0;               // the first `pinned` of them are tiles at the column's top, outside the list
    int tools = 4;                // footer buttons
    float scroll = 0;             // tab list scroll (clamped)
    float band = 0;               // annotation band at the top of the page zone (answer 6)
    bool toolbar = false;         // « side-toolbar »: the window bar holds the toolbar, the column has no nav, address or tools
    float row = 0;                // the bookmarks' row between the window bar and the page (0: none)
    float reserve = 0;            // an open drawer's column: the page stops `inset` before it
    bool reserveLeft = true;      // #143 (owner 2026-11-25): the drawer docks on the panel's side, against the column: the page starts `inset` after it
    float dockAt = -1;            // #143: the host's dock (DIP) when DrawerLayout::Side's other choices move it off the column's edge; -1 none
    bool addressFullWidth = false;  // the compact bar's field takes the room up to the window buttons
    float panel = Complete::width; // the complete column's width (Resize: 220 .. 360)
    std::vector<int> groups;      // per tab, its split view group (0 = none): the top bar's Chrome::tabGroups
    std::vector<char> groupFirst, groupHidden;   // tab groups: per tab, a head above it / its row folded away
    bool hidden = false;          // Mode Focus: the column hides, the page takes the window (FocusSide)
    float top = 0;                // hidden: where the column starts when it comes back (under the annotation banner)
};
// A grid of tiles in a scrolling viewport (the complete column's, the compact popover's).
struct Grid {
    Box view;                     // the viewport (tiles are clipped to it)
    std::vector<Box> tiles;       // every bookmark's tile at the current scroll
    int columns = 5, rows = 0;
    float content = 0, maxScroll = 0, scroll = 0;
    Box bar;                      // scroll bar (empty without scrolling)
    bool Scrolls() const { return maxScroll > .5f; }
};
inline int Columns(float width) { return std::max(1, static_cast<int>(std::floor((width + Complete::tileGap) / (Complete::tileNominal + Complete::tileGap) + 1e-3f))); }
// `n` tiles in rows of Columns(w) inside [left, left + w], from `top`, `visibleRows` rows tall at most (then scrolling),
// `maxHeight` at most (the viewport may cut a row: the fade covers it).
// The complete column's grid: Columns(w) per row, or `n` when fewer (a single row of them spans the width).
inline int GridColumns(float w, int n) { return std::max(1, std::min(Columns(w), n)); }
// Tile `k` of `n` in rows of `columns` inside [left, left + w] from `top`, `scroll` up: every row shares the whole width
// with the tiles it holds, the last one too (26 nov.; the compact « » » popover too, Designer 26 nov.: the same grid
// as the unfolded panel). The one place for a tile's box: MakeGrid, and any preview of the grid with one more tile (a tab
// dragged onto the favorites: GridCell(view, n + 1, GridColumns(w, n + 1), k)).
inline Box GridCell(float left, float top, float w, int n, int columns, int k, float scroll = 0) {
    namespace C = Complete; const int cols = std::max(1, columns), r = k / cols, c = k % cols;
    const int inRow = std::clamp(n - r * cols, 1, cols);
    const float tw = (w - C::tileGap * (inRow - 1)) / inRow, x = left + c * (tw + C::tileGap), y = top + r * (C::tile + C::tileGap) - scroll;
    return {x, y, x + tw, y + C::tile};
}
// `columns` > 0: that many per row (the popover's five in 230), else GridColumns(w, n); every row
// shares the width, a short last one too (GridCell).
inline Grid MakeGrid(float left, float top, float w, int n, int visibleRows, float scroll, float maxHeight = 1e9f, int columns = 0) {
    namespace C = Complete; Grid g; g.columns = columns > 0 ? columns : GridColumns(w, n);
    g.rows = n <= 0 ? 0 : (n + g.columns - 1) / g.columns;
    const auto height = [](int r) { return r <= 0 ? 0.f : r * C::tile + (r - 1) * C::tileGap; };
    const float viewH = std::min(height(std::min(g.rows, visibleRows)), std::max(C::tile, maxHeight));
    g.view = {left, top, left + w, top + viewH};
    g.content = height(g.rows); g.maxScroll = std::max(0.f, g.content - viewH); g.scroll = std::clamp(scroll, 0.f, g.maxScroll);
    for (int i = 0; i < n; ++i) g.tiles.push_back(GridCell(left, top, w, n, g.columns, i, g.scroll));
    if (g.Scrolls()) {
        const float track = viewH - 2 * C::barInset, h = std::max(16.f, track * viewH / g.content), y = g.view.top + C::barInset + (track - h) * (g.scroll / g.maxScroll);
        g.bar = {g.view.right - C::barWidth, y, g.view.right, y + h};
    }
    return g;
}
// Tab groups: adds each head's room and takes each folded row's out of `shift` (as SplitShift's, one entry past the
// tabs); PlaceHeads then puts the heads above their rows and flattens the folded ones.
inline void GroupShift(const Input& in, std::vector<float>& shift, float row, float gap, float head) {
    float d = 0;
    for (size_t i = 0; i < shift.size(); ++i) {
        if (i < in.groupFirst.size() && in.groupFirst[i]) d += head + gap;
        shift[i] += d;
        if (i < in.groupHidden.size() && in.groupHidden[i]) d -= row + gap;
    }
}
struct Layout;
inline void PlaceHeads(Layout& L, const Input& in, float gap, float head);
struct Layout {
    std::vector<Box> heads;       // tab groups: per tab, the head above it (empty: none)
    Mode mode = Mode::Complete;
    float column = 0;             // the column's width
    float bar = Zone::bar;        // the window bar's height
    Box profile, back, forward, hairline, reload, toggle;
    bool profilePlate = true;     // the compact profile has no plate (the retouch)
    bool navPlates = true;        // the compact window bar's Back / Forward / Reload have no plates (the retouch)
    // The address field: in the column (complete) or in the window bar (compact). `copy` / `star` are empty in compact.
    bool addressInColumn = true, addressPlate = true;
    Box address, lock, text, copy, star;
    float addressFont = 16, addressGlyph = 14;
    // Bookmarks. Complete: `grid` (all bookmarks, folded to two rows or unfolded) and `gridToggle` (« Tous les favoris (N)
    // » / « Réduire », empty when everything fits). Compact: `tiles` (up to 5; with `more`, the 5th is « » »).
    Box gridBlock;                // the whole block (tiles + toggle row): empty without a grid
    Grid grid; Box gridToggle; bool gridOpen = false;
    // « Onglets » 18: the folded grid's rows of tiles shown (2, 1, 0; -1 without a grid), and whether « Tous les
    // favoris (N) » opens the popover of all the bookmarks (fewer than 2 rows) instead of unfolding in place.
    int foldRows = -1; bool toggleOpens = false;
    Box manage;                   // complete, unfolded: « Gérer les favoris » (empty otherwise)
    bool emptyGrid = false;       // « Toujours » with no bookmark: one tile (complete: the full row)
    std::vector<Box> tiles; bool more = false;
    Box line;                     // the line above the tabs (complete: inset; compact: the section's border)
    Box tabsView;                 // tab rows are clipped to it and scroll under it
    Box essentials;               // the pinned tiles' block: tabs[0 .. pinned), square, wrapping, never scrolled
    int pinned = 0;
    std::vector<Box> tabs;        // at the current scroll
    std::vector<SplitRow> split;  // per tab: its split view group and place in its block (Split)
    std::vector<Box> blocks, joints;   // split view: each block's shared background, the 10 x 1 lines between joined rows
    Box newTab;
    float content = 0, maxScroll = 0, scroll = 0;
    Box footerLine;
    std::vector<Box> tools;
    Box minimize, maximize, close;
    Box zone, band, page;
    float drawerTop = Zone::drawerTop;   // the real drawers dock from here
    float drawerDock = 0;                // #143: their left edge (DIP from the window's): the column's right edge (in Focus, after its border)
    bool hidden = false;          // Mode Focus: the column is not docked (it comes back over the page, FocusSide)
    float top = 0;                // the column's top (hidden: under the annotation banner, else 0)
};
// The close target in a complete tab row (24 x 24, 4 from the row's right edge).
inline Box CloseIn(const Box& row) { const float r = row.right - Complete::closePadRight, cy = (row.top + row.bottom) / 2; return {r - Complete::close, cy - Complete::close / 2, r, cy + Complete::close / 2}; }
// Favicon slot of a row (complete: 8 in; compact: centred).
inline Box FaviconIn(const Box& row, Mode m) {
    const float cy = (row.top + row.bottom) / 2, s = Complete::favicon;
    const float l = m == Mode::Complete ? row.left + Complete::tabPad : (row.left + row.right - s) / 2;
    return {l, cy - s / 2, l + s, cy + s / 2};
}
// Title slot of a complete row: after the favicon, to the padding (or the close button when it shows).
inline Box TitleIn(const Box& row, bool closeShown) {
    const float l = row.left + Complete::tabPad + Complete::favicon + Complete::tabIconGap;
    const float r = closeShown ? CloseIn(row).left - Complete::tabIconGap : row.right - Complete::tabPad;
    return {l, row.top, std::max(l, r), row.bottom};
}
// Split view blocks of a laid-out list: each block's shared background (its rows + `pad`), and a 10 x 1 line under each
// row joined to the next, centred on the favicon (Split).
inline void PlaceSplit(Layout& L) {
    L.blocks.clear(); L.joints.clear();
    const int n = std::min(static_cast<int>(L.tabs.size()), static_cast<int>(L.split.size()));
    for (int i = 0; i < n; ++i) {
        const SplitRow& s = L.split[i]; if (!s.Member()) continue;
        if (!s.JoinsPrevious()) { const Block b = BlockOf(L.split, i); const Box& a = L.tabs[i]; const Box& z = L.tabs[std::min(n - 1, b.first + b.count - 1)];
            L.blocks.push_back({a.left - Split::pad, a.top - Split::pad, z.right + Split::pad, z.bottom + Split::pad}); }
        if (s.JoinsNext() && i + 1 < n) { const Box f = FaviconIn(L.tabs[i], L.mode); const float cx = (f.left + f.right) / 2, y = L.tabs[i].bottom;
            L.joints.push_back({cx - Split::lineW / 2, y, cx + Split::lineW / 2, y + Split::lineH}); }
    }
}

// « Onglets » 18: the folded grid's block with `rows` rows of tiles (counted with « Tous les favoris (N) » under them; none:
// that row alone; no bookmark: the empty tile or nothing), and the rows the tabs leave it: the most that keep 137 DIP
// from the line to the tools (126 without it), a row coming back only 8 DIP above where it left (`held`, -1: none).
inline float FoldBlock(int rows, bool empty) {
    namespace C = Complete;
    if (empty) return rows > 0 ? C::tile : 0.f;
    return rows > 0 ? rows * C::tile + (rows - 1) * C::tileGap + C::tileGap + C::toggleRow : C::toggleRow;
}
inline int FoldRows(float shared, int most, bool empty, int held) {
    namespace C = Complete;
    for (int rows = most; rows > 0; --rows) {
        const float need = FoldBlock(rows, empty) + C::gap + C::keepWithLine + (held >= 0 && rows > held ? C::foldHysteresis : 0.f);
        if (shared >= need) return rows;
    }
    return 0;
}
// The pinned tiles: square, as many per row as fit at `want` or more, smaller (down to 28) while the block would take
// more than `room`. Returns the block's height and appends the tiles to L.tabs.
inline float PlaceEssentials(Layout& L, float l, float r, float y, float want, float gap, float room) {
    const float w = r - l; int cols = std::max(1, static_cast<int>((w + gap) / (want + gap)));
    auto size = [&] { return std::min(w, std::floor((w - gap * (cols - 1)) / cols)); };
    auto height = [&] { const int rows = (L.pinned + cols - 1) / cols; return rows * size() + (rows - 1) * gap; };
    // shortcut: past 28 DIP tiles the block just grows (dozens of pins in a short window); scroll it if anyone gets there.
    while (height() > room && (w - gap * cols) / (cols + 1) >= 28) ++cols;
    const float s = size();
    for (int i = 0; i < L.pinned; ++i) { const float x = l + (i % cols) * (s + gap), t = y + (i / cols) * (s + gap); L.tabs.push_back({x, t, x + s, t + s}); }
    L.essentials = {l, y, r, y + height()};
    return height();
}
inline void PlaceHeads(Layout& L, const Input& in, float gap, float head) {
    L.heads.assign(L.tabs.size(), Box{});
    for (size_t i = 0; i < L.tabs.size(); ++i) {
        Box& r = L.tabs[i];
        if (i < in.groupFirst.size() && in.groupFirst[i]) L.heads[i] = {r.left, r.top - gap - head, r.right, r.top - gap};
        if (i < in.groupHidden.size() && in.groupHidden[i]) r.bottom = r.top;
    }
}
inline Layout ComputeHidden(const Input& in);
inline Layout Compute(const Input& in) {
    if (in.hidden) return ComputeHidden(in);
    Layout L; L.mode = in.mode; const bool full = in.mode == Mode::Complete;
    const Mode zoneMode = in.zoneSet ? in.zoneMode : in.mode;
    const float W = std::max(in.width, 1.f), H = std::max(in.height, 1.f);
    L.column = Width(in.mode, Resize::Clamp(in.panel));
    L.pinned = std::clamp(in.pinned, 0, in.tabs);
    const float zoneLeft = in.zoneLeft >= 0 ? in.zoneLeft : L.column;
    // Docked (not the column over the compact page), the page starts at `zoneLeft`, the presented width: the complete
    // column is laid out there (a rubber band at 195 gave a layout at 220 under a page at 195), or at its own width while
    // the fold animates it narrower, never under `minimumLayout` (Complete::minimumLayout).
    if (full && !in.zoneSet && in.zoneLeft >= 0) L.column = std::max(Complete::minimumLayout, zoneLeft >= in.panel - 1 ? zoneLeft : in.panel);
    L.bar = zoneMode == Mode::Complete || in.toolbar ? Zone::bar : Zone::compactBar;
    // Page zone: window buttons right-aligned in the bar, the page under it (and under the annotation band).
    {
        namespace Z = Zone;
        const float right = W - Z::buttonRight, cy = L.bar / 2;
        L.close = Centered(right - Z::buttonW / 2, cy, Z::buttonW, Z::buttonH);
        L.maximize = Centered(L.close.left - Z::buttonGap - Z::buttonW / 2, cy, Z::buttonW, Z::buttonH);
        L.minimize = Centered(L.maximize.left - Z::buttonGap - Z::buttonW / 2, cy, Z::buttonW, Z::buttonH);
        L.zone = {zoneLeft, 0, W, H};
        float pageRight = std::max(zoneLeft, W - Z::inset), pageLeft = zoneLeft;
        L.drawerDock = in.dockAt >= 0 ? in.dockAt : zoneLeft;   // #143: against the docked column
        if (in.reserve > 0) { if (in.reserveLeft) pageLeft = std::min(pageRight, std::max(zoneLeft, L.drawerDock + in.reserve + Z::inset)); else pageRight = std::max(zoneLeft, std::min(pageRight, W - in.reserve - Z::inset)); }
        const float pageBottom = std::max(L.bar, H - Z::inset), under = L.bar + in.row;
        L.band = in.band > 0 ? Box{pageLeft, under, pageRight, under + in.band} : Box{};
        L.page = {pageLeft, under + in.band, pageRight, std::max(under + in.band, pageBottom)};
        L.drawerTop = zoneMode == Mode::Complete || in.toolbar ? Z::drawerTop : Z::compactDrawerTop;
    }
    auto pairAt = [&](float x, float top) {
        L.back = {x, top, x + Nav::button, top + Nav::button};
        const float h = x + Nav::button + Nav::pairGap, cy = top + Nav::button / 2;
        L.hairline = {h, cy - Nav::hairlineH / 2, h + Nav::hairline, cy + Nav::hairlineH / 2};
        L.forward = {h + Nav::hairline + Nav::pairGap, top, h + Nav::hairline + Nav::pairGap + Nav::button, top + Nav::button};
    };
    if (full) {
        namespace C = Complete;
        const float l = C::pad, r = L.column - C::pad; float y = C::pad;
        L.profile = {l, y, l + C::row, y + C::row};
        if (!in.toolbar) { pairAt(L.profile.right + C::rowGap, y); L.reload = {L.forward.right + C::rowGap, y, L.forward.right + C::rowGap + Nav::button, y + Nav::button}; }
        L.toggle = Centered(r - C::toggle / 2, y + C::row / 2, C::toggle, C::toggle);
        y += C::row + C::gap;
        if (in.toolbar) L.addressInColumn = false;
        else {
            L.addressInColumn = true; L.addressFont = C::addressFont; L.addressGlyph = C::addressGlyph;
            L.address = {l, y, r, y + C::address};
            const float cy = y + C::address / 2, g = C::addressGlyph;
            L.lock = Centered(l + C::addressPad + g / 2, cy, g, g);
            L.star = Centered(r - C::addressPad - g / 2, cy, g, g);
            L.copy = Centered(L.star.left - C::addressGap - g / 2, cy, g, g);
            L.text = {L.lock.right + C::addressGap, y, L.copy.left - C::addressGap, y + C::address};
            y += C::address + C::gap;
        }
        const int tools = in.toolbar ? 0 : std::max(1, in.tools);
        const float footer = in.toolbar ? H - C::pad : H - C::pad - (C::toolsLead + C::tool);
        if (tools) L.footerLine = {l, footer, r, footer + 1};
        const float tw = (r - l - C::toolGap * (tools - 1)) / tools;
        for (int i = 0; i < tools; ++i) { const float x = l + i * (tw + C::toolGap); L.tools.push_back({x, footer + C::toolsLead, x + tw, footer + C::toolsLead + C::tool}); }
        if (L.pinned > 0) y += PlaceEssentials(L, l, r, y, Design::Size::pinSquare, C::essentialGap, (footer - y) / 2) + C::gap;
        // Grid B: two rows folded; unfolded up to five then scrolling; the toggle row only when it does not all fit.
        // « Onglets » 18: fewer folded rows in a short window (FoldRows); none: no line above the tabs.
        bool line = true;
        if (in.grid) {
            const bool empty = in.bookmarks <= 0; const int n = std::max(0, in.bookmarks), cols = Columns(r - l);
            const int most = empty ? 1 : std::min(C::foldedRows, (n + cols - 1) / cols);
            L.foldRows = FoldRows((footer - C::gap) - y, most, empty, in.foldRows); line = L.foldRows > 0;
            if (empty) { if (L.foldRows > 0) { L.emptyGrid = true; L.gridBlock = {l, y, r, y + C::tile}; L.tiles.push_back(L.gridBlock); y = L.gridBlock.bottom + C::gap; } }
            else {
                const bool folds = n > cols * C::foldedRows, hides = n > cols * L.foldRows;
                L.gridOpen = folds && in.gridOpen && L.foldRows == C::foldedRows;
                L.toggleOpens = hides && L.foldRows < C::foldedRows;
                if (!L.gridOpen && L.foldRows <= 0) L.grid.view = {l, y, r, y};
                else if (!L.gridOpen) L.grid = MakeGrid(l, y, r - l, std::min(n, cols * L.foldRows), L.foldRows, 0);
                else {
                    // The tabs keep at least half of what the grid block and the tabs share.
                    const float shared = (footer - C::gap) - y, maxGrid = shared / 2 - C::tileGap - C::toggleRow - C::tileGap - C::manage;
                    L.grid = MakeGrid(l, y, r - l, n, C::openRows, in.gridScroll, maxGrid);
                }
                float bottom = L.grid.view.bottom;
                if (folds || hides) { const float t = L.foldRows > 0 || L.gridOpen ? bottom + C::tileGap : bottom; L.gridToggle = {l, t, r, t + C::toggleRow}; bottom = L.gridToggle.bottom; }
                if (L.gridOpen) { L.manage = {l, bottom + C::tileGap, r, bottom + C::tileGap + C::manage}; bottom = L.manage.bottom; }
                L.gridBlock = {l, y, r, bottom}; y = bottom + C::gap;
            }
        }
        if (line) { L.line = {l + C::lineInset, y, r - C::lineInset, y + 1}; L.tabsView = {l, y + 1 + C::lineAfter, r, std::max(y + 1 + C::lineAfter, footer - C::gap)}; }
        else L.tabsView = {l, y - C::tabGap, r, std::max(y - C::tabGap, footer - C::gap)};   // the first row where the line was: its 11 DIP to the tabs
        const float pitch = C::tabRow + C::tabGap, lead = C::tabGap;
        L.split = SplitRows(in.groups, in.tabs); auto shift = SplitShift(L.split, C::tabGap);   // split view blocks
        GroupShift(in, shift, C::tabRow, C::tabGap, 24);
        L.content = lead + (in.tabs - L.pinned + 1) * pitch - C::tabGap + shift.back();
        L.maxScroll = std::max(0.f, L.content - L.tabsView.Height());
        L.scroll = std::clamp(in.scroll, 0.f, L.maxScroll);
        for (int i = L.pinned; i <= in.tabs; ++i) {
            const float t = L.tabsView.top + lead + (i - L.pinned) * pitch + shift[i] - L.scroll, x = i < in.tabs && L.split[i].Member() ? Split::pad : 0;
            const Box row{l + x, t, r - x, t + C::tabRow};
            if (i < in.tabs) L.tabs.push_back(row); else L.newTab = row;
        }
        PlaceHeads(L, in, C::tabGap, 24);
        PlaceSplit(L);
    } else {
        namespace K = Compact;
        const float cx = K::width / 2, l = cx - K::item / 2, r = cx + K::item / 2; float y = K::pad;
        L.profilePlate = false;
        L.profile = Centered(cx, y + K::profileH / 2, K::profileW, K::profileH);
        y += K::profileH + K::topGap;
        L.toggle = Centered(cx, y + K::toggle / 2, K::toggle, K::toggle);
        y += K::toggle + K::gap;
        if (L.pinned > 0) { const float side = std::min(K::item, Design::Size::pinSquare); y += PlaceEssentials(L, cx - side / 2, cx + side / 2, y, side, K::tileGap, (H - y) / 2) + K::gap; }
        if (in.grid) {
            const int n = in.bookmarks; L.emptyGrid = n <= 0; L.more = n > K::tiles;
            const int count = L.emptyGrid ? 1 : std::min(n, K::tiles);
            for (int i = 0; i < count; ++i) { const float t = y + i * (K::tile + K::tileGap); L.tiles.push_back({l, t, r, t + K::tile}); }
            L.gridBlock = {l, y, r, L.tiles.back().bottom};
            y = L.gridBlock.bottom + K::gap;
        }
        const int tools = in.toolbar ? 0 : std::max(1, in.tools);
        const float toolsH = tools ? K::toolsLead + tools * K::tool + (tools - 1) * K::toolGap : 0.f, footer = H - K::pad - toolsH;
        if (tools) L.footerLine = {l, footer, r, footer + 1};
        if (in.toolbar) L.addressInColumn = false;
        for (int i = 0; i < tools; ++i) { const float t = footer + K::toolsLead + i * (K::tool + K::toolGap); L.tools.push_back({l, t, r, t + K::tool}); }
        L.line = {l, y, r, y + 1};
        L.tabsView = {l, y + 1, r, std::max(y + 1, footer - K::gap)};
        const float pitch = K::tabRow + K::tabGap, lead = K::tabsLead - 1;
        L.split = SplitRows(in.groups, in.tabs); auto shift = SplitShift(L.split, K::tabGap);   // split view blocks
        // Compact members are 36 x 34 inside their 40-wide block (Designer, 24 nov.): each member row is 2 shorter.
        { float trim = 0; for (int i = 0; i <= in.tabs; ++i) { shift[i] += trim; if (i < in.tabs && L.split[i].Member()) trim -= K::tabRow - Split::compactMember; } }
        GroupShift(in, shift, K::tabRow, K::tabGap, 10);
        L.content = lead + (in.tabs - L.pinned + 1) * pitch - K::tabGap + shift.back();
        L.maxScroll = std::max(0.f, L.content - L.tabsView.Height());
        L.scroll = std::clamp(in.scroll, 0.f, L.maxScroll);
        for (int i = L.pinned; i <= in.tabs; ++i) {
            const bool member = i < in.tabs && L.split[i].Member();
            const float t = L.tabsView.top + lead + (i - L.pinned) * pitch + shift[i] - L.scroll, x = member ? Split::pad : 0;
            const Box row{l + x, t, r - x, t + (member ? Split::compactMember : K::tabRow)};
            if (i < in.tabs) L.tabs.push_back(row); else L.newTab = row;
        }
        PlaceHeads(L, in, K::tabGap, 10);
        PlaceSplit(L);
    }
    if (zoneMode == Mode::Compact && !full && !in.toolbar) {
        // Window bar: the pair, Reload and the address after the zone's 4 DIP padding, 6 apart, no plates.
        namespace K = Compact;
        const float top = (L.bar - Nav::button) / 2;
        pairAt(zoneLeft + K::barPad, top);
        L.reload = {L.forward.right + K::navGap, top, L.forward.right + K::navGap + Nav::button, top + Nav::button};
        L.navPlates = false;
        L.addressInColumn = false; L.addressPlate = false; L.addressFont = K::addressFont; L.addressGlyph = K::addressGlyph;
        const float al = L.reload.right + K::navGap + K::addressLead, ar = std::max(al, std::min(in.addressFullWidth ? W : al + K::addressW, L.minimize.left - Zone::buttonGap));
        L.address = Centered((al + ar) / 2, L.bar / 2, ar - al, K::addressH);
        const float acy = L.bar / 2, g = K::addressGlyph;
        L.lock = Centered(al + K::addressPad + g / 2, acy, g, g);
        L.text = {L.lock.right + K::addressGap, L.address.top, std::max(L.lock.right + K::addressGap, ar - K::addressPad), L.address.bottom};
    }
    return L;
}
// ---- Mode Focus in the side layouts (Designer 24 nov.:
// the older boards 13 / 14 / 15 follow this code) -------------------------------------------------
// The column hides: the page takes the window minus 4 DIP on every side (radius 8), no window bar, no window buttons; with
// the annotation mode its banner spans the top (x 4 .. W - 4, y 0 .. 32) and the page starts under it. The window's left
// edge recalls the column (EdgeZone below: how wide, how long): it slides over the page from the left, under the banner,
// square, a 1 DIP #262626 right border (outside its 248 / 40); it leaves to the left 300 ms after the pointer left it and
// its 24 DIP margin, unless something holds it (a drawer opened from it, a menu, a drag, the address being typed in). Ctrl+Maj+,
// slides it in (it stays: the shortcut again or Échap). Drawers start at the page's top, anchored right, the page stops
// 4 DIP before them. Motion (the drawers' spec): in on a critically damped 0.3 s spring, out 0.2 s, always from the
// displayed position; reduced motion: a 120 ms fade.
namespace FocusSide {
inline constexpr float border = 1;                            // its right border, outside the column
inline constexpr unsigned borderRgb = 0x262626;
// #143 Q3 (Designer, 2026-11-25): a drawer docks just after that border, never over it (false: flush with the column).
inline constexpr bool drawerAfterBorder = true;
inline constexpr float enterResponse = .30f, exitResponse = .20f;
inline constexpr double reducedFadeMs = 120;
}
// Moves the column's boxes down by `dy` (the window bar's, compact, move too: the hidden layout has none).
inline void ShiftColumn(Layout& L, float dy) {
    if (dy == 0) return;
    auto mv = [dy](Box& b) { b.top += dy; b.bottom += dy; };
    auto all = [&](std::vector<Box>& v) { for (auto& b : v) mv(b); };
    for (Box* b : {&L.profile, &L.back, &L.forward, &L.hairline, &L.reload, &L.toggle, &L.address, &L.lock, &L.text, &L.copy,
                   &L.star, &L.essentials, &L.gridBlock, &L.grid.view, &L.grid.bar, &L.gridToggle, &L.manage, &L.line, &L.tabsView, &L.newTab,
                   &L.footerLine}) mv(*b);
    all(L.grid.tiles); all(L.tiles); all(L.tabs); all(L.blocks); all(L.joints); all(L.tools);
}
// The column laid out from `in.top` to the window's bottom (where it comes back), the page zone as above.
inline Layout ComputeHidden(const Input& in) {
    namespace Z = Zone;
    Input c = in; c.toolbar = false; /* Focus: the column comes back with its own controls */ c.hidden = false; c.top = 0; c.zoneLeft = -1; c.zoneSet = false; c.height = std::max(1.f, in.height - in.top);
    Layout L = Compute(c); ShiftColumn(L, in.top);
    L.hidden = true; L.top = in.top;
    const float W = std::max(in.width, 1.f), H = std::max(in.height, 1.f);
    const float top = std::max(in.band, Z::inset);            // under the banner, else the 4 DIP inset
    L.bar = std::max(0.f, Z::inset - in.band);                // the chrome's ContentTop is bar + band (continuous while the banner slides)
    L.minimize = L.maximize = L.close = Box{};
    float pageRight = std::max(Z::inset, W - Z::inset), pageLeft = Z::inset;
    // #143: a drawer docks against the column shown over the page, just after its border (FocusSide::drawerAfterBorder).
    L.drawerDock = in.dockAt >= 0 ? in.dockAt : L.column + (FocusSide::drawerAfterBorder ? FocusSide::border : 0.f);
    if (in.reserve > 0) { if (in.reserveLeft) pageLeft = std::min(pageRight, std::max(Z::inset, L.drawerDock + in.reserve + Z::inset)); else pageRight = std::max(Z::inset, std::min(pageRight, W - in.reserve - Z::inset)); }
    L.zone = {0, 0, W, H};
    L.band = in.band > 0 ? Box{Z::inset, 0, std::max(Z::inset, W - Z::inset), in.band} : Box{};
    L.page = {pageLeft, top, pageRight, std::max(top, H - Z::inset)};
    L.drawerTop = top;
    return L;
}
// ---- The edge that recalls the column (owner 25 nov.: the 8 DIP band and its 400 ms were too hard to hit) -------------
// What the others do (studied 25 nov., with what is confirmed and what is inferred): Dia opens
// its hidden sidebar about 0.1 s after the pointer reaches the window's left edge and closes it the same wait after the
// pointer left; Arc opens it when the pointer overshoots the window's edge too, and keeps it out with the pointer about
// 21 pt off it; Firefox waits 200 ms on its collapsed sidebar; Windows' hover time is 400 ms. Here, in DIP of the window's
// monitor (per-monitor DPI), measured from the window's edge on the column's side ("depth", inward):
//   * Pinned: the pointer held on the monitor's outer pixel (no monitor beyond, the window's edge on it): 60 ms, two
//     samples (a pointer flung along the edge that touches it once does not count).
//   * Edge: the 4 DIP gutter between the window's edge and the page (maximized; a restored window's gutter is its resize
//     border) and the 24 DIP beyond the window's edge (the next monitor, or the desktop / the app beside a restored
//     window; the window in front): 120 ms of it. Crossing it to the next monitor at an ordinary speed is quicker.
//   * Rest: the page's first 12 DIP (16 from the edge: the overlay scrollbar's own strip, Scrollbar::hitBand) and a
//     restored window's resize border: 400 ms.
// On the side of the page's overlay scrollbar (the right, src/viewport-scrollbar.h) its 12 DIP strip stays the
// scrollbar's: only the gutter, the monitor's edge and the 24 DIP beyond count, and they wait the whole 400 ms (a pointer
// thrown past the scrollbar comes back onto it sooner).
// A press disarms the edge until the pointer is seen off it, buttons up: a scrollbar drag released on the edge, a click
// on the page's first pixels, Échap with the pointer on the edge never bring the column back by themselves.
// Shown, the column stays while the pointer is over it or within 24 DIP of it (its rows; the 24 DIP beyond the window's
// edge too) and leaves 300 ms after the pointer left that (the top bar's grace, FocusMode::graceMs); a press outside it
// sends it at once (the click is the page's).
namespace EdgeZone {
enum class Side { Left, Right };
enum class Kind { None, Rest, Edge, Pinned };
inline constexpr float gutter = Zone::inset;   // 4: the window's edge to the page
inline constexpr float reach = 16;             // the gutter + the page's first 12 DIP
inline constexpr float beyond = 24;            // past the window's edge
inline constexpr float holdMargin = 24;        // past the shown column's edge
inline constexpr double pinnedMs = 60, edgeMs = 120, restMs = Timing::hoverMs, graceMs = 300;
// One pointer sample, client DIP at the window's DPI.
struct Sample {
    bool pointer = false, front = false;   // the pointer known; the window (or a popup of its own) in front, not minimised
    float depth = -1e9f;                   // from the window's edge on the column's side, inward (negative: beyond it)
    float y = 0, top = 0, bottom = 0;      // the pointer's height; the column's rows [top, bottom)
    bool pinned = false;                   // held on the monitor's outer pixel, no monitor beyond, the window's edge on it
    bool restored = false;                 // the window has its resize border (neither maximized nor full screen)
    bool scrollbar = false;                // the page's overlay scrollbar is on this side
};
inline bool Rows(const Sample& s) { return s.y >= s.top && s.y < s.bottom; }
inline Kind Classify(const Sample& s) {
    if (!s.pointer || !s.front || !Rows(s) || s.depth < -beyond || s.depth >= reach) return Kind::None;
    if (s.scrollbar) return s.depth < gutter ? Kind::Rest : Kind::None;
    if (s.pinned) return Kind::Pinned;
    if (s.depth < 0 || (s.depth < gutter && !s.restored)) return Kind::Edge;
    return Kind::Rest;
}
// The shown column keeps the pointer: over it (`column` wide, its border included), within holdMargin of it, or beyond
// the window's edge (the edge zone's own width at least).
inline bool Holds(const Sample& s, float column) {
    return s.pointer && s.front && Rows(s) && s.depth >= -beyond && s.depth < std::max(column, reach) + holdMargin;
}
// The host's measures: device pixels in screen coordinates.
struct Pixels {
    int x = 0, y = 0;                               // the pointer
    int left = 0, top = 0, right = 0, bottom = 0;   // the window's client area
    int monitorLeft = 0, monitorRight = 0;          // the pointer's monitor
    bool monitorBeyond = false;                     // the screen goes on one pixel past the pointer on the column's side (this monitor or the next)
    unsigned dpi = 96;                              // the window's
};
inline Sample Measure(Side side, const Pixels& p, bool pointer, bool front, float topDip, bool restored) {
    const float dpi = static_cast<float>(p.dpi ? p.dpi : 96);
    const auto dip = [dpi](int px) { return static_cast<float>(px) * 96.f / dpi; };   // exact on whole DIP (30 px at 120 dpi: 24, not 24.0000004)
    Sample s; s.pointer = pointer; s.front = front; s.restored = restored; s.scrollbar = side == Side::Right;
    s.depth = dip(side == Side::Left ? p.x - p.left : p.right - 1 - p.x);   // the edge pixel is 0 on both sides
    s.y = dip(p.y - p.top); s.top = topDip; s.bottom = dip(p.bottom - p.top);
    s.pinned = !p.monitorBeyond && (side == Side::Left ? p.x <= p.monitorLeft && p.left <= p.monitorLeft
                                                       : p.x >= p.monitorRight - 1 && p.right >= p.monitorRight);
    return s;
}
}
// The column over the page in Focus: shown or not, and why. Pure (the host samples the pointer every ~30 ms).
struct FocusReveal {
    bool open = false;
    bool pinned = false;          // opened by Ctrl+Maj+, (or for the address): stays until the shortcut again or Échap
    bool wide = false;            // opened for the address in the compact layout: the complete column (it has the field)
    bool armed = true;            // false after a press, or the column sent away with the pointer on the edge, until it is seen off it
    double zoneSinceMs = -1;      // the pointer on the edge zone (any kind) since (-1: not there)
    double edgeSinceMs = -1;      // on its Edge / Pinned part since
    double outSinceMs = -1;       // shown: the pointer out of its hold since
    EdgeZone::Kind by = EdgeZone::Kind::None;   // what brought it last (log)
    // One sample: `kind` the edge zone under the pointer (EdgeZone::Classify), `holds` the pointer keeps the shown column
    // (EdgeZone::Holds), `buttons` a mouse button down, `hold` something else keeps it. True when `open` changed.
    bool Pointer(double now, EdgeZone::Kind kind, bool holds, bool buttons, bool hold) {
        namespace E = EdgeZone;
        if (!open) {
            if (buttons) armed = false;
            else if (kind == E::Kind::None) armed = true;
            if (!armed || kind == E::Kind::None) { zoneSinceMs = edgeSinceMs = -1; return false; }
            if (zoneSinceMs < 0) zoneSinceMs = now;
            if (kind == E::Kind::Rest) edgeSinceMs = -1; else if (edgeSinceMs < 0) edgeSinceMs = now;
            const double wait = kind == E::Kind::Pinned ? E::pinnedMs : E::edgeMs;
            if (now - zoneSinceMs < E::restMs && (edgeSinceMs < 0 || now - edgeSinceMs < wait)) return false;
            open = true; pinned = wide = false; by = kind; zoneSinceMs = edgeSinceMs = outSinceMs = -1; return true;
        }
        if (pinned || holds || hold) { outSinceMs = -1; return false; }
        if (buttons) { Close(); return true; }   // a press outside it: at once
        if (outSinceMs < 0) outSinceMs = now;
        if (now - outSinceMs < E::graceMs) return false;
        open = wide = false; outSinceMs = -1; return true;
    }
    // The shortcut: in (pinned) / out.
    void Toggle() { if (open) Close(); else { open = pinned = true; wide = false; zoneSinceMs = edgeSinceMs = outSinceMs = -1; by = EdgeZone::Kind::None; } }
    // The address needs the field: in, pinned; `compact`: the complete column.
    void ForAddress(bool compact) { if (!open) { open = pinned = true; zoneSinceMs = edgeSinceMs = outSinceMs = -1; by = EdgeZone::Kind::None; } else pinned = true; wide = wide || compact; }
    // Away (Échap, the shortcut, a press outside, Focus or the layout changed): the edge waits for the pointer to leave it.
    void Close() { open = pinned = wide = false; armed = false; zoneSinceMs = edgeSinceMs = outSinceMs = -1; }
};
// The compact « » » popover (« compact, 40 »): all the bookmarks, 4 right of the column, top on the « » » tile
// (moved up to stay in the window), the unfolded grid inside (5 rows, then scrolling).
struct PopoverLayout { Box box; Grid grid; Box divider, manage; };
inline PopoverLayout ComputePopover(float column, const Box& anchor, int bookmarks, float scroll, float windowHeight) {
    namespace P = Popover; PopoverLayout p;
    const float inner = P::width - 2 * (P::border + P::pad);
    const Grid probe = MakeGrid(0, 0, inner, bookmarks, Complete::openRows, 0, 1e9f, P::columns);
    const float foot = P::footGap + P::divider + P::dividerGap + P::manage;
    const float h = 2 * (P::border + P::pad) + probe.view.Height() + foot;
    const float top = std::max(Zone::inset, std::min(anchor.top, windowHeight - Zone::inset - h));
    p.box = {column + P::gapX, top, column + P::gapX + P::width, top + h};
    p.grid = MakeGrid(p.box.left + P::border + P::pad, top + P::border + P::pad, inner, bookmarks, Complete::openRows, scroll, 1e9f, P::columns);
    const float l = p.box.left + P::border + P::pad, dy = p.grid.view.bottom + P::footGap;
    p.divider = {l, dy, l + inner, dy + P::divider};
    p.manage = {l, p.divider.bottom + P::dividerGap, l + inner, p.divider.bottom + P::dividerGap + P::manage};
    return p;
}
// Tile index under (x, y) in a grid (clipped by its view), -1 elsewhere.
inline int TileAt(const Grid& g, float x, float y) {
    if (!g.view.Contains(x, y)) return -1;
    for (int i = 0; i < static_cast<int>(g.tiles.size()); ++i) if (g.tiles[i].Contains(x, y)) return i;
    return -1;
}

// Row index under (x, y): a tab (0..tabs-1), `tabs` for the « + » row, -1 elsewhere (rows clipped by the view).
inline int RowAt(const Layout& L, float x, float y) {
    for (int i = 0; i < L.pinned; ++i) if (L.tabs[i].Contains(x, y)) return i;
    if (!L.tabsView.Contains(x, y)) return -1;
    for (int i = L.pinned; i < static_cast<int>(L.tabs.size()); ++i) if (L.tabs[i].Contains(x, y)) return i;
    return L.newTab.Contains(x, y) ? static_cast<int>(L.tabs.size()) : -1;
}
// Drop slot while dragging a tab vertically: the row whose middle the pointer passed (0..tabs-1).
inline int DropSlot(const Layout& L, float y) {
    const int n = static_cast<int>(L.tabs.size());
    if (n <= 0) return 0;
    int slot = std::min(L.pinned, n - 1);   // a row never lands among the tiles
    for (int i = L.pinned; i < n; ++i) if (y >= (L.tabs[i].top + L.tabs[i].bottom) / 2) slot = i;
    return slot;
}
// Drop slot of a dragged pinned tile: the tile whose centre is nearest the pointer.
inline int TileSlot(const Layout& L, float x, float y) {
    int slot = 0; float best = 1e18f;
    for (int i = 0; i < L.pinned; ++i) { const Box& b = L.tabs[i]; const float dx = x - (b.left + b.right) / 2, dy = y - (b.top + b.bottom) / 2, d = dx * dx + dy * dy; if (d < best) { best = d; slot = i; } }
    return slot;
}
// Scroll that brings row `i` fully into the view (unchanged when it already is).
inline float ScrollToShow(const Layout& L, int i) {
    if (i < L.pinned || i >= static_cast<int>(L.tabs.size())) return L.scroll;
    const Box& r = L.tabs[i]; float s = L.scroll;
    if (r.top < L.tabsView.top) s -= L.tabsView.top - r.top;
    else if (r.bottom > L.tabsView.bottom) s += r.bottom - L.tabsView.bottom;
    return std::clamp(s, 0.f, L.maxScroll);
}

// ---- Row motion (#127, parity point 3) ---------------------------------------------------------------------------
// The tab strip's open / close model (Motion::TabStripMotion, src/tab-motion.h) runs unchanged on the vertical axis: the
// row height stands for the tab width, the row gap for the tab gap. Each row is presented at its cumulative slot, so an
// opening row grows to its full height and pushes the rows under it (and « + Nouvel onglet »); a closing row leaves a
// ghost at full height in its old place that blurs out while its slot collapses and the rows under it glide up. Same
// springs (.30 s open, .22 s close), 150 ms exit, reduced motion as the strip. Hit regions stay on the functional layout.
struct RowMetrics { float lead = 0, row = 0, gap = 0; };
inline RowMetrics Rows(Mode m) { return m == Mode::Complete ? RowMetrics{Complete::tabGap, Complete::tabRow, Complete::tabGap} : RowMetrics{Compact::tabsLead - 1, Compact::tabRow, Compact::tabGap}; }
// A row at content-space `slot` (cumulative, before the list's scroll), `presence` of its height (1 at rest).
inline Box ShownRow(const Layout& L, float slot, float presence, float scroll) {
    const auto m = Rows(L.mode); const float t = L.tabsView.top + m.lead + slot - scroll;
    return {L.tabsView.left, t, L.tabsView.right, t + m.row * std::clamp(presence, 0.f, 1.f)};
}

// ---- Fold animation (#127 motion spec §2, Designer) -----------------------------------------------------------------
// t = 1 complete, 0 compact, on a spring (damping 1, response .35 s; Apple's model, as Motion::Spring): interruptible, a
// new target starts from the presented value and velocity, so a reversal never jumps. The page follows on the same
// frame (the host lays it out from ColumnWidth). Folding: the titles fade out over the first 80 ms, the column keeps the
// complete layout for those 80 ms, then the compact one (its tiles and buttons glide to their places: Chrome's morph).
// Unfolding: the complete layout at once, the titles fading in over 120 ms once the width passes 70 %. A gesture can
// throw it (the edge released under 160: damping .85 with the pointer's velocity). An edge drag crossing 160 runs it too
// (#143: it jumped), toward the pointer's width (`panel` follows it every frame). Reduced motion: at once.
inline double EaseOut(double x) { x = std::clamp(x, 0.0, 1.0); const double u = 1 - x; return 1 - u * u * u; }
struct Fold {
    Mode target = Mode::Complete; double startMs = -1; float from = 1, velocity = 0, damping = 1, titlesAtStart = 1;
    double response = Timing::foldResponse, titlesFrom = -1; float panel = Complete::width;   // the complete width
    float Settled() const { return target == Mode::Complete ? 1.f : 0.f; }
    void Eval(double now, float& x, float& v) const {
        if (startMs < 0) { x = Settled(); v = 0; return; }
        const double t = std::max(0.0, (now - startMs) / 1000), w = 6.283185307179586 / response, c1 = from - Settled();
        double px, pv;
        if (damping >= .9999f) { const double c2 = velocity + w * c1, e = std::exp(-w * t); px = (c1 + c2 * t) * e; pv = (c2 - w * (c1 + c2 * t)) * e; }
        else { const double z = damping, wd = w * std::sqrt(1 - z * z), c2 = (velocity + z * w * c1) / wd, e = std::exp(-z * w * t), cs = std::cos(wd * t), sn = std::sin(wd * t);
            px = e * (c1 * cs + c2 * sn); pv = e * ((c2 * wd - z * w * c1) * cs - (c1 * wd + z * w * c2) * sn); }
        if (std::fabs(px) < 1e-3 && std::fabs(pv) < 1e-3 * w) { x = Settled(); v = 0; return; }
        x = static_cast<float>(Settled() + px); v = static_cast<float>(pv);
    }
    bool Moving(double now) const { if (startMs < 0) return false; float x, v; Eval(now, x, v); return x != Settled() || v != 0 || TitlesMoving(now); }
    // Width progress (0 compact .. 1 complete); a thrown fold may overshoot past the complete width a little, never under
    // the compact one.
    float Progress(double now) const { float x, v; Eval(now, x, v); return std::clamp(x, 0.f, 1.05f); }
    float ColumnWidth(double now) const { const float p = Progress(now); return Compact::width + (panel - Compact::width) * p; }
    // Which layout to draw: folding keeps the complete one for the titles' 80 ms, unfolding switches at once.
    bool CompleteLayout(double now) const { return target == Mode::Complete || (startMs >= 0 && now - startMs < Timing::titlesOutMs); }
    // Opacity of the complete column's titles and labels.
    bool TitlesMoving(double now) const {
        if (startMs < 0) return false;
        if (target == Mode::Compact) return now - startMs < Timing::titlesOutMs;
        return titlesFrom < 0 || now - titlesFrom < Timing::titlesInMs;
    }
    float Titles(double now) const {
        if (startMs < 0) return target == Mode::Complete ? 1.f : 0.f;
        if (target == Mode::Compact) return titlesAtStart * static_cast<float>(1 - std::clamp((now - startMs) / Timing::titlesOutMs, 0.0, 1.0));
        if (titlesFrom < 0) return 0.f;   // under 70 % of the width: no titles yet
        return static_cast<float>(std::clamp((now - titlesFrom) / Timing::titlesInMs, 0.0, 1.0));
    }
    // Every frame: the titles' fade-in starts when the width passes 70 %.
    void Update(double now) { if (target == Mode::Complete && startMs >= 0 && titlesFrom < 0 && Progress(now) >= .7f) titlesFrom = now; }
    // `velocity` (progress per second) and `damping`: a thrown fold (the edge released with momentum); 0 / 1 otherwise.
    void Set(Mode m, double now, bool animate, float throwVelocity = 0, float throwDamping = 1) {
        if (m == target && startMs < 0) return;
        float x, v; Eval(now, x, v);
        titlesAtStart = Titles(now);
        target = m;
        if (!animate) { startMs = -1; from = Settled(); velocity = 0; titlesFrom = -1; return; }
        from = x; velocity = throwVelocity != 0 ? throwVelocity : v; damping = throwDamping; response = throwDamping < 1 ? Timing::throwResponse : Timing::foldResponse;
        startMs = now; titlesFrom = -1;
    }
    void Settle(double now) { if (startMs >= 0 && !Moving(now)) startMs = -1; }
};

// ---- Hover to open (compact; Focus later) -------------------------------------------------------------------------
// The pointer resting 400 ms on the compact column opens the complete column over the page; it closes as soon as the
// pointer leaves the opened column. A press, a drag or a menu keeps it open while it lasts (`Hold`).
struct Hover {
    double enteredMs = -1; bool open = false; int holds = 0;
    void Enter(double now) { if (enteredMs < 0 && !open) enteredMs = now; }
    void Leave() { enteredMs = -1; if (holds <= 0) open = false; }
    bool Due(double now) const { return !open && enteredMs >= 0 && now - enteredMs >= Timing::hoverMs; }
    double Remaining(double now) const { return enteredMs < 0 || open ? -1 : std::max(0.0, Timing::hoverMs - (now - enteredMs)); }
    void Open() { open = true; enteredMs = -1; }
    void Close() { open = false; enteredMs = -1; holds = 0; }
};

}}  // namespace NativeChrome::Sidebar
