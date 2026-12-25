#pragma once
// What the downloads page and the row menu share: the clocks, and how a row's menu ended.
// The page itself: src/download-sheet.h.
#include "i18n.h"
#include <windowsx.h>
#include <dwmapi.h>
#include "resize-border.h"     // the window's resize border wins over the drawer on the window's edges
#include <d2d1_1.h>
#include <shellapi.h>
#include <commoncontrols.h>
#include <commctrl.h>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <vector>
#include "chrome.h"
#include "native-ui.h"
#include "tooltip.h"
#include "downloads.h"
#include "download-thumbnails.h"   // image rows: the picture itself (src/download-file-kind.h)
#include "accessibility.h"

namespace NativeChrome {
namespace DownloadsUI {
using namespace Downloads;
// A row click (or Entrée on the focused row, or UIA Invoke) opens the file only once it is downloaded
// and still there; rows in progress, paused, failed, blocked or cancelled do nothing.
inline bool Openable(const Item& item) { return item.state == State::Completed && !item.missing; }
inline std::int64_t FileTimeMs(FILETIME ft) { ULARGE_INTEGER v; v.LowPart = ft.dwLowDateTime; v.HighPart = ft.dwHighDateTime; return static_cast<std::int64_t>(v.QuadPart / 10000ULL); }
inline std::int64_t UnixNowMs() { FILETIME ft; GetSystemTimeAsFileTime(&ft); return FileTimeMs(ft) - 11644473600000LL; }
// Local time minus UTC (ms), for calendar-day periods.
inline std::int64_t LocalOffsetMs() { FILETIME utc, local; GetSystemTimeAsFileTime(&utc); FileTimeToLocalFileTime(&utc, &local); return FileTimeMs(local) - FileTimeMs(utc); }

// How a row's menu ended when nothing was chosen: dismissed by a press or an activation on another window (on;
// null: another app's) rather than by Échap.
struct RowMenuEnd { bool outside = false; HWND on = nullptr; };
} // namespace DownloadsUI
} // namespace NativeChrome
