#pragma once
// Which pictures of a page are worth keeping for the history's and the bookmarks' cards.
//  - Telling: a page that is almost one plain colour (blank, a lone title, a security check) tells nothing: its site's
//    icon says more;
//  - coveredScript: asked in the page just before its picture: "1" when what is in front is a security check or a consent
//    window that covers the middle of the page. Nothing is clicked nor read out: one digit comes back.
#include <algorithm>
#include "favicon.h"

namespace NativeChrome { namespace PageSight {
inline constexpr int columns = 16, rows = 12, contrast = 40; inline constexpr float least = .25f;   // the share of the cells where something is drawn
inline bool Telling(const FaviconImage& image) {
    const int w = static_cast<int>(image.width), h = static_cast<int>(image.height); if (w < columns || h < rows || image.pixels.size() < static_cast<std::size_t>(image.stride) * h) return false; int drawn = 0;
    for (int r = 0; r < rows; ++r) for (int c = 0; c < columns; ++c) {
        int low[3] = {255, 255, 255}, high[3] = {0, 0, 0};
        for (int y = r * h / rows; y < (r + 1) * h / rows; ++y) for (int x = c * w / columns; x < (c + 1) * w / columns; ++x) { const auto* p = image.pixels.data() + static_cast<std::size_t>(y) * image.stride + x * 4; for (int k = 0; k < 3; ++k) { low[k] = std::min<int>(low[k], p[k]); high[k] = std::max<int>(high[k], p[k]); } }
        if (std::max({high[0] - low[0], high[1] - low[1], high[2] - low[2]}) > contrast) ++drawn;
    }
    return drawn >= least * columns * rows;
}
inline constexpr wchar_t coveredScript[] = LR"JS((()=>{try{
if(typeof _cf_chl_opt!=='undefined'||/^(just a moment|un instant|checking your browser|attention required|security check|verify you are human|vérification de sécurité)/i.test(document.title)||document.querySelector('#challenge-form,#challenge-stage,#challenge-error-text,#captcha-form,iframe[src*="captcha-delivery.com"]'))return 1;
if(/^consent\.(youtube|google|yahoo)\./.test(location.hostname))return 1;
const w=innerWidth,h=innerHeight;let e=document.elementFromPoint(w/2,h/2);
for(;e&&e!==document.body&&e!==document.documentElement;e=e.parentElement||(e.getRootNode().host||null)){
const words=(e.tagName+' '+e.id+' '+(e.getAttribute('class')||'')+' '+(e.getAttribute('aria-label')||'')).toLowerCase();
if(!/consent|cookie|gdpr|rgpd|onetrust|didomi|usercentrics|cybotcookiebot|qc-cmp|sp_message|axeptio|tarteaucitron|captcha|security.?check/.test(words))continue;
const r=e.getBoundingClientRect();let top=e,out=false;for(;top&&top!==document.body;top=top.parentElement){const p=getComputedStyle(top).position;if(p==='fixed'||p==='sticky'){out=true;break}}
if((out||e.tagName==='DIALOG'||getComputedStyle(e).position==='absolute')&&r.width*r.height>w*h*.12)return 1}
return 0}catch(_){return 0}})())JS";
}}  // namespace NativeChrome::PageSight
