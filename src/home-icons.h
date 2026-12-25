#pragma once
// Sharp site icons for the « Calme » new tab page (src/main.cpp HomeDocument).
// A favicon is 16 or 32 px: drawn in a 28-32 DIP tile it was enlarged, and blurred, at 100 % and more at 150 %.
// The page therefore takes, per site, the LARGEST image the browser has (see Pick): a large icon fetched once from
// the site (ImportIcons::FetchLarge: its SVG or touch icon, else /apple-touch-icon.png), kept in
// <data>\favicons\hd\<site>.png|.svg, then the visit's favicon, then the shipped one. The page never enlarges an
// image past its real pixels (its script sizes each <img> from `px` and devicePixelRatio; too small: the initial).
//  * Normalize(): a fetched raster icon becomes a PNG of at most `side` px (WIC, Fant): a few KB in the page,
//    which NavigateToString caps at 2 MB with its fonts. An SVG is kept as it is (<img> runs no script and loads
//    nothing).
//  * File helpers: the cache's paths and an atomic write (never into a profile folder that is gone).
// Pure of the browser's globals. Nothing here logs an address.
#include <windows.h>
#include <wincodec.h>
#include <shlwapi.h>
#include <string>
#include "import-icons.h"

namespace HomeIcons {

inline constexpr UINT side = 96;                          // 32 DIP at 300 %, 48 DIP at 200 %
inline constexpr std::size_t pngBytes = 64u << 10;        // a cached PNG read back into the page

inline std::wstring Folder(const std::wstring& dataDir) { return ImportIcons::Folder(dataDir) + L"\\hd"; }
inline std::wstring FileOf(const std::wstring& dataDir, const std::wstring& site, bool svg) { return Folder(dataDir) + L"\\" + AddressBar::SiteFileName(site) + (svg ? L".svg" : L".png"); }
inline bool Cached(const std::wstring& dataDir, const std::wstring& site) { return ImportIcons::Exists(FileOf(dataDir, site, false)) || ImportIcons::Exists(FileOf(dataDir, site, true)); }

// The PNG to keep for `bytes` (a raster icon Large::Usable accepted): its largest frame, scaled down to `side` when
// wider; the bytes themselves when already a PNG of at most `side`. Empty when WIC cannot read or write it.
// Runs on a thread where COM is initialised.
inline std::string Normalize(const std::string& bytes) {
    if (ImportIcons::Large::Svg(bytes)) return bytes;
    const std::int64_t w = ImportIcons::Large::Width(bytes);
    if (w > 0 && w <= side && bytes.size() > 8 && static_cast<unsigned char>(bytes[0]) == 0x89) return bytes;
    IWICImagingFactory* wic = nullptr; IStream* in = nullptr; IWICBitmapDecoder* dec = nullptr; IWICBitmapFrameDecode* frame = nullptr;
    IWICBitmapScaler* scaler = nullptr; IWICFormatConverter* conv = nullptr; IStream* out = nullptr; IWICBitmapEncoder* enc = nullptr; IWICBitmapFrameEncode* put = nullptr;
    std::string png;
    auto release = [](auto*& p) { if (p) { p->Release(); p = nullptr; } };
    do {
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) break;
        in = SHCreateMemStream(reinterpret_cast<const BYTE*>(bytes.data()), static_cast<UINT>(bytes.size())); if (!in) break;
        if (FAILED(wic->CreateDecoderFromStream(in, nullptr, WICDecodeMetadataCacheOnDemand, &dec))) break;
        UINT frames = 0, best = 0, bestW = 0; dec->GetFrameCount(&frames);
        for (UINT i = 0; i < frames && i < 64; ++i) {   // an ICO: its widest image
            IWICBitmapFrameDecode* f = nullptr; UINT fw = 0, fh = 0;
            if (SUCCEEDED(dec->GetFrame(i, &f)) && SUCCEEDED(f->GetSize(&fw, &fh)) && fw > bestW) { bestW = fw; best = i; }
            release(f);
        }
        if (FAILED(dec->GetFrame(best, &frame))) break;
        UINT fw = 0, fh = 0; if (FAILED(frame->GetSize(&fw, &fh)) || !fw || !fh) break;
        const UINT ow = fw > side ? side : fw, oh = fw > side ? std::max<UINT>(1, static_cast<UINT>(static_cast<double>(fh) * side / fw + .5)) : fh;
        if (FAILED(wic->CreateBitmapScaler(&scaler)) || FAILED(scaler->Initialize(frame, ow, oh, WICBitmapInterpolationModeFant))) break;
        if (FAILED(wic->CreateFormatConverter(&conv)) || FAILED(conv->Initialize(scaler, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) break;
        if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &out)) || FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) || FAILED(enc->Initialize(out, WICBitmapEncoderNoCache))) break;
        if (FAILED(enc->CreateNewFrame(&put, nullptr)) || FAILED(put->Initialize(nullptr)) || FAILED(put->SetSize(ow, oh))) break;
        WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
        if (FAILED(put->SetPixelFormat(&format)) || FAILED(put->WriteSource(conv, nullptr)) || FAILED(put->Commit()) || FAILED(enc->Commit())) break;
        STATSTG st{}; if (FAILED(out->Stat(&st, STATFLAG_NONAME)) || st.cbSize.QuadPart == 0 || st.cbSize.QuadPart > pngBytes) break;
        png.resize(static_cast<std::size_t>(st.cbSize.QuadPart)); LARGE_INTEGER zero{}; ULONG got = 0;
        if (FAILED(out->Seek(zero, STREAM_SEEK_SET, nullptr)) || FAILED(out->Read(png.data(), static_cast<ULONG>(png.size()), &got)) || got != png.size()) png.clear();
    } while (false);
    release(put); release(enc); release(out); release(conv); release(scaler); release(frame); release(dec); release(in); release(wic);
    return png;
}

// Writes `bytes` (Normalize's result) as the site's cached icon, replacing an older one. False: not written (the
// profile's favicons folder cannot be made, the profile folder is gone, an I/O error).
inline bool Save(const std::wstring& dataDir, const std::wstring& site, const std::string& bytes) {
    if (dataDir.empty() || site.empty() || bytes.empty()) return false;
    const DWORD root = GetFileAttributesW(dataDir.c_str());
    if (root == INVALID_FILE_ATTRIBUTES || !(root & FILE_ATTRIBUTE_DIRECTORY)) return false;   // a profile deleted meanwhile stays deleted
    for (const std::wstring& folder : {ImportIcons::Folder(dataDir), Folder(dataDir)})
        if (!CreateDirectoryW(folder.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    const bool svg = ImportIcons::Large::Svg(bytes);
    const std::wstring path = FileOf(dataDir, site, svg), temp = path + L".tmp";
    HANDLE f = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0; const bool wrote = WriteFile(f, bytes.data(), static_cast<DWORD>(bytes.size()), &put, nullptr) && put == bytes.size();
    CloseHandle(f);
    if (!wrote || !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(temp.c_str()); return false; }
    DeleteFileW(FileOf(dataDir, site, !svg).c_str());   // one cached icon per site
    return true;
}
// Both cached files of a site (its history is gone: src/main.cpp ForgetSiteIcon).
inline void Forget(const std::wstring& dataDir, const std::wstring& site) { DeleteFileW(FileOf(dataDir, site, false).c_str()); DeleteFileW(FileOf(dataDir, site, true).c_str()); }

} // namespace HomeIcons
