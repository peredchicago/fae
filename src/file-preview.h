#pragma once
// What a downloaded file looks like, for the downloads sheet: an image itself, the first page of a PDF, the
// frame Windows keeps for a video (with its length) or a cover, else the type's icon. Everything happens on one worker
// thread that exists only while something is asked; nothing is kept once the sheet closes (Clear).
// A downloaded file is untrusted: images go through Downloads::Thumbnails::Decode (by content, Windows' own codecs),
// PDFs through the print preview's renderer (Windows.Data.Pdf), videos and music through the thumbnail Explorer itself
// shows. No other type is ever opened, and an SVG never is.
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <commoncontrols.h>
#include <propsys.h>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "download-file-kind.h"
#include "download-thumbnails.h"
#include "favicon.h"
#include "page-sight.h"
#include "print-preview.h"

namespace NativeChrome { namespace FilePreview {
using Image = std::shared_ptr<const FaviconImage>;
struct Look { Image image; bool picture = false, plain = false; double seconds = 0; };   // picture: the file's own content; else its type's icon. plain: almost one colour
enum class Way { Icon, Image, Pdf, Shell };
inline constexpr UINT side = 640;               // the longer side of what is kept, pixels
inline constexpr long long pdfMost = 48LL << 20;

inline Way WayOf(const std::wstring& path, const std::wstring& mime, bool finished) {
    if (!finished) return Way::Icon;
    if (Downloads::KindOf(path, mime) == Downloads::FileKind::Image) return Way::Image;
    static const wchar_t* const shell[] = {L".mp4", L".m4v", L".mov", L".mkv", L".webm", L".avi", L".wmv", L".mpg", L".mpeg", L".mp3", L".m4a", L".flac", L".ogg", L".wma", L".aac"};
    const auto ext = Downloads::LowerExtension(path); if (ext == L".pdf") return Way::Pdf;
    for (auto* e : shell) if (ext == e) return Way::Shell;
    return Way::Icon;
}
inline Image Owned(unsigned w, unsigned h, std::vector<unsigned char> pixels) { auto i = std::make_shared<FaviconImage>(); i->width = w; i->height = h; i->stride = w * 4; i->pixels = std::move(pixels); return i; }
// `source` scaled down so that its longer side is at most `most`.
inline Image Fit(IWICImagingFactory* wic, IWICBitmapSource* source, UINT most) {
    using Downloads::Thumbnails::Ref; UINT w = 0, h = 0; if (!source || FAILED(source->GetSize(&w, &h)) || !w || !h) return {};
    const double k = std::min(1., most / static_cast<double>(std::max(w, h))); const UINT tw = std::max(1u, static_cast<UINT>(w * k)), th = std::max(1u, static_cast<UINT>(h * k));
    Ref<IWICFormatConverter> to; Ref<IWICBitmapScaler> scale;
    if (FAILED(wic->CreateFormatConverter(&to)) || FAILED(to->Initialize(source, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return {};
    if (FAILED(wic->CreateBitmapScaler(&scale)) || FAILED(scale->Initialize(to.p, tw, th, WICBitmapInterpolationModeFant))) return {};
    std::vector<unsigned char> pixels(static_cast<size_t>(tw) * th * 4); if (FAILED(scale->CopyPixels(nullptr, tw * 4, static_cast<UINT>(pixels.size()), pixels.data()))) return {};
    return Owned(tw, th, std::move(pixels));
}
inline Image ShellImage(IWICImagingFactory* wic, const std::wstring& path) {
    using Downloads::Thumbnails::Ref; Ref<IShellItemImageFactory> item; if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item)))) return {};
    HBITMAP bitmap = nullptr; if (FAILED(item->GetImage({static_cast<LONG>(side), static_cast<LONG>(side)}, SIIGBF_THUMBNAILONLY | SIIGBF_BIGGERSIZEOK, &bitmap)) || !bitmap) return {};
    Ref<IWICBitmap> source; Image out; if (SUCCEEDED(wic->CreateBitmapFromHBITMAP(bitmap, nullptr, WICBitmapIgnoreAlpha, &source))) out = Fit(wic, source.p, side); DeleteObject(bitmap); return out;
}
inline double Seconds(const std::wstring& path) {
    using Downloads::Thumbnails::Ref; static const PROPERTYKEY duration = {{0x64440490, 0x4C8B, 0x11D1, {0x8B, 0x70, 0x08, 0x00, 0x36, 0xB1, 0x1A, 0x03}}, 3};
    Ref<IPropertyStore> store; if (FAILED(SHGetPropertyStoreFromParsingName(path.c_str(), nullptr, GPS_DEFAULT, __uuidof(IPropertyStore), reinterpret_cast<void**>(&store)))) return 0;
    PROPVARIANT v; PropVariantInit(&v); double s = 0; if (SUCCEEDED(store->GetValue(duration, &v)) && v.vt == VT_UI8) s = static_cast<double>(v.uhVal.QuadPart) / 1e7; PropVariantClear(&v); return s;
}
// A program or a shortcut that is there shows its own icon, any other file its type's.
inline Image TypeIcon(IWICImagingFactory* wic, const std::wstring& path, bool finished) {
    using Downloads::Thumbnails::Ref; const auto ext = Downloads::LowerExtension(path); const bool own = finished && (ext == L".exe" || ext == L".lnk" || ext == L".msi"); const std::wstring generic = ext.empty() ? L".file" : ext;
    SHFILEINFOW info{}; if (!SHGetFileInfoW(own ? path.c_str() : generic.c_str(), FILE_ATTRIBUTE_NORMAL, &info, sizeof info, SHGFI_SYSICONINDEX | (own ? 0 : SHGFI_USEFILEATTRIBUTES))) return {};
    static const IID listId = {0x46eb5926, 0x582e, 0x4017, {0x9f, 0xdf, 0xe8, 0x99, 0x8d, 0xaa, 0x09, 0x50}}; 
    const auto from = [&](int size, UINT most) {
        Image out; Ref<IImageList> list; HICON icon = nullptr; if (SUCCEEDED(SHGetImageList(size, listId, reinterpret_cast<void**>(&list))) && list) list->GetIcon(info.iIcon, ILD_TRANSPARENT, &icon); if (!icon) return out;
        Ref<IWICBitmap> source; if (SUCCEEDED(wic->CreateBitmapFromHICON(icon, &source))) out = Fit(wic, source.p, most); DestroyIcon(icon); return out;
    };
    // The largest one; a type that has none is drawn small in its corner: the 48 px one is then the right one.
    if (auto large = from(SHIL_JUMBO, 192)) { const unsigned drawn = large->width * 5 / 16; for (unsigned y = 0; y < large->height; ++y) for (unsigned x = y < drawn ? drawn : 0; x < large->width; ++x) if (large->pixels[static_cast<size_t>(y) * large->stride + x * 4 + 3]) return large; }
    return from(SHIL_EXTRALARGE, 64);
}
// The first page, on white, through the renderer the print preview uses (its own thread, waited for here).
class Pdf {
    PrintPreview::Renderer renderer_; unsigned generation_ = 0; bool on_ = false;
    bool Next(PrintPreview::Result& r) { for (int i = 0; i < 400; ++i) { auto all = renderer_.Take(); for (auto& x : all) if (x.generation == generation_) { r = std::move(x); return true; } Sleep(10); } return false; }
public:
    Image First(const std::wstring& path) {
        if (!PrintPreview::Renderer::Available()) return {};
        HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr); if (f == INVALID_HANDLE_VALUE) return {};
        LARGE_INTEGER size{}; auto bytes = std::make_shared<std::vector<BYTE>>(); DWORD got = 0; const bool fits = GetFileSizeEx(f, &size) && size.QuadPart > 4 && size.QuadPart <= pdfMost;
        if (fits) { bytes->resize(static_cast<size_t>(size.QuadPart)); if (!ReadFile(f, bytes->data(), static_cast<DWORD>(bytes->size()), &got, nullptr)) got = 0; } CloseHandle(f);
        if (!fits || got != bytes->size() || !on_) { if (!fits || got != bytes->size()) return {}; on_ = renderer_.Start(nullptr, 0); if (!on_) return {}; }
        renderer_.Load(++generation_, bytes); PrintPreview::Result r; if (!Next(r) || r.kind != PrintPreview::Result::Count || r.count < 1) return {};
        const UINT h = side, w = side * 210 / 297; renderer_.Want(generation_, 0, w, h); if (!Next(r) || r.kind != PrintPreview::Result::Page || !r.width || !r.height) return {};
        return Owned(r.width, r.height, std::move(r.pixels));
    }
};

class Service {
    struct Job { std::wstring key, path; Way way; bool finished; bool named = false; };   // named: its type's icon is shown
    std::mutex lock_; std::condition_variable wake_; std::deque<Job> jobs_; std::map<std::wstring, std::shared_ptr<const Look>> done_; std::map<std::wstring, bool> asked_; std::thread worker_; bool stop_ = false, running_ = false; unsigned era_ = 0; HWND notify_ = nullptr; UINT message_ = 0;
    void Run() {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        { Downloads::Thumbnails::Ref<IWICImagingFactory> wic; CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory), reinterpret_cast<void**>(&wic)); std::unique_ptr<Pdf> pdf;
          for (;;) {
            Job job; unsigned era;
            { std::unique_lock<std::mutex> hold(lock_); if (!wake_.wait_for(hold, std::chrono::seconds(4), [this] { return stop_ || !jobs_.empty(); }) || stop_) { running_ = false; break; } job = std::move(jobs_.front()); jobs_.pop_front(); era = era_; }
            const auto publish = [&](const Look& l) { HWND to = nullptr; UINT message = 0; { std::lock_guard<std::mutex> hold(lock_); if (era == era_) { done_[job.key] = std::make_shared<Look>(l); to = notify_; message = message_; } } if (to) PostMessageW(to, message, 0, 0); };
            Look look;
            if (wic) {
                // Every file first shows its type's icon, then the pictures come one by one: no card waits empty behind a slow one.
                if (job.way != Way::Icon && !job.named) { look.image = TypeIcon(wic.p, job.path, job.finished); publish(look); job.named = true; std::lock_guard<std::mutex> hold(lock_); if (era == era_) jobs_.push_back(std::move(job)); continue; }
                if (job.way == Way::Image) { Downloads::Thumbnails::Pixels p; if (Downloads::Thumbnails::Decode(wic.p, job.path, static_cast<int>(side), p, nullptr, true) == Downloads::Thumbnails::Outcome::Ok) look.image = Owned(static_cast<unsigned>(p.width), static_cast<unsigned>(p.height), std::move(p.bgra)); look.plain = look.image && !PageSight::Telling(*look.image); }
                else if (job.way == Way::Pdf) { if (!pdf) pdf = std::make_unique<Pdf>(); look.image = pdf->First(job.path); }
                else if (job.way == Way::Shell) { look.image = ShellImage(wic.p, job.path); look.seconds = Seconds(job.path); }
                look.picture = look.image != nullptr; if (!look.image) look.image = TypeIcon(wic.p, job.path, job.finished);
            }
            publish(look);
          } }
        CoUninitialize();
    }
public:
    ~Service() { Clear(); { std::lock_guard<std::mutex> hold(lock_); stop_ = true; } wake_.notify_all(); if (worker_.joinable()) worker_.join(); }
    // UI thread, no disk access: what is known now (null: asked for, `message` comes to `notify`).
    std::shared_ptr<const Look> Get(const std::wstring& path, const std::wstring& mime, bool finished, HWND notify, UINT message) {
        const Way way = WayOf(path, mime, finished); const std::wstring key = std::to_wstring(static_cast<int>(way)) + (finished ? L"+" : L"-") + (way == Way::Icon && !finished ? Downloads::LowerExtension(path) : path);
        std::lock_guard<std::mutex> hold(lock_); const auto it = done_.find(key); if (it != done_.end()) return it->second; if (asked_[key]) return nullptr; asked_[key] = true; notify_ = notify; message_ = message; auto at = jobs_.begin(); while (at != jobs_.end() && !at->named) ++at; jobs_.insert(at, {key, path, way, finished});
        if (!running_) { if (worker_.joinable()) worker_.join(); running_ = true; worker_ = std::thread([this] { Run(); }); } wake_.notify_all(); return nullptr;
    }
    void Forget(const std::wstring& path) { std::lock_guard<std::mutex> hold(lock_); for (auto it = done_.begin(); it != done_.end();) if (it->first.size() > 2 && it->first.compare(2, std::wstring::npos, path) == 0) { asked_.erase(it->first); it = done_.erase(it); } else ++it; }   // the file changed
    void Clear() { std::lock_guard<std::mutex> hold(lock_); ++era_; jobs_.clear(); done_.clear(); asked_.clear(); }
};
}}  // namespace NativeChrome::FilePreview
