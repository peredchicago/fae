// Which page pictures are kept for the cards of the history and the bookmarks (src/page-sight.h).
#include <cstdio>
#include "../src/page-sight.h"

using NativeChrome::FaviconImage;
static int failed = 0;
static void Check(bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++failed; }
static FaviconImage Page(unsigned char ground) { FaviconImage i; i.width = 640; i.height = 400; i.stride = 640 * 4; i.pixels.assign(static_cast<std::size_t>(i.stride) * 400, ground); return i; }
static void Draw(FaviconImage& i, int l, int t, int r, int b, int step, unsigned char ink) { for (int y = t; y < b; ++y) for (int x = l; x < r; x += step) for (int k = 0; k < 3; ++k) i.pixels[static_cast<std::size_t>(y) * i.stride + x * 4 + k] = ink; }

int main() {
    using NativeChrome::PageSight::Telling;
    Check(!Telling(Page(0)) && !Telling(Page(255)), "a blank page, dark or light, tells nothing");
    auto check = Page(20); Draw(check, 220, 180, 420, 205, 3, 235); Check(!Telling(check), "a security check, two lines in the middle of a dark page: nothing");
    auto article = Page(255); for (int y = 40; y < 380; y += 16) Draw(article, 60, y, 440, y + 8, 3, 30); Check(Telling(article), "an article's text: kept");
    auto photo = Page(10); Draw(photo, 0, 0, 640, 200, 7, 200); Check(Telling(photo), "a picture over half of the page: kept");
    auto grain = Page(24); Draw(grain, 0, 0, 640, 400, 2, 40); Check(!Telling(grain), "a ground's faint grain is not a drawing");
    FaviconImage broken = Page(0); broken.pixels.resize(100); Check(!Telling(broken) && !Telling(FaviconImage{}), "a short or empty image is refused, not read past its end");
    std::printf("%d failed\n", failed); return failed != 0;
}
