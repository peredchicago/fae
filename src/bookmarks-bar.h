#pragma once
// Bookmarks bar geometry (the row under the address). Pure C++17: the host measures each item's natural width
// (Chrome::TextWidth) and this decides what the bar shows. Nothing is hidden while the icons fit:
//   1. every item with its name, the space shared evenly from the left edge to the right one;
//   2. short of room, the SITES give up their name one by one, from the end; a folder always keeps its own;
//   3. only when even the icons do not fit, the last items go behind « N others », the last thing of the row.
// The bar never scrolls. Tested without Direct2D by tests/bookmarks/bookmarks_ui_test.cpp.
#include <algorithm>
#include <cmath>
#include <vector>
#include "design-system.h"

namespace BookmarksBar {
namespace Layout {
inline constexpr float edge = 20;                                    // the first icon and the last name: 20 DIP from the window's edges
inline constexpr float itemPad = 7;                                  // inside an item: its plate goes 7 past the icon and the name
inline constexpr float iconGap = 7;                                  // icon -> name
inline constexpr float padding = edge - itemPad;                     // the first item's own left edge
inline constexpr float gap = 4, maxGap = 26;                         // between two items: 18 to 40 from a name to the next icon
inline constexpr float maxItem = 190;                                // a very long name fades out there
inline constexpr float iconOnly = 2 * itemPad + NativeChrome::Design::Size::icon;   // 30: a site without its name
inline constexpr float separator = 9;                               // a separator: a 1 DIP line, 4 each side
inline constexpr float overflow = 96;                                // « 8 autres », until the host measures it
inline const float &top = NativeChrome::Design::Vertical::bandTop, &bottom = NativeChrome::Design::Vertical::bandBottom;   // the direction's
// Natural width of an item whose title measures `title` DIP (0 = untitled: icon only).
inline float Natural(float title, bool = false) { return title > 0 ? std::min(iconOnly + iconGap + std::ceil(title), maxItem) : iconOnly; }
}
struct Item { float natural = 0; bool folder = false; };
struct Result {
    int visible = 0;                 // items[0..visible) are on the band, the rest overflow
    bool overflow = false;           // the « N others » button exists
    std::vector<float> left, width;  // per visible item (DIP, client); width == Layout::iconOnly: its icon alone
    float overflowLeft = 0, overflowWidth = 0;   // the button's box when shown
};
// `width`: client width (DIP). `forceButton`: the button shows even when everything fits (Autres favoris has content,
// reachable only from it). `more`: the button's width.
inline Result Arrange(float width, const std::vector<Item>& items, bool forceButton = false, float more = Layout::overflow) {
    using namespace Layout;
    Result r; const int n = static_cast<int>(items.size());
    const float right = width - padding, whole = std::max(0.f, right - padding);
    auto place = [&](int count, float room) {   // the widths of the first `count` items in `room`; false: even the icons do not fit
        r.width.clear(); float sum = gap * std::max(0, count - 1);
        for (int i = 0; i < count; ++i) { r.width.push_back(items[i].natural); sum += items[i].natural; }
        for (int i = count - 1; i >= 0 && sum > room; --i) if (!items[i].folder && r.width[i] > iconOnly) { sum -= r.width[i] - iconOnly; r.width[i] = iconOnly; }
        return sum <= room;
    };
    r.overflow = forceButton || !place(n, whole);
    int count = n; const float room = r.overflow ? whole - more - gap : whole;
    if (r.overflow) while (count > 0 && !place(count, room)) --count;
    if (!count) r.width.clear();
    float used = 0; for (float w : r.width) used += w;
    // The space left is shared evenly; past `maxGap` a short bar stays together at the left.
    const int gaps = count - 1 + (r.overflow ? 1 : 0);
    const float free = whole - (r.overflow ? more : 0.f) - used, even = gaps > 0 ? free / gaps : 0.f, step = std::min(std::max(gap, even), maxGap);
    float x = padding;
    for (int i = 0; i < count; ++i) { r.left.push_back(std::round(x)); x += r.width[i] + step; }
    r.visible = count; r.overflowWidth = more; r.overflowLeft = r.overflow ? std::round(x) : right - more;
    return r;
}
} // namespace BookmarksBar
