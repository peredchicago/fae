// The preview's renderer, over many short lives, each drawing six pages.
//   print_preview_threads_test.exe [lives] [file.pdf]
// The made-up document checks that every page comes out drawn. The crash it was written for (Windows.Data.Pdf drawing
// from its own threads on a single-threaded factory) needs a heavier one: a GitHub page saved as PDF killed the process
// in about 1 run of 20, none of 600 since.
#include <algorithm>
#include <fstream>
#include <iterator>
#include <cstdio>
#include <sstream>
#include "../src/print-preview.h"

static std::shared_ptr<const std::vector<BYTE>> Document(int pages) {
    std::string out = "%PDF-1.4\n"; std::vector<size_t> at;
    auto object = [&](const std::string& body) { at.push_back(out.size()); out += std::to_string(at.size()) + " 0 obj\n" + body + "\nendobj\n"; };
    auto stream = [](const std::string& dict, const std::string& data) { return "<<" + dict + "/Length " + std::to_string(data.size()) + ">>stream\n" + data + "\nendstream"; };
    std::string kids; for (int p = 0; p < pages; ++p) kids += std::to_string(4 + 2 * p) + " 0 R ";
    object("<</Type/Catalog/Pages 2 0 R>>"); object("<</Type/Pages/Count " + std::to_string(pages) + "/Kids[" + kids + "]>>");
    std::string rgb; const int side = 241, mask = 4 + 2 * pages; for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) { rgb += static_cast<char>(x); rgb += static_cast<char>(y); rgb += static_cast<char>(x ^ y); }
    object(stream("/Type/XObject/Subtype/Image/Width 241/Height 241/ColorSpace/DeviceRGB/BitsPerComponent 8/SMask " + std::to_string(mask) + " 0 R", rgb));
    // (its transparency is the last object: a picture with a soft mask is what the engine writes for a PNG)
    for (int p = 0; p < pages; ++p) {
        object("<</Type/Page/Parent 2 0 R/MediaBox[0 0 595 842]/Resources<</XObject<</I 3 0 R>>/ExtGState<</G<</ca .5>>>>>>/Contents " + std::to_string(5 + 2 * p) + " 0 R>>");
        std::ostringstream c; for (int i = 0; i < 40; ++i) c << "q /G gs " << 20 + i * 3 << " 0 0 " << 17 + i * 2 << ' ' << (i * 53) % 500 << ' ' << (i * 97 + p * 31) % 760 << " cm /I Do Q\n0." << i % 10 << " 0.4 0.7 rg " << (i * 41) % 500 << ' ' << (i * 67) % 780 << " m " << (i * 29) % 590 << " 300 200 " << i * 9 << " 400 500 c f\n";
        object(stream("", c.str()));
    }
    { std::string alpha; for (int i = 0; i < side * side; ++i) alpha += static_cast<char>(i * 7); object(stream("/Type/XObject/Subtype/Image/Width 241/Height 241/ColorSpace/DeviceGray/BitsPerComponent 8", alpha)); }
    const size_t xref = out.size(); out += "xref\n0 " + std::to_string(at.size() + 1) + "\n0000000000 65535 f \n";
    for (size_t o : at) { char line[32]; snprintf(line, sizeof line, "%010u 00000 n \n", static_cast<unsigned>(o)); out += line; }
    out += "trailer<</Size " + std::to_string(at.size() + 1) + "/Root 1 0 R>>\nstartxref\n" + std::to_string(xref) + "\n%%EOF";
    return std::make_shared<const std::vector<BYTE>>(out.begin(), out.end());
}
int main(int argc, char** argv) {
    if (!PrintPreview::Renderer::Available()) { puts("SKIP: no Windows.Data.Pdf"); return 0; }
    const int lives = argc > 1 ? atoi(argv[1]) : 12, made = 6; int pages = made; auto pdf = Document(made);
    if (argc > 2) { std::ifstream f(argv[2], std::ios::binary); pdf = std::make_shared<const std::vector<BYTE>>(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()); }
    int drawn = 0, empty = 0;
    for (int t = 0; t < lives; ++t) {
        PrintPreview::Renderer r; r.Start(nullptr, 0); r.Load(1, pdf); int got = 0; const UINT h = 440 + t * 7, w = h * 210 / 297;
        for (int i = 0; i < 5000 && got < pages; ++i) {
            for (auto& x : r.Take()) {
                if (x.kind == PrintPreview::Result::Count) { pages = x.count; for (int p = 0; p < pages; ++p) r.Want(1, p, w, h); }
                else { ++got; if (x.kind == PrintPreview::Result::Page) { ++drawn; if (std::all_of(x.pixels.begin(), x.pixels.end(), [](BYTE b) { return b == 255; })) ++empty; } }
            }
            Sleep(2);
        }
    }
    printf("%d pages drawn of %d, %d blank\n", drawn, lives * pages, empty);
    const bool ok = drawn == lives * pages && !empty; puts(ok ? "PASS" : "FAIL"); return ok ? 0 : 1;
}
