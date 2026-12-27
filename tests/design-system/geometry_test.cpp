// Token-only fixture: tab-strip spacing, close-slot insets and focus tokens.
// Pure header test (no renderer, no WebView2). Build:
//   g++ -std=c++17 -Wall -Wextra -Werror tests/design-system/geometry_test.cpp -o geometry_test.exe
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "../../src/design-system.h"
using namespace NativeChrome::Design;
static void Require(bool ok,const char* what){if(!ok){std::fprintf(stderr,"FAIL: %s\n",what);std::exit(1);}}
static bool Near(float a,float b){return std::fabs(a-b)<.001f;}
// Where « + » sits after `n` tabs of their natural width.
static float NaturalNewTab(int n,float width=0){const float w=Size::Tab(width);return TabStrip::Left()+Space::tabGap+n*(w+Space::tabGap)-Space::tabGap+Space::controlGap;}
int main(){
    // Toolbar (DESIGN.md): Back {16,48} at the start of the row, Forward and Reload one 2 DIP gap apart, the
    // field 8 further, centred on the window and at most 760 wide (Chrome::AddressBox).
    const float gap=Toolbar::gap;
    Require(Near(Toolbar::backLeft,16)&&Near(Toolbar::BackRight(),48)&&Near(Toolbar::ForwardLeft(),Toolbar::BackRight()+gap),"Back at the start of the row, Forward one gap after");
    Require(Near(Toolbar::ReloadLeft(),Toolbar::ForwardRight()+gap)&&Near(Toolbar::ReloadRight()-Toolbar::ReloadLeft(),Size::control),"Reload 32 DIP, one gap after Forward");
    Require(Near(Toolbar::AddressLeft(),Toolbar::ReloadRight()+Space::groupGap)&&Near(Toolbar::addressMax,760),"the field one group gap after Reload, at most 760");
    Require(Near(Radius::inset,4)&&Near(Radius::control,10)&&Near(Radius::panel,12)&&Near(Radius::tab,10),"four radii: 4, 10, 12, 10");
    Require(TabStrip::Region(0).left>=Brand::Region().right,"the first tab starts after the logo");
    const float toolbarGap=Space::tabGap;
    for(int i=0;i<6;++i){
        auto a=TabStrip::Surface(i),b=TabStrip::Surface(i+1);
        Require(Near(b.left-a.right,toolbarGap),"visible gap between adjacent tabs is 2 DIP");
        Require(Near(a.right-a.left,Size::tab),"visible tab width is the natural one");
        auto r=TabStrip::Region(i),n=TabStrip::Region(i+1);
        Require(Near(r.right,n.left),"tab hit regions stay contiguous (no dead pointer zone between tabs)");
        Require(r.left<=a.left&&a.right<=r.right,"visible tab inside its hit region");
    }
    for(int shown=1;shown<6;++shown)Require(Near(NaturalNewTab(shown)-TabStrip::Surface(shown-1).right,Space::controlGap),"new-tab button keeps the same gap");
    // Overflow: everything shown at the computed capacity fits before the window controls.
    for(float width:{400.f,640.f,1180.f,1920.f,3840.f}){
        int c=TabStrip::Capacity(width);Require(c>=1,"capacity >= 1");
        if(width>=640)Require(NaturalNewTab(c,width)+Size::control<=width-TabStrip::trailingReserve,"capacity never overlaps window controls");
        Require(NaturalNewTab(c+1,width)+Size::control>width-TabStrip::trailingReserve||width<640,"capacity is maximal");
    }
    // Adaptive strip: tabs shrink from 240 to the 40 DIP favicon-only square, then scroll
    // with a peeking, masked neighbour on whichever side still hides tabs.
    {
        auto few=TabStrip::Layout(1180,2,0,0);
        Require(Near(few.tab,Size::tab)&&!few.Overflow(),"few tabs keep the natural width");
        for(int i=0;i<2;++i){Require(Near(few.Surface(i).left,TabStrip::Surface(i).left)&&Near(few.Region(i).right,TabStrip::Region(i).right),"unscrolled natural strip matches the slot helpers");}
        Require(Near(few.NewTabLeft(),NaturalNewTab(2)),"new-tab follows the last tab");
        float previous=Size::tabWide+1;
        for(float width:{560.f,800.f,1180.f,1920.f})for(int count=1;count<=80;++count)for(int selected:{0,count/2,count-1}){
            auto s=TabStrip::Layout(width,count,selected,1e6f*(selected%2));
            Require(s.wide>=s.tab&&(s.tab>=Size::tabActive||s.wide<=Size::tabActive)&&Near(s.W(selected),s.wide)&&Near(s.Surface(selected).right-s.Surface(selected).left,s.wide),"the active tab keeps at least the others' width, up to Size::tabActive");
            Require(s.tab>=Size::tabTight||s.wide<=std::max(s.tab,Size::tabActiveTight),"the others under 100 DIP: the active one has given its own room first");
            for(int i=0;i<count;++i)Require(s.IndexAt(s.X(i)+1)==i&&s.IndexAt(s.X(i)+s.W(i)-1)==i,"every tab is found under its own points, the wide one included");
            Require(s.tab>=Size::tabFloor&&s.tab<=Size::Tab(width)&&Near(s.tab,std::floor(s.tab)),"tab width is a whole DIP between the pinned width and the natural one");
            Require(s.NewTabLeft()+Size::control<=width-TabStrip::trailingReserve+.001f,"new-tab never overlaps window controls");
            Require(Near(s.Surface(0).left+s.scroll,TabStrip::Left()+Space::tabGap),"first tab starts right of the notch before scrolling");
            for(int i=0;i+1<count&&i<4;++i){Require(Near(s.Surface(i+1).left-s.Surface(i).right,Space::tabGap),"the same gap at every width");Require(Near(s.Region(i).right,s.Region(i+1).left),"contiguous regions at every width");}
            Require(s.Overflow()==(Near(s.tab,Size::tabFloor)&&count*(Size::tabFloor+Space::tabGap)+(s.wide-s.tab)>s.room),"overflow only once tabs are at their floor");
            Require(s.Clear(selected),"selected tab is always fully clear of both fades");
            Require(s.scroll>=0&&s.scroll<=s.MaxScroll()&&Near(s.scroll,std::round(s.scroll)),"scroll is a whole DIP inside its range");
            Require(s.HiddenBefore()==(s.Surface(0).left<s.ViewLeft()-.001f),"left mask shown exactly when tabs hide before the view");
            Require(s.HiddenAfter()==(s.Surface(count-1).right>s.ViewRight()+.001f),"right mask shown exactly when tabs hide after the view");
            if(s.HiddenAfter()){int peek=-1;for(int i=0;i<count;++i)if(s.Visible(i)&&!s.Clear(i)&&s.Surface(i).right>s.ClearRight())peek=i;Require(peek>=0,"a hidden-side neighbour peeks under the right mask");}
            if(s.HiddenBefore()){int peek=-1;for(int i=0;i<count;++i)if(s.Visible(i)&&!s.Clear(i)&&s.Surface(i).left<s.ClearLeft())peek=i;Require(peek>=0,"a hidden-side neighbour peeks under the left mask");}
            if(s.Overflow()&&Near(s.scroll,0))Require([&]{for(int i=0;i<count;++i)if(s.Surface(i).left<s.ViewRight()&&s.Surface(i).right>s.ViewRight())return Near(s.ViewRight()-s.Surface(i).left,TabStrip::peek);return false;}(),"at the start the next hidden tab peeks exactly 16 DIP");
            if(s.Overflow()&&Near(s.scroll,s.MaxScroll()))Require([&]{for(int i=0;i<count;++i)if(s.Surface(i).left<s.ViewLeft()&&s.Surface(i).right>s.ViewLeft())return Near(s.Surface(i).right-s.ViewLeft(),TabStrip::peek);return false;}(),"at the end the previous hidden tab peeks exactly 16 DIP");
            if(width==1180&&selected==0){if(count<=10)Require(s.wide>=Size::tabActiveTight,"up to 10 tabs at 1180 the active one keeps 130 DIP");Require(s.tab<=previous,"tabs only shrink as tabs are added");previous=s.tab;}
        }
        auto many=TabStrip::Layout(1180,30,5,0);for(int i=0;i<30;++i)Require(many.Titled(i)&&many.HasClose(i),"30 tabs: every one keeps its title and its close");
        auto pins=TabStrip::Layout(1180,6,0,0,0,3);Require(!pins.Titled(1)&&!pins.HasClose(1)&&!pins.Closable(1,1),"pinned tabs: icon only, no close");
        auto f=pins.Favicon(1),q=pins.Surface(1);Require(Near(f.left-q.left,q.right-f.right)&&Near(f.left-q.left,(Size::pinTile-Size::icon)/2),"favicon centred");
        Require(few.Closable(0,1)&&!few.SwapsClose(0,0),"wide tabs keep the trailing close on every tab");
        auto narrow=TabStrip::Layout(1180,10,3,0);Require(!narrow.Overflow()&&narrow.Titled(2)&&narrow.W(3)>=Size::tabActiveTight,"10 tabs at 1180 fit, titled");
        Require(Near(narrow.Title(2).right,narrow.Surface(2).right-Size::tabEndNarrow)&&Near(narrow.Title(2).left,narrow.Surface(2).left+Size::tabPadNarrow+Size::icon+Size::tabTitleGap),"narrow titles take the close room");
        Require(few.HasClose(0)&&Near(few.Title(0).right,few.Surface(0).right-Size::tabPad),"wide tabs: the title runs the full width too (design v2, fade under the close)");
        auto locked=TabStrip::Layout(1180,10,0,0,narrow.tab);Require(Near(locked.tab,narrow.tab),"locked width survives a pointer close");
        Require(Near(TabStrip::Layout(1180,13,0,0,narrow.tab).tab,TabStrip::Layout(1180,13,0,0).tab),"lock never widens past the fitting width");
    }
    auto tab=TabStrip::Surface(0),close=TabStrip::CloseSlot(tab);
    Require(Near(close.right-close.left,24)&&Near(close.bottom-close.top,24),"close slot is 24x24");
    const float trailing=tab.right-close.right,top=close.top-tab.top,bottom=tab.bottom-close.bottom;
    Require(Near(top,bottom)&&trailing>=4&&trailing<=top+4,"close slot inset evenly");
    Require(Near((close.top+close.bottom)/2,(tab.top+tab.bottom)/2),"close slot vertically centred on the tab");
    auto fav=TabStrip::FaviconSlot(tab);
    Require(Near(fav.left-tab.left,Size::tabPad),"favicon at the tab's padding");
    auto title=TabStrip::TitleSlot(tab);
    Require(Near(title.left-tab.left,Size::tabPad+Size::icon+Size::tabTitleGap)&&Near(tab.right-title.right,Size::tabPad)&&title.right>close.left,"title spans the tab under the close (design v2), constant on hover");
    Require(Near(TabStrip::titleFade,20)&&close.left-TabStrip::titleFade>title.left,"title fade: 20 DIP just before the close");
    Require(Near(Size::focusStroke,1)&&Near(Focus::stroke,1),"focus ring is exactly 1 DIP");
    Require(Near(Focus::color,1)&&Near(Focus::pointerOpacity,.10f)&&Near(Focus::Opacity(false),.10f),"pointer focus ring is white at 10% alpha");
    Require(Near(Focus::keyboardOpacity,.50f)&&Near(Focus::Opacity(true),.50f),"keyboard focus ring is white at 50% alpha");
    // The page: 8 DIP of frame left, right and below, flush under the piece; its two lower corners are round.
    {auto v=Viewport::Bounds(1180,815);const float top=Vertical::ContentTop(false),band=Vertical::ContentTop(true);
     Require(Near(v.left,8)&&Near(v.top,top)&&Near(v.right,1172)&&Near(v.bottom,807),"page 8 DIP inside the window, flush under the address row");
     auto b=Viewport::Bounds(1180,815,true);Require(Near(b.top,band)&&band>top&&Near(b.bottom,807),"with the bookmarks band the page starts under it");
     Require(Near(Page::bottomRight,10)&&Near(Page::bottomLeft,10),"the page: the same round corner on both sides");
     auto tiny=Viewport::Bounds(3,50);Require(tiny.right>=tiny.left&&tiny.bottom>=tiny.top,"viewport never inverts when the client collapses");}
    // The logo sits in the tab row, on its middle line.
    Require(Near(Brand::CenterY(),(TabStrip::top+TabStrip::bottom)/2)&&Brand::Region().bottom<=Vertical::rowBottom,"the logo stays in the tab row");
    std::puts("PASS: Classique aéré geometry");
    return 0;
}
