#pragma once
#include "i18n.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace NativeChrome::Design {
// The three directions of the interface (Réglages › Apparence › Disposition), one set of tokens each.
// `kUiDirection` is the theme constant every surface reads; SetDirection (end of this file) switches it at run time and
// moves the geometry, the ramp and the parent levels with it. The rules are in DESIGN.md.
//   Classic   « Classique aéré »: the open tab, the address and the bookmarks are ONE piece on the frame.
//   Frameless « Cadre effacé »:   one 40 DIP row (navigation, address, tabs, tools, window buttons).
//   Rail      « Rail vertical »:  the tabs in the compact column (BrowserSettings::TabsPosition::Compact).
enum class UiDirection { Classic, Frameless, Rail };
inline UiDirection kUiDirection=UiDirection::Classic;
// Values are DIPs; native DPI scaling happens only at the render boundary.
// Surfaces are LEVELS (0 black .. 1 the text white), never painted as greys: every level goes through Tone() below, which
// lays them on the window's ramp (Palette::Ramp8, made from the eight colours of a theme). Each named level is an anchor
// of that ramp, so it lands exactly on its colour. « Une seule pièce »: the frame is LIGHTER than the piece.
//   canvas   the frame: window edges, tab row             tabHover / tabPress   a tab, a window button under the pointer
//   piece    open tab + address + bookmarks + panels      field    what is hollowed in it (fields, cards)
//   raised   a button or a card on the piece              hover / pressed       under the pointer, held
//   selected the chosen row, segment, open button         line     the 1 DIP separators
// Levels 23 to 27 belong to the frame and 29 to 62 rise from the piece: never mix across that gap (blend the two colours).
namespace Surface {
inline constexpr float veil=14/255.f, canvas=23/255.f, tabHover=24/255.f, tabPress=25/255.f, line=27/255.f;
inline constexpr float piece=29/255.f, panel=piece, menu=piece, pair=31/255.f, field=33/255.f, raised=41/255.f;
inline constexpr float hover=51/255.f, selected=58/255.f, pressed=62/255.f;
inline constexpr float separatorOpacity=77/255.f;
}
// Text roles are opacities of the text white (Palette::text) over the surface under them. Secondary and muted carry
// the muted ink #A99FBC: >= 4.5:1 on the piece, the lightest surface text sits on.
namespace Text {
inline constexpr float primary=1, secondary=.68f, muted=.62f, disabled=.42f, address=secondary;
inline constexpr float label=.86f;   // the second ink #CFC5DE: the bookmarks bar's names
}
namespace Space {
inline constexpr float xs=4, sm=6, md=8, lg=16;
// Between two controls 4 DIP, between two groups 8, between two tabs 4 (space alone separates them).
inline constexpr float controlGap=xs, groupGap=md, tabGap=4;
}
// The corners: the four are the same on every surface. A surface gives
// ONE radius; Chrome::Round / FillBox / FocusRing draw the shape.
// 10 controls and rows, 14 fields and thumbnails, 14 floating surfaces, 10 the open tab and the page. Under 7 (key caps,
// checks) the four corners are the same; a circle stays a circle.
// Control / field / panel / popup can be changed at run time by fae-theme.json (« radius »).
namespace Radius { inline float control=10, field=14, panel=12, popup=12; inline constexpr float inset=4;
// The other names follow the theme's four: a reference, never a copy.
inline float &button=control, &r8=control, &tab=control, &page=control, &r12=panel, &surface=field;
inline constexpr float r4=4, join=8, leafFrom=7;
inline constexpr float Sharp(float round){return round;}   // the four corners are the same
// A radius written as a number: never rounder than a theme that sharpened its corners (all four at 0: square). A circle
// (`w`, `h` given) stays a circle. Nuit violette's own 14 caps nothing.
inline float Cap(float r,float w=0,float h=0){if(w>0&&std::fabs(w-h)<1&&r>=h/2-1)return r;const float m=std::max({control,field,panel,popup});return m>=14?r:std::min(r,m);}
// A corner whose design number is none of the four (8 on a small button, 4 on a key cap): that number while `control` is the
// design's 10, else as much sharper or rounder as `control` is. A shape round by nature (a dot, an avatar, a scroll bar, a
// progress line) is written as a plain number instead: it stays round.
inline float Of(float written){return control*written/10;}
struct Corner{float written;constexpr explicit Corner(float w):written(w){}operator float()const{return Of(written);}};
// The same four for Fae's own pages (their :root): `--rc` controls, `--rf` fields and pictures, `--rp` panels.
inline std::wstring Css(){auto px=[](const wchar_t* k,float v){return k+std::to_wstring(std::lround(v))+L"px;";};return px(L"--rc:",control)+px(L"--rf:",field)+px(L"--rp:",panel);} }
namespace Size {
inline constexpr float control=32, compact=24, icon=16, windowIcon=10;
inline constexpr float glyph=20, glyphSmall=18;   // Fae's icons (src/fae-icons.h): the bars and menus, the buttons
// `tab` is the natural (widest) tab of a normal window, `tabWide` of a large one (>= `large`); crowded strips shrink tabs
// down to `tabMin`, a favicon-only tab, which is also a pinned tab's width.
inline constexpr float pinSep=12;
inline float pinTile=46, pinSquare=48, pinIcon=20;   // a pinned tab: a tile, apart from the others (the strip's, the column's)
// fae-theme.json « size.pinned » (0: the design's).
inline float pinTheme=0,pinChosen=0;   // fae-theme.json wins over Réglages
inline void PinApply(){const float s=pinTheme>0?pinTheme:pinChosen;pinTile=s>0?s:46;pinSquare=s>0?s:48;pinIcon=s>0?std::clamp(std::round(s*20/46),12.f,28.f):20;}
inline void PinSize(float theme){pinTheme=theme;PinApply();}
inline void PinChoice(float chosen){pinChosen=chosen;PinApply();}
inline constexpr float large=1500, tab=180, tabWide=215, tabPitch=tab+Space::tabGap, closeSlot=24;
inline constexpr float Tab(float width){return width>=large?tabWide:tab;}
// The active tab keeps this much while the others shrink: its title stays read.
// Once the others would fall under `tabTight`, it gives them room itself, down to `tabActiveTight`.
inline constexpr float tabActive=168, tabActiveTight=130, tabTight=100;
inline constexpr float tabMin=36;
// An ordinary tab never gets narrower: its title stays read, past that the strip scrolls. `tabMin` is a pinned tab.
inline constexpr float tabFloor=88;
// Below `tabCloseAll` tabs drop the close slot so the title keeps the room (middle
// click, context menu and Ctrl+W still close); below `tabIconOnly` a tab is just
// its centred favicon.
inline constexpr float tabCloseAll=88, tabIconOnly=64;
// The close slot ends 6 DIP before the tab's edge, centred on the row like the favicon.
inline constexpr float closeInset=6, tabPad=10, tabTitleGap=8;
// Under `tabNarrow` a tab gives its title every point it can: tighter ends.
inline constexpr float tabNarrow=140, tabPadNarrow=8, tabEndNarrow=4;
// Focus ring: exactly 1 DIP white. Pointer focus keeps the user-chosen subtle
// 10% alpha; keyboard focus (Tab, arrows, shortcuts) rises to 50% so it meets
// WCAG 1.4.11 (>= 3:1) on every chrome surface it crosses (issue #3).
inline constexpr float focusStroke=1;
}
namespace AddressLoading { inline constexpr float opacity=.08f; }
// Danger tone (#FF968A): an invalid certificate,
// "Effacer les données…". Always paired with an icon and a label, never alone.
namespace Danger { inline constexpr unsigned long windowClose=0xC42B1C; inline float r=1, g=.588f, b=.541f; inline constexpr float plate=.14f;   // r, g, b: fae-theme.json « danger » (Set)
inline void Set(long rgb){r=rgb<0?1.f:(rgb>>16&255)/255.f;g=rgb<0?.588f:(rgb>>8&255)/255.f;b=rgb<0?.541f:(rgb&255)/255.f;} }
// Accent (design --color-browser-accent #3E67FF): the text caret of every native field,
// later the user-chosen highlight. One accessor so a future "Couleur d'accentuation"
// setting only calls SetAccent (the value persists in `settings` as accent=#RRGGBB).
struct Rgb { float r, g, b; };
// A colour with alpha that converts to D2D1_COLOR_F (or any {r,g,b,a} aggregate) without pulling d2d1.h in here.
struct Rgba { float r, g, b, a;
    template<class C,class=decltype(C{0.f,0.f,0.f,0.f})> constexpr operator C() const { return C{r,g,b,a}; } };
inline constexpr Rgb Hex(unsigned long v){return {((v>>16)&255)/255.f,((v>>8)&255)/255.f,(v&255)/255.f};}
inline constexpr Rgba HexA(unsigned long v,float a=1){return {((v>>16)&255)/255.f,((v>>8)&255)/255.f,(v&255)/255.f,a};}
// The one source of the chrome's colours (the mock-up's jetons.json). A theme is eight colours; the inks, the
// lavender and the peach are the same in every theme. Never a beige nor a pale yellow.
namespace Palette {
inline constexpr unsigned long text=0xF7F3FC, text2=0xCFC5DE, muted=0xA99FBC, disabled=0x6F6488, icon=0xE4DCEF;
inline constexpr unsigned long peach=0xFFA98A;      // the logo's; elsewhere: progress, the present moment, the main action
inline constexpr unsigned long onPeach=0x2A1A12;    // text on a peach fill (9:1)
inline constexpr unsigned long lavender=0xC9B6FF;   // focus, caret, a switch that is on, a volume, folders, Hermès
inline constexpr unsigned long onLavender=0x1A1522; // text on a lavender fill
inline constexpr unsigned long selection=0x5B4A86;  // text selection under white text (7.6:1)
inline constexpr float fieldRing=0, panelBorder=.08f, accentPlate=.12f;
struct Theme { unsigned long frame, piece, tab, hollow, line, hover, press, chosen; };   // jetons: cadre, piece, onglet, creux, trait, survol, appui, choisi
inline constexpr int themeCount=6;
inline constexpr Theme themes[themeCount]={
    {0x2B2340,0x1A1522,0x3B3251,0x28203B,0x352D4B,0x403757,0x51486A,0x504472},    // Nuit violette
    {0x4A2140,0x24131F,0x573051,0x431E3A,0x532B4B,0x5B3657,0x69476A,0x674372},    // Prune
    {0x3D1F52,0x1E1129,0x4B2F62,0x371C4B,0x46295C,0x503467,0x5F4578,0x5D417F},    // Aubergine
    {0x51478C,0x272145,0x5D5396,0x49407F,0x594F93,0x61579A,0x6F64A5,0x6C5FAA},    // Lavande
    {0x1F3363,0x11182F,0x304171,0x1C2E5A,0x2A3C6C,0x354576,0x485585,0x47508C},    // Minuit
    {0x2C2A33,0x151419,0x3C3945,0x28262E,0x36343F,0x413D4B,0x524E60,0x514968}};   // Encre
inline constexpr const char* themeIds[themeCount]={"nuit","prune","aubergine","lavande","minuit","encre"};   // the setting's values
inline constexpr Theme privateTheme={0x232B52,0x12162B,0x333962,0x20274B,0x2E355C,0x393E67,0x4B4E78,0x4A4A7F};   // a private window: blue, whatever the theme
inline int& ThemeIndex(){static int index=0;return index;}   // the setting « colorTheme » (0: Nuit violette)
inline constexpr unsigned long frame=themes[0].frame, piece=themes[0].piece, plate=frame, field=themes[0].hollow, panel=piece, menuEdge=themes[0].line;
// A private window: its own identity, never mistaken for a normal one.
inline bool& PrivateNight(){static bool on=false;return on;}
struct Anchor { int level; unsigned long rgb; };
constexpr unsigned long MixHex(unsigned long a,unsigned long b,int percent){unsigned long out=0;for(int s=0;s<=16;s+=8){const long x=(a>>s)&255,y=(b>>s)&255;out|=(unsigned long)(x+(y-x)*percent/100)<<s;}return out;}
inline constexpr int anchorCount=16;
struct RampTable { Anchor a[anchorCount]; constexpr const Anchor* begin()const{return a;} constexpr const Anchor* end()const{return a+anchorCount;} };
// A level is a ROLE, not a brightness (see Surface).
constexpr RampTable Ramp8(const Theme& t){return {{{0,0x000000},{14,MixHex(t.piece,0x000000,32)},{23,t.frame},{24,t.tab},{25,t.press},{27,t.line},{29,t.piece},{31,MixHex(t.piece,t.hollow,50)},{33,t.hollow},
    {41,t.frame},{51,t.hover},{58,t.chosen},{62,t.press},{128,0x8D83A1},{179,text2},{255,text}}};}
inline constexpr RampTable night=Ramp8(themes[0]), privateNight=Ramp8(privateTheme);
inline constexpr RampTable themeRamps[themeCount]={night,Ramp8(themes[1]),Ramp8(themes[2]),Ramp8(themes[3]),Ramp8(themes[4]),Ramp8(themes[5])};
constexpr Rgb RampOf(const Anchor* a,int N,float level){
    const float x=std::clamp(level,0.f,1.f)*255;
    for(int i=1;i<N;++i)if(x<=a[i].level||i==N-1){const float t=std::clamp((x-a[i-1].level)/float(a[i].level-a[i-1].level),0.f,1.f);
        const Rgb p=Hex(a[i-1].rgb),q=Hex(a[i].rgb);return {p.r+(q.r-p.r)*t,p.g+(q.g-p.g)*t,p.b+(q.b-p.b)*t};}
    return Hex(a[N-1].rgb);
}
constexpr Rgb Ramp(const RampTable& t,float level){return RampOf(t.a,anchorCount,level);}
// The look in use when it is not one of Fae's own themes (src/chrome-theme.h builds it): a Chrome theme and/or
// fae-theme.json give their own ramp (same levels, levels strictly increasing) and inks; -1 / empty: Fae's own.
// Never in a private window (its own night).
struct Live { std::vector<Anchor> ramp; long icon=-1, lavender=-1, peach=-1, neon=-1, success=-1, warning=-1, info=-1, danger=-1; };   // the last five: fae-theme.json only
inline Live& Current(){static Live live;return live;}
inline unsigned& Generation(){static unsigned n=0;return n;}   // counts the looks laid (ApplyLook): what keeps a colour from one frame to the next reads it again
inline unsigned long IconInk(){return Current().icon>=0?(unsigned long)Current().icon:icon;}
inline unsigned long LavenderInk(){return Current().lavender>=0?(unsigned long)Current().lavender:lavender;}
inline unsigned long PeachInk(){return Current().peach>=0?(unsigned long)Current().peach:peach;}
}
// The interface font (fae-theme.json « font »): a family installed on Windows (empty: the bundled
// Geist) and a scale applied to every text size. Text layouts made before a change are dropped (FontGeneration).
inline std::wstring& FontFamily(){static std::wstring family;return family;}
inline float& FontScale(){static float scale=1;return scale;}
inline int& FontGeneration(){static int generation=0;return generation;}
// A neutral level (a Surface:: token, a Text:: white, or any legacy grey) on the window's night ramp.
inline Rgb ToneRgb(float level){if(Palette::PrivateNight())return Palette::Ramp(Palette::privateNight,level);const auto& live=Palette::Current().ramp;if(live.size()>=2)return Palette::RampOf(live.data(),(int)live.size(),level);
    return Palette::Ramp(Palette::themeRamps[std::clamp(Palette::ThemeIndex(),0,Palette::themeCount-1)],level);}
inline Rgba Tone(float level,float alpha=1){const Rgb c=ToneRgb(level);return {c.r,c.g,c.b,alpha};}
// A 0xRRGGBB literal: a neutral grey is toned like its level, a real colour passes unchanged.
inline Rgba ToneHex(unsigned long rgb,float alpha=1){const unsigned long r=(rgb>>16)&255,g=(rgb>>8)&255,b=rgb&255;
    return r==g&&g==b?Tone(r/255.f,alpha):Rgba{r/255.f,g/255.f,b/255.f,alpha};}
inline Rgba Peach(float alpha=1){return HexA(Palette::PeachInk(),alpha);}
inline Rgba Lavender(float alpha=1){return HexA(Palette::LavenderInk(),alpha);}
// The focus ring's ink: lavender for the keyboard, white 10 % for the pointer (Focus:: opacities below).
inline Rgba FocusInk(bool keyboard);
namespace Accent {
inline constexpr unsigned long defaultRgb=Palette::peach;
inline constexpr float caretOpacity=.9f;   // design #3E67FFE6 / #FF7B6EE6
inline Rgb& Current(){static Rgb value=Hex(defaultRgb);return value;}
// Settled: the fill the window is going to (the stored profile colour), never a step of the 120 ms profile fade.
// Current()/Get() is the fill ON SCREEN (it follows the fade); what must not move with the fade (a value handed to a
// page script, a capture's fill removal) reads Settled(). SetAccents (profiles-integration.h) keeps both.
inline Rgb& SettledCurrent(){static Rgb value=Hex(defaultRgb);return value;}
inline void Set(unsigned long rgb){Current()={((rgb>>16)&255)/255.f,((rgb>>8)&255)/255.f,(rgb&255)/255.f};SettledCurrent()=Current();}
inline Rgb Get(){return Current();}
inline Rgb Settled(){return SettledCurrent();}
// Ink: the accent as a foreground on the dark chrome (progress, download ring and ripple, checks).
// The reference blue by default; a coloured profile sets its OKLCH L .78 ink.
inline Rgb& InkCurrent(){static Rgb value=Hex(defaultRgb);return value;}
inline void SetInk(unsigned long rgb){InkCurrent()={((rgb>>16)&255)/255.f,((rgb>>8)&255)/255.f,(rgb&255)/255.f};}
inline Rgb Ink(){return InkCurrent();}
// Filled accent controls under white text (primary buttons, « Créer le profil »): rest / hover / pressed are
// ALL derived from the fill on screen (the window's profile fill, or a draft's), never from fixed colours: a
// coloured profile keeps its hue under the pointer (user report 2026-11-14: hover went back to the old blue via
// the legacy #5779FF / #3557D6 pair). Hover and press DEEPEN the fill (mixed toward black, hue kept): profile
// fills are solved at the lightest L where white text is >= 4.6:1, so any lightening would break the 4.5:1
// minimum (the legacy #5779FF itself is ~3.7:1). Each state is then clamped to white >= 4.5:1, and every
// interpolation between rest, hover and pressed stays on the same darkening line (contrast never below the
// lower of its ends). Read per paint: a profile switch or colour edit repaints the new hue at once.
inline constexpr float minWhiteContrast=4.5f, hoverDeepen=.08f, pressedDeepen=.16f;
struct States{Rgb rest,hover,pressed;};
inline float Linear(float c){return c<=.04045f?c/12.92f:std::pow((c+.055f)/1.055f,2.4f);}
inline float Luminance(Rgb c){return .2126f*Linear(c.r)+.7152f*Linear(c.g)+.0722f*Linear(c.b);}
inline float WhiteContrast(Rgb c){return 1.05f/(Luminance(c)+.05f);}
inline Rgb Deepen(Rgb c,float k){k=std::clamp(k,0.f,1.f);return {c.r*(1-k),c.g*(1-k),c.b*(1-k)};}
inline Rgb Mix(Rgb a,Rgb b,float t){t=std::clamp(t,0.f,1.f);return {a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t};}
// A light fill (the default peach) carries dark text (OnFill): its states deepen by k only, never toward white text.
inline bool LightFill(Rgb c){return WhiteContrast(c)<(Palette::Current().neon>=0?minWhiteContrast:3);}   // neon theme: dark ink as soon as white fails
inline Rgb Reach(Rgb fill,float k){Rgb c=Deepen(fill,k);if(LightFill(fill)){if(Palette::Current().neon>=0)return {fill.r+(1-fill.r)*k,fill.g+(1-fill.g)*k,fill.b+(1-fill.b)*k};return c;}while(WhiteContrast(c)<minWhiteContrast&&k<.9f){k+=.01f;c=Deepen(fill,k);}return c;}
// Text and glyphs drawn ON a filled accent: white on a profile fill (solved for white >= 4.6:1), the deep night ink
// #2A1A12 on the light peach (>= 7:1 in every state).
inline Rgb OnFill(Rgb fill){return LightFill(fill)?Hex(Palette::onPeach):Rgb{1,1,1};}
inline Rgba OnFillA(Rgb fill,float a=1){const Rgb c=OnFill(fill);return {c.r,c.g,c.b,a};}
inline States StatesOf(Rgb fill){return {fill,Reach(fill,hoverDeepen),Reach(fill,pressedDeepen)};}
// The colour painted for hover / press progress (0..1, animated): rest -> hover, then -> pressed.
inline Rgb StateColor(Rgb fill,float hover,float press){const auto s=StatesOf(fill);return Mix(Mix(s.rest,s.hover,hover),s.pressed,press);}
// Text selection in the address field (user request 2026-11-15): the window's profile colour as a FILL under white
// text. Unlike Current() it never falls back to the reference blue for the neutral « Personnel »: that profile
// selects in its own grey (#747474, ProfileColor::NeutralFill). Private windows / no profile keep the reference
// blue (their own identity). Follows the 120 ms profile fade with the fill (profiles-integration.h SetAccents);
// read per paint through Selection(), clamped so white stays >= 4.5:1 at every step of the fade.
inline Rgb& SelectionCurrent(){static Rgb value=Hex(Palette::selection);return value;}
inline Rgb Selection(){const Rgb f=SelectionCurrent();Rgb c=f;for(float k=0;WhiteContrast(c)<minWhiteContrast&&k<.9f;){k+=.01f;c=Deepen(f,k);}return c;}
}
inline Rgb DangerRgb(){return {Danger::r,Danger::g,Danger::b};}
// The top bar's rows (client DIP), set by the direction (SetDirection). Classic: the tab row 0..44, the address 44..82, the
// bookmarks 84..112; the page starts at 114, 84 without the bookmarks. Frameless: one 40 DIP row, the page at 41 (71 with
// the bookmarks). `controlTop` is the toolbar buttons' top, `field*` the address.
namespace Vertical {
inline float rowBottom=44, toolbarBottom=82, controlTop=48, fieldTop=48, fieldBottom=80;
inline constexpr float bandRow=30, bandItem=28, bandExtra=bandRow;
inline float top=84, bandTop=top, bandBottom=bandTop+bandItem;
inline float ContentTop(bool band){return top+(band?bandExtra:0);}
// Where the docked drawers start (client DIP): under the top bar, its bookmarks included (the drawers never
// cover them), or under the column's window bar. Set by the host with the layout; the drawers read it as they place themselves.
inline float& DrawerTopValue(){static float value=top;return value;}
inline float DrawerTop(){return DrawerTopValue();}
}
// Address bar (issue #20). The indicator lives in a 24 DIP slot 4 DIP inside the
// field, the same lane as the suggestion icons; text starts at 32 DIP.
namespace Address {
inline constexpr float slotInset=Space::xs, slot=Size::compact, textInset=slotInset+slot+Space::xs; // 4, 24, 32
inline constexpr float chipIcon=14, chipPadLeft=Space::xs, chipPadRight=Space::md, chipPlate=.06f; inline constexpr Radius::Corner chipRadius{4};
inline constexpr float divider=Space::md, fade=24, primary=Text::primary, secondary=Text::secondary;
// « Local » pill (AddressBar::Security::Local):
// 20 high, padding-inline 5, radius 4, gap 4, Phosphor « monitor » (bold) 14, « Local » 13/16 regular; in the field it sits
// 6 after the field's edge, then 6, the 1 × 10 divider, 6, the address. Its colours follow the profile: src/local-pill.h
// (LocalPill::For(ink, inField)), solid, for the #292929 field and for #127's compact bar on #171717 (its row: padding 10).
inline constexpr float localHeight=20,localPad=5,localGap=4,localIcon=14,localText=13,localLead=Space::sm,localDivider=Space::sm; inline constexpr Radius::Corner localRadius{4};
// Phosphor « monitor » (bold), 256 view box.
inline constexpr char monitorPath[]="fae:ecran";
}
namespace Focus {
inline constexpr float color=1, pointerOpacity=.10f, keyboardOpacity=.50f, stroke=Size::focusStroke;
inline constexpr float Opacity(bool keyboard){return keyboard?keyboardOpacity:pointerOpacity;}
// Keyboard focus is the lavender (>= 5:1 on every surface); pointer focus stays the quiet white.
inline constexpr float ringOpacity=1;
}
inline Rgba FocusInk(bool keyboard){return keyboard?Lavender(Focus::ringOpacity):Tone(1,Focus::pointerOpacity);}
static_assert(Size::tabPitch-Size::tab==Space::tabGap,"visible tab gap equals toolbar gap");
static_assert(Size::focusStroke==1,"focus stroke is the user-chosen 1 DIP");

// Pure tab-strip geometry (DIPs). Renderers and hit testing call these so
// visible gaps, hit areas and overflow capacity can never drift apart.
struct Box { float left, top, right, bottom; };
// The page in the top bar's layout: it continues the piece down to 8 DIP from the window's edges, square at the top (the
// bookmarks run into it), 10 at the two bottom corners. In fullscreen it covers the window.
namespace Page { inline constexpr float inset=8; inline float &bottomLeft=Radius::page, &bottomRight=Radius::page; }
namespace Viewport {
inline constexpr float inset=Page::inset;
inline Box Bounds(float width,float height,bool band=false){return {inset,Vertical::ContentTop(band),std::max(inset,width-inset),std::max(Vertical::ContentTop(band),height-inset)};}
}
// The piece: the open tab, the address row and the bookmarks drawn as one shape on the frame.
namespace Piece { inline constexpr float left=Page::inset, join=Radius::join; inline float &radius=Radius::tab; }
// The navigation buttons: three ghosts, 32 DIP, 2 apart, on the row's surface (no plate, no separator).
namespace Toolbar {
inline float backLeft=16; inline constexpr float gap=2, toolWidth=34, toolsRight=11;   // the tools: 34 DIP, 2 apart, their last glyph 18 DIP from the edge
inline float BackRight(){return backLeft+Size::control;}
inline float ForwardLeft(){return BackRight()+gap;}
inline float ForwardRight(){return ForwardLeft()+Size::control;}
inline float ReloadLeft(){return ForwardRight()+gap;}
inline float ReloadRight(){return ReloadLeft()+Size::control;}
inline float AddressLeft(){return ReloadRight()+Space::groupGap;}
inline constexpr float addressMax=760;   // the field, centred on the window
}
namespace TabStrip {
// `left` + tabGap is the first tab's edge: after the logo (Classic), after the field (Frameless: Chrome::Build).
inline float left=44;
inline float regionTop=0, regionBottom=44, top=6, bottom=38;   // the open tab goes on down to the row's bottom
inline float trailingReserve=129;   // the window buttons 125 + 4; the tools too when they share the row (Frameless)
// Width reserved before the first tab (private window: the « Privée » chip and its gap); 0 in a normal window.
inline float leading=0;
inline float Left(){return left+leading;}
// The tab's lower corners: square on the toolbar it opens onto, rounded when the tabs float in a single row.
inline bool Attached(){return kUiDirection!=UiDirection::Frameless;}
// Hit region: contiguous, gap belongs to the tab it precedes (no dead zone between tabs).
inline Box Region(int slot){return {left+Size::tabPitch*slot,regionTop,left+Size::tabPitch*(slot+1),regionBottom};}
inline Box Surface(int slot){return {left+Size::tabPitch*slot+Space::tabGap,top,left+Size::tabPitch*slot+Space::tabGap+Size::tab,bottom};}
inline constexpr Box CloseSlot(Box tab){const float cy=(tab.top+tab.bottom)/2;return {tab.right-Size::closeInset-Size::closeSlot,cy-Size::closeSlot/2,tab.right-Size::closeInset,cy+Size::closeSlot/2};}
inline constexpr bool Narrow(Box tab){return tab.right-tab.left<Size::tabNarrow;}
inline constexpr Box FaviconSlot(Box tab){const float cy=(tab.top+tab.bottom)/2,x=tab.left+(Narrow(tab)?Size::tabPadNarrow:Size::tabPad);return {x,cy-Size::icon/2,x+Size::icon,cy+Size::icon/2};}
// the title runs the full tab width (ends 8 DIP
// before the edge, cut at a word when too long: src/tab-title.h) and never changes width with hover/focus; when
// the close shows, the title dissolves over `titleFade` DIP before it (see Chrome::DrawTabs).
inline constexpr float titleFade=20;
inline constexpr Box TitleSlot(Box tab){return {FaviconSlot(tab).right+Size::tabTitleGap,tab.top,tab.right-(Narrow(tab)?Size::tabEndNarrow:Size::tabPad),tab.bottom};}
inline int Capacity(float width){const float room=width-trailingReserve-Left()-Space::controlGap-Size::control;return std::max(1,static_cast<int>(room/(Size::Tab(width)+Space::tabGap)));}
// Edge mask width: hidden tabs keep a peeking sliver under a canvas-coloured
// linear gradient on the side where they are, so overflow is never silent.
inline constexpr float fade=24, peek=Size::tabMin/2;
inline constexpr Box IconSlot(Box tab){const float x=(tab.left+tab.right-Size::icon)/2;const float cy=(tab.top+tab.bottom)/2;return {x,cy-Size::icon/2,x+Size::icon,cy+Size::icon/2};}
// Region width available to tab pitches before the new-tab button.
inline float Room(float width){return std::max(Size::tabMin+Space::tabGap,width-trailingReserve-Left()-Space::controlGap-Size::control);}
// Adaptive width: tabs share the room evenly between Size::Tab and tabMin, whole DIPs (the active one: Layout).
inline float TabWidth(float width,int count){if(count<=0)return Size::Tab(width);return std::clamp(std::floor(Room(width)/count-Space::tabGap),Size::tabMin,Size::Tab(width));}
// A laid-out, horizontally scrolled strip. Same invariants as the slot helpers
// above (6 DIP gap, contiguous regions, first tab at x44 when unscrolled), with
// `tab` adaptive and `scroll` shifting content under a [ViewLeft, ViewRight] clip.
struct Strip {
    int count=0; float tab=Size::tab, room=0, view=0, scroll=0;
    // The first `pinned` tabs are pinned: icon only, `tabMin` wide, no close, before the others.
    int pinned=0;
    // The active tab is `wide` (>= tab) when the others are under Size::tabActive; -1: none (or pinned).
    int selected=-1; float wide=Size::tab;
    // Tab groups: `lead` DIP before a tab for its group's chip; a `hidden` tab (collapsed group) takes no room.
    std::vector<float> lead; std::vector<char> hidden;
    bool Hidden(int i)const{return i>=0&&i<(int)hidden.size()&&hidden[i];}
    float Lead(int i)const{return i>=0&&i<(int)lead.size()?lead[i]:0.f;}
    float GroupShift(int i)const{float s=Lead(i);for(int j=0;j<i&&(j<(int)lead.size()||j<(int)hidden.size());++j)s+=Lead(j)-(Hidden(j)?Pitch():0.f);return s;}
    float Pitch()const{return tab+Space::tabGap;}
    static float PinPitch(){return Size::pinTile+Space::tabGap;}
    // Room for the separator line between the pinned tiles and the other tabs.
    float Sep()const{return pinned>0&&pinned<count?Size::pinSep:0.f;}
    bool Pinned(int i)const{return i>=0&&i<pinned;}
    float X(int i)const{return (i<pinned?PinPitch()*i:PinPitch()*pinned+Sep()+Pitch()*(i-pinned)+(selected>=pinned&&i>selected?wide-tab:0))+GroupShift(i);}   // content-space start of region i
    float W(int i)const{return Hidden(i)?0.f:Pinned(i)?Size::pinTile:i==selected?wide:tab;}
    // The region under content-space x (may be out of 0..count-1).
    int IndexAt(float x)const{
        if(!lead.empty()||!hidden.empty()){for(int i=0;i<count;++i)if(!Hidden(i)&&x<X(i)+W(i)+Space::tabGap)return i;return count;}
        const float p=PinPitch()*pinned;if(x<p)return static_cast<int>(std::floor(x/PinPitch()));
        if(x<p+Sep())return pinned-1;x-=Sep();
        if(selected>=pinned&&x>=X(selected)){if(x<X(selected+1))return selected;x-=wide-tab;}
        return pinned+static_cast<int>(std::floor((x-p)/Pitch()));}
    float Content()const{return X(count);}
    float MaxScroll()const{return std::max(0.f,Content()-view);}
    bool Overflow()const{return Content()>room;}
    float ViewLeft()const{return Left()+Space::tabGap;}
    float ViewRight()const{return Left()+view;}
    bool HiddenBefore()const{return scroll>.5f;}
    bool HiddenAfter()const{return scroll<MaxScroll()-.5f;}
    float ClearLeft()const{return ViewLeft()+(HiddenBefore()?fade:0);}
    float ClearRight()const{return ViewRight()-(HiddenAfter()?fade:0);}
    Box Region(int i)const{return {Left()+X(i)-scroll,regionTop,Left()+X(i)+W(i)+Space::tabGap-scroll,regionBottom};}
    Box Surface(int i)const{const float x=Left()+X(i)-scroll+Space::tabGap;return {x,top,x+W(i),bottom};}
    // Fully outside the fades: drawn unmasked, keyboard-focusable, closable.
    bool Clear(int i)const{auto s=Surface(i);return s.left>=ClearLeft()-.01f&&s.right<=ClearRight()+.01f;}
    bool Visible(int i)const{auto s=Surface(i);return s.right>ViewLeft()&&s.left<ViewRight();}
    static constexpr bool Titled(Box s){return s.right-s.left>=Size::tabIconOnly;}
    static constexpr bool HasClose(Box s){return s.right-s.left>=Size::tabCloseAll;}
    bool Titled(int i)const{return W(i)>=Size::tabIconOnly;}
    bool HasClose(int i)const{return W(i)>=Size::tabCloseAll;}
    // Title reserves the close slot whenever the tab can show one (no hover shift).
    // `...In` take a surface so a dragged (offset) tab lays out the same way.
    Box TitleIn(Box s)const{return TitleSlot(s);}
    Box FaviconIn(Box s)const{return Titled(s)?FaviconSlot(s):IconSlot(s);}   // a pinned tab: centred
    Box Title(int i)const{return TitleIn(Surface(i));}
    // Tabs too narrow for a trailing close slot swap their favicon for the close glyph
    // on hover/focus, centred on the favicon. Selected tab only: on an inactive tab
    // that spot must keep selecting it, never close it by surprise.
    bool SwapsClose(int i,int selected)const{return !Pinned(i)&&!HasClose(i)&&i==selected;}
    bool Closable(int i,int selected)const{return !Pinned(i)&&(HasClose(i)||SwapsClose(i,selected));}
    Box CloseIn(Box s)const{if(HasClose(s))return CloseSlot(s);auto f=FaviconIn(s);const float x=(f.left+f.right)/2,y=(f.top+f.bottom)/2,h=Size::closeSlot/2;return {x-h,y-h,x+h,y+h};}
    Box Favicon(int i)const{return FaviconIn(Surface(i));}
    float NewTabLeft()const{return ViewRight()+Space::controlGap;}
};
// `locked` (0 = off) caps the width while the pointer stays on the strip after a
// pointer close, so the next close button lands under the cursor.
inline Strip Layout(float width,int count,int selected,float scroll,float locked=0,int pinned=0,std::vector<float> lead={},std::vector<char> hidden={}){
    Strip s;s.count=std::max(0,count);s.pinned=std::clamp(pinned,0,s.count);s.room=std::floor(Room(width));
    s.lead=std::move(lead);s.hidden=std::move(hidden);float chips=0;int folded=0;for(float v:s.lead)chips+=v;for(char h:s.hidden)folded+=h!=0;
    // The others share what the pinned ones leave, as all tabs share the room without them.
    const int rest=s.count-s.pinned-folded;s.tab=rest<=0?Size::Tab(width):std::clamp(std::floor((Room(width)-chips-s.pinned*Strip::PinPitch()-s.Sep())/rest-Space::tabGap),Size::tabFloor,Size::Tab(width));
    const float left=Room(width)-chips-s.pinned*Strip::PinPitch()-s.Sep();float active=Size::tabActive;
    // The active tab first takes its own width, the others share what it leaves; when even favicons barely fit, all are equal.
    if(selected>=s.pinned&&selected<s.count){s.selected=selected;
        if(rest>1&&s.tab<Size::tabActive){active=std::clamp(std::floor(left-(rest-1)*(Size::tabTight+Space::tabGap)-Space::tabGap),Size::tabActiveTight,Size::tabActive);
            s.tab=std::clamp(std::floor((left-active-Space::tabGap)/(rest-1)-Space::tabGap),Size::tabFloor,Size::tabActive);}}
    if(locked>0)s.tab=std::min(s.tab,std::max(locked,Size::tabFloor));
    s.wide=s.selected>=0&&s.tab<Size::tabActive?std::clamp(std::floor(left-(rest-1)*s.Pitch()-Space::tabGap),std::max(s.tab,Size::tabActiveTight),std::max(s.tab,active)):s.tab;   // a strip that scrolls keeps the open tab readable too
    // Overflowing view = whole pitches + the first hidden tab's `peek`, so at either
    // scroll end the hidden neighbour shows exactly half a favicon-only tab.
    const float extra=s.wide-s.tab;s.view=s.Overflow()?std::floor((s.room-Space::tabGap-peek-extra)/s.Pitch())*s.Pitch()+extra+Space::tabGap+peek:s.Content();
    float x=std::clamp(scroll,0.f,s.MaxScroll());
    if(selected>=0&&selected<s.count&&s.Overflow()){
        // Keep the selected tab clear of both fades; the neighbour peeks under one.
        const float start=s.X(selected),end=start+Space::tabGap+s.W(selected);
        x=std::min(x,start-fade);x=std::max(x,end-s.view+fade);
    }
    s.scroll=std::clamp(std::round(x),0.f,s.MaxScroll());return s;
}
}
static_assert(Size::tabMin==Size::icon+2*Size::tabPad,"favicon-only tab: 10 DIP on both sides of the favicon");
static_assert(Size::tabIconOnly<Size::tabCloseAll&&Size::tabCloseAll<=Size::tab,"tab compaction thresholds are ordered");
// The logo opens the main menu: at the start of the row, before the tabs.
namespace Brand {
inline constexpr float size=Size::icon;
inline float CenterX(){return 24.f;}
inline float CenterY(){return (TabStrip::top+TabStrip::bottom)/2;}
inline Box Region(){return {0,TabStrip::regionTop,44,TabStrip::bottom};}   // ends where the first tab's hit region starts
inline Box Plate(){const float x=CenterX(),y=CenterY(),w=16.f,h=16.f;return {x-w,y-h,x+w,y+h};}   // under the pointer, and while its menu is open
// The logo itself: src/fae-logo.h, its one source.
inline constexpr float rowMark=28;   // the logo's box in the tab row: 24 DIP of wings
inline constexpr float markSize=20;   // the logo's box in a 32 DIP tile (17 DIP of wings)
inline constexpr float tabMarkSize=19;   // on a home tab: its wings are as wide as a favicon (16)
}
// Profile button (YSV/YSW, user edits 2026-11): it takes the flower's exact slot in a
// normal window: plate 32 at (6,6) radius 8, Phosphor Fill glyph 16 centred on (22,22) in the profile
// ink. Plate = ink at 10 % rest, 16 % hover (120 ms), 22 % pressed or menu open (+ scale .96);
// keyboard focus keeps 10 % and adds the 1 DIP white 50 % ring. Private windows keep the flower.
namespace ProfileButton {
inline constexpr float size=Size::control, glyph=Size::icon; inline float &radius=Radius::r8;
inline constexpr float rest=.10f, hover=.16f, pressed=.22f, pressScale=.96f;
inline Box Plate(){return Brand::Plate();}
}
// Private window chip (concept): after the brand, before the tabs, h 24
// bottom-aligned 4 above the tab row bottom, padding 6 / 8, gap 6, radius 6, split tint 16 %,
// eye-slash bold 16 white, « Privée » Inter Display Medium 14/18 white. The label width is measured
// (DirectWrite), never a constant; the chip is not interactive.
namespace PrivateChip {
inline constexpr float height=28, pad=10, iconGap=6; inline float &radius=Radius::r8;
inline constexpr float tintR=0xC9/255.f, tintG=0xB6/255.f, tintB=1, tintA=.16f;   // Nuit violette: the lavender (was the reference blue)
inline const wchar_t* label() { return TR(chrome_private_chip); }   // « Privée » / « Private »
inline constexpr const char* eyeSlash="fae:prive";
inline float Width(float labelWidth){return 2*pad+Size::icon+iconGap+std::ceil(labelWidth);}
inline Box Rect(float labelWidth){const float x=TabStrip::left+Space::tabGap,cy=(TabStrip::top+TabStrip::bottom)/2;return {x,cy-height/2,x+Width(labelWidth),cy+height/2};}   // the first tab's place in a normal window
}
// A level as a Win32 COLORREF (0x00BBGGRR) on the night ramp: native EDIT fields, GDI backgrounds.
// Phosphor Regular « puzzle-piece » (256 view box): the toolbar's extensions button, Réglages › Extensions.
inline constexpr char puzzleGlyph[]="fae:ext";
// What a GDI EDIT needs as its background: ink at `alpha` over the ramp's `value`, the exact fill Direct2D paints around it.
inline unsigned long NativeOver(float value,const Rgb& ink,float alpha){const Rgb c=ToneRgb(value);auto b=[alpha](float x,float y){return static_cast<unsigned long>(std::clamp(x+(y-x)*alpha,0.f,1.f)*255+.5f);};return b(c.r,ink.r)|(b(c.g,ink.g)<<8)|(b(c.b,ink.b)<<16);}
inline unsigned long NativeOver(float value,float alpha){return NativeOver(value,ToneRgb(1),alpha);}
inline unsigned long NativeGray(float value){const Rgb c=ToneRgb(value);auto b=[](float v){return static_cast<unsigned long>(std::clamp(v,0.f,1.f)*255+.5f);};return b(c.r)|(b(c.g)<<8)|(b(c.b)<<16);}
struct TypeRole { float size; bool medium; float tracking; };
namespace Type {
// Two families: Instrument Serif for the titles of panels and dialogs (24 on a 32 line), Geist for everything else: 14 on
// 20 (rows, tabs, address), 13 on 18 (bookmarks), 12 on 16 (details). Figures are tabular.
inline TypeRole label{13,false,0}, address{14,false,0}, tab{14,false,0}, tabNarrow{14,false,0}, panel{24,false,0}, section{20,false,0}, detail{12,false,0};
}
enum class ButtonVariant { Ghost, Raised, Embedded, Window, TabClose };
struct ButtonState { float hover=0, press=0; bool disabled=false, focus=false; };
struct ButtonStyle { float surface, radius, iconSize, iconOpacity; bool fill, focus; };
// The level a toolbar / bookmarks button sits on: the piece (Classic), the frame elsewhere.
inline float BarSurface(){return kUiDirection==UiDirection::Classic?Surface::piece:Surface::canvas;}
// The address field's: hollowed in the piece; on the frame, the piece's own colour.
inline float FieldSurface(){return kUiDirection==UiDirection::Classic?Surface::field:Surface::piece;}
// `parent`: the level under the button (its hover is mixed from it); below 0, the variant's own.
inline ButtonStyle Resolve(ButtonVariant variant,ButtonState state={},float parent=-1) {
    const float h=state.disabled?0:std::clamp(state.hover,0.f,1.f);
    const float p=state.disabled?0:std::clamp(state.press,0.f,1.f);
    const bool raised=variant==ButtonVariant::Raised||variant==ButtonVariant::Embedded;
    const float base=parent>=0?parent:variant==ButtonVariant::Raised?Surface::raised:variant==ButtonVariant::Embedded?Surface::field:variant==ButtonVariant::Window?Surface::canvas:Surface::piece;
    constexpr float hoverLift=12/255.f, pressLift=18/255.f;
    const float icon=variant==ButtonVariant::Window?Size::windowIcon:variant==ButtonVariant::TabClose?Size::icon:Size::glyphSmall;
    // Interpolate opaque colors from the actual parent: never transparent black. The frame and the piece have their own
    // hover and pressed levels; elsewhere two levels up from the parent.
    if(base==Surface::canvas||base==Surface::piece){const bool frame=base==Surface::canvas;const float up=frame?Surface::tabHover:Surface::hover,down=frame?Surface::tabPress:Surface::pressed,a=base+(up-base)*h;
        return {a+(down-a)*p,Radius::button,icon,state.disabled?Text::disabled:Text::primary,variant!=ButtonVariant::TabClose&&(raised||h>0||p>0),state.focus&&!state.disabled};}
    const float hovered=base+hoverLift*h;
    return {hovered+(base+pressLift-hovered)*p,
        Radius::button,
        icon,
        state.disabled?Text::disabled:Text::primary,
        variant!=ButtonVariant::TabClose&&(raised||h>0||p>0),state.focus&&!state.disabled};
}
inline float TabSurface(bool selected,float hover) {
    return selected?Surface::piece:Surface::canvas+(Surface::tabHover-Surface::canvas)*std::clamp(hover,0.f,1.f);
}
// Switches the direction: the rows, the tab strip and the ramp follow. The caller drops cached text and gradients
// (FontGeneration, Chrome::DropFade) and lays the window out again. UI thread.
inline void SetDirection(UiDirection d){
    kUiDirection=d;namespace V=Vertical;namespace T=TabStrip;
    const bool one=d==UiDirection::Frameless;
    V::rowBottom=one?0.f:44.f;V::toolbarBottom=one?40.f:82.f;V::controlTop=one?4.f:48.f;V::fieldTop=one?4.f:48.f;V::fieldBottom=one?36.f:80.f;
    V::top=one?41.f:84.f;V::bandTop=V::top;V::bandBottom=V::bandTop+V::bandItem;
    Toolbar::backLeft=one?48.f:16.f;
    T::top=one?4.f:6.f;T::bottom=one?36.f:38.f;T::regionBottom=one?40.f:44.f;T::left=one?128.f:44.f;T::trailingReserve=129;
}
}
