#pragma once
// A small picture of each open tab's page: the tab preview shown under the pointer and the star's popover.
//  - taken when it may be needed, never on a timer: the pointer reaching the tabs (the page showing is about to be left),
//    the star's popover opening; at most one per page every 5 s, and none for a home page or a hidden one;
//  - off the UI thread: WebView2 encodes the page itself, one worker scales it down (`width` pixels wide, its top) and
//    posts PagePictureMessage; the UI thread only stores a pointer;
//  - in memory only, the `kept` most recent ones (a quarter of a megabyte each); a tab closed or navigated drops its own.
// Included by main.cpp after its Tab (UI thread, except Shrink).
#include <deque>
#include <mutex>
#include <thread>
#include "page-sight.h"

namespace PagePictures {
inline constexpr UINT width = 396, height = 204;   // the preview's 240 x 124 DIP at 165 %
inline constexpr size_t kept = 12;
inline constexpr UINT fileWidth = 640, fileHeight = 492; inline constexpr int filesKept = 300;   // on disk, for the history's and the bookmarks' cards: ~40 KB each
inline constexpr ULONGLONG freshMs = 5000;
using Image = std::shared_ptr<const NativeChrome::FaviconImage>;
struct Picture { unsigned tab = 0; std::uint64_t page = 0; ULONGLONG at = 0; Image image; };
inline std::deque<Picture> pictures;                              // the most recent last
struct Arrival { Picture picture; };
inline std::mutex arrivalsLock; inline std::vector<Arrival> arrivals;
inline std::map<unsigned, std::pair<std::uint64_t, ULONGLONG>> asked;   // tab: its page and when

// The encoded page to `width` x `height`: as wide, its top (a short page keeps its height).
inline Image Shrink(IStream* encoded, UINT width = PagePictures::width, UINT height = PagePictures::height) {
    std::shared_ptr<NativeChrome::FaviconImage> image;
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return image;
    {   Com<IWICImagingFactory> wic; Com<IWICBitmapDecoder> decoder; Com<IWICBitmapFrameDecode> frame; Com<IWICBitmapScaler> scaler; Com<IWICFormatConverter> converter;
        LARGE_INTEGER zero{}; UINT w = 0, h = 0; encoded->Seek(zero, STREAM_SEEK_SET, nullptr);
        if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic.p))) &&
            SUCCEEDED(wic->CreateDecoderFromStream(encoded, nullptr, WICDecodeMetadataCacheOnDemand, &decoder.p)) && SUCCEEDED(decoder->GetFrame(0, &frame.p)) &&
            SUCCEEDED(frame->GetSize(&w, &h)) && w && h && w <= 16384 && h <= 16384) {
            const UINT sw = width, sh = std::max(1u, static_cast<UINT>(std::lround(static_cast<double>(h) * width / w))), take = std::min(sh, height);
            if (SUCCEEDED(wic->CreateBitmapScaler(&scaler.p)) && SUCCEEDED(scaler->Initialize(frame.p, sw, sh, WICBitmapInterpolationModeFant)) &&
                SUCCEEDED(wic->CreateFormatConverter(&converter.p)) && SUCCEEDED(converter->Initialize(scaler.p, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) {
                image = std::make_shared<NativeChrome::FaviconImage>(); image->width = sw; image->height = take; image->stride = sw * 4; image->pixels.resize(static_cast<size_t>(image->stride) * take);
                const WICRect top{0, 0, static_cast<INT>(sw), static_cast<INT>(take)};
                if (FAILED(converter->CopyPixels(&top, image->stride, static_cast<UINT>(image->pixels.size()), image->pixels.data()))) image.reset();
            }
        }
    }
    CoUninitialize();
    return image;
}
// The picture as a JPEG file (worker thread), when it shows something; past `filesKept`, the oldest go.
inline void Save(const Image& image, const std::wstring& file) {
    if (!image || file.empty() || !NativeChrome::PageSight::Telling(*image) || FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return;
    const std::wstring dir = file.substr(0, file.find_last_of(L'\\')), part = file + L".part"; CreateDirectoryW(dir.c_str(), nullptr); bool ok = false;
    {   Com<IWICImagingFactory> wic; Com<IWICStream> out; Com<IWICBitmapEncoder> encoder; Com<IWICBitmapFrameEncode> frame; Com<IPropertyBag2> options; Com<IWICBitmap> source; Com<IWICFormatConverter> to;
        ok = SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic.p))) && SUCCEEDED(wic->CreateStream(&out.p)) && SUCCEEDED(out->InitializeFromFilename(part.c_str(), GENERIC_WRITE)) &&
            SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &encoder.p)) && SUCCEEDED(encoder->Initialize(out.p, WICBitmapEncoderNoCache)) && SUCCEEDED(encoder->CreateNewFrame(&frame.p, &options.p));
        if (ok) { PROPBAG2 name{}; name.pstrName = const_cast<LPOLESTR>(L"ImageQuality"); VARIANT v{}; v.vt = VT_R4; v.fltVal = .78f; options->Write(1, &name, &v); }
        WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
        ok = ok && SUCCEEDED(frame->Initialize(options.p)) && SUCCEEDED(frame->SetSize(image->width, image->height)) && SUCCEEDED(frame->SetPixelFormat(&format)) && SUCCEEDED(wic->CreateBitmapFromMemory(image->width, image->height, GUID_WICPixelFormat32bppPBGRA, image->stride, static_cast<UINT>(image->pixels.size()), const_cast<BYTE*>(image->pixels.data()), &source.p)) &&
            SUCCEEDED(wic->CreateFormatConverter(&to.p)) && SUCCEEDED(to->Initialize(source.p, format, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) && SUCCEEDED(frame->WriteSource(to.p, nullptr)) && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
    }
    if (!ok || !MoveFileExW(part.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) DeleteFileW(part.c_str());
    std::vector<std::pair<std::uint64_t, std::wstring>> all; WIN32_FIND_DATAW f{}; HANDLE h = FindFirstFileW((dir + L"\\*.jpg").c_str(), &f);
    if (h != INVALID_HANDLE_VALUE) { do all.push_back({(static_cast<std::uint64_t>(f.ftLastWriteTime.dwHighDateTime) << 32) | f.ftLastWriteTime.dwLowDateTime, f.cFileName}); while (FindNextFileW(h, &f)); FindClose(h); }
    if (all.size() > static_cast<size_t>(filesKept)) { std::sort(all.begin(), all.end()); for (size_t i = 0; i + filesKept < all.size(); ++i) DeleteFileW((dir + L"\\" + all[i].second).c_str()); }
    CoUninitialize();
}
// The picture as a small JPEG, for a page of Fae's own (the error page's cards); empty on failure.
inline std::string Jpeg(const NativeChrome::FaviconImage& image) {
    std::string out; Com<IWICImagingFactory> wic; Com<IWICBitmap> bitmap; Com<IStream> stream; Com<IWICBitmapEncoder> encoder; Com<IWICBitmapFrameEncode> frame; HGLOBAL memory = nullptr; WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic.p))) &&
        SUCCEEDED(wic->CreateBitmapFromMemory(image.width, image.height, GUID_WICPixelFormat32bppPBGRA, image.stride, static_cast<UINT>(image.pixels.size()), const_cast<BYTE*>(image.pixels.data()), &bitmap.p)) &&
        SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &stream.p)) && SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &encoder.p)) && SUCCEEDED(encoder->Initialize(stream.p, WICBitmapEncoderNoCache)) &&
        SUCCEEDED(encoder->CreateNewFrame(&frame.p, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->SetSize(image.width, image.height)) && SUCCEEDED(frame->SetPixelFormat(&format)) &&
        SUCCEEDED(frame->WriteSource(bitmap.p, nullptr)) && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit()) && SUCCEEDED(GetHGlobalFromStream(stream.p, &memory)))
        if (const void* data = GlobalLock(memory)) { STATSTG st{}; if (SUCCEEDED(stream->Stat(&st, STATFLAG_NONAME))) out.assign(static_cast<const char*>(data), static_cast<size_t>(st.cbSize.QuadPart)); GlobalUnlock(memory); }
    return out;
}
// The tab's picture, of the page it shows now; null without one.
inline Image Of(const std::shared_ptr<Tab>& t) {
    if (t && !t->home) for (const auto& p : pictures) if (p.tab == t->serial && p.page == t->navStamp) return p.image;
    return nullptr;
}
inline void Forget(unsigned tab) {
    for (auto it = pictures.begin(); it != pictures.end();) if (it->tab == tab) it = pictures.erase(it); else ++it;
    asked.erase(tab);
}
}  // namespace PagePictures

std::wstring PagePictureFile(const std::shared_ptr<Tab>& t);   // where it is kept on disk, "" for a page the history does not keep
void ForgetPagePicture(unsigned tab) { PagePictures::Forget(tab); }
constexpr UINT PagePictureMessage = WM_APP + 124;
void PagePictureArrivedAt(const std::shared_ptr<Tab>& t);   // the surfaces that show it (main.cpp)
// Asks for `t`'s picture, unless it is fresh. `t` must be showing (a hidden page has no pixels).
void TakePagePicture(const std::shared_ptr<Tab>& t) {
    if (!t || !t->view.p || InPrivateJar(t) || !t->shown || t->home || t->closed || halted || smoke) return;
    const auto now = GetTickCount64(); auto& last = PagePictures::asked[t->serial];
    if (last.second && last.first == t->navStamp && now - last.second < PagePictures::freshMs) return;
    last = {t->navStamp, now};
    IStream* stream = nullptr; if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream))) return;
    auto file = std::make_shared<std::wstring>(PagePictureFile(t));   // emptied when the page says it is covered: the picture is not kept on disk
    const unsigned serial = t->serial; const std::uint64_t page = t->navStamp; HWND target = window;
    auto done = Callback<ICoreWebView2CapturePreviewCompletedHandler, HRESULT>([stream, serial, page, target, file](HRESULT hr) -> HRESULT {
        if (FAILED(hr) || halted) { stream->Release(); return S_OK; }
        auto work = [stream, serial, page, target, file = *file] {
            PagePictures::Picture p; p.tab = serial; p.page = page; p.at = GetTickCount64(); p.image = PagePictures::Shrink(stream); if (!file.empty()) PagePictures::Save(PagePictures::Shrink(stream, PagePictures::fileWidth, PagePictures::fileHeight), file); stream->Release();
            { std::lock_guard<std::mutex> lock(PagePictures::arrivalsLock); PagePictures::arrivals.push_back({std::move(p)}); }
            PostMessageW(target, PagePictureMessage, 0, 0);
        };
        try { std::thread([work] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); work(); }).detach(); } catch (...) { stream->Release(); }
        return S_OK;
    });
    if (!file->empty()) {   // answered before the picture: the page's own thread runs it first
        auto covered = Callback<ICoreWebView2ExecuteScriptCompletedHandler, HRESULT, LPCWSTR>([file](HRESULT hr, LPCWSTR r) -> HRESULT { if (SUCCEEDED(hr) && r && r[0] == L'1') file->clear(); return S_OK; });
        t->view->ExecuteScript(NativeChrome::PageSight::coveredScript, covered); covered->Release();
    }
    const HRESULT hr = t->view->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_JPEG, stream, done); done->Release();
    if (FAILED(hr)) stream->Release();
}
void PagePicturesArrived() {
    std::vector<PagePictures::Arrival> done; { std::lock_guard<std::mutex> lock(PagePictures::arrivalsLock); done.swap(PagePictures::arrivals); }
    for (auto& a : done) {
        auto t = TabBySerial(a.picture.tab); if (!t || t->closed || t->navStamp != a.picture.page || !a.picture.image) continue;
        const auto at = PagePictures::asked[a.picture.tab]; PagePictures::Forget(a.picture.tab); PagePictures::asked[a.picture.tab] = at;
        PagePictures::pictures.push_back(std::move(a.picture));
        while (PagePictures::pictures.size() > PagePictures::kept) PagePictures::pictures.pop_front();
        PagePictureArrivedAt(t);
    }
}
