<div align="center">

<img src="docs/captures/banner.png" alt="Fae: the logo, the name and the browser window on its home page" width="100%">

**The tabs, the address bar, the panels and the settings are drawn by the program, not by a web page.**

![Windows 10 and 11](https://img.shields.io/badge/Windows-10_and_11-5B4A86?style=flat-square) ![C++17](https://img.shields.io/badge/C++-17-5B4A86?style=flat-square) ![WebView2 engine](https://img.shields.io/badge/engine-WebView2-5B4A86?style=flat-square) [![MIT License](https://img.shields.io/badge/license-MIT-FFA98A?style=flat-square)](LICENSE)

**[Download Fae for Windows](https://github.com/peredchicago/fae/releases/latest/download/Fae-Setup.exe)**

[Promises](#promises) · [Install](#install) · [Origin](#origin) · [Build](#build) · [Known limits](#known-limits) · [Français](README.fr.md)

</div>

Fae started as a fork of [valsbrowser](https://github.com/VALXXII/valsbrowser), by Valentin Salvador. [What comes from it, what is new](#origin).

![A page open in Fae](docs/captures/page.png)

## Promises

Each one can be checked in the code or comes with its measurement.

1. **No telemetry.** Fae has no account, no server and no usage statistics. In the first minute after launch, on a new profile, `fae.exe` opened no network connection. The WebView2 engine opened one, to Microsoft (`tools\dev\startprobe.py`).
2. **What you type stays on your PC until you press Enter.** The address bar's suggestions are worked out locally. Nothing is sent to a search engine while you type.
3. **No ads in the browser itself.** No sponsored shortcut, no news feed, no promoted search engine.
4. **Your passwords stay with you.** They are encrypted by Windows for your user account and stored on your PC only.
5. **No agent gets in unless you let it.** The bridge is off by default and only answers programs on the same computer. **Once allowed, an agent uses your signed-in sessions**: on a site where you are logged in, it acts as you. There is no separate profile for it. It works in its own tabs; of yours, it can only see the title and the site. You can stop it or take over at any time.
6. **Smooth first.** A memory saving that makes Fae stutter is refused.
7. **Light with many tabs.** Memory used by the whole browser, in MB, over two rounds:

| Open pages | Fae | Edge | Brave |
|---|---|---|---|
| 1 site | 416–421 | 447–448 | 411–418 |
| 5 sites | 810–815 | 790–798 | 957–980 |
| 15 sites | 562–915 | 1692–1697 | 1826–1846 |
| 15 sites + YouTube | 948–1006 | 2163–2176 | 2430–2433 |

**Fae wins here because it closes pages you left.** By default it keeps up to six hidden tabs loaded and unloads those left longest ago. The tab stays in the strip and its page loads again when you come back: the first image took about 0.2 s in our tests, the full page up to 0.6 s, or 1.6 s with three extensions. With 15 sites, 3 to 8 pages were still loaded in Fae, all of them in Edge and Brave. A pinned tab, typed text, a call, a download or a site allowed to notify you (YouTube aside) prevents unloading. In Settings › Performance, Smooth unloads nothing unless Windows runs low on memory.

Private memory, new profiles with default settings, one PC, December 2026. With one to five sites, the gap is small or goes the other way. Your numbers will differ.

## What it does

| | |
|---|---|
| **Tabs** | At the top or on the side. At the top, titles are cut short when there are many, then the strip scrolls; on the side, they keep their full width. Split view with up to three pages. Inactive tabs are put to sleep or unloaded, except those of a site you allowed to notify you. |
| **Search** | One field for addresses, the web, open tabs, bookmarks, history and Fae's own actions, in the address bar and on the home page. |
| **Privacy** | Built-in ad blocker, private window, separate profiles. No Fae account, no Fae server. |
| **Passwords** | A vault encrypted by Windows, strong passwords offered when you sign up, import from another browser. |
| **Extensions** | Those of the Chrome Web Store, and user scripts. |
| **Home page** | Three styles: ASCII, Calme and Plume. Interface in French and English. |
| **Bridge for an agent** | For the Hermès agent. Off by default, it listens on this computer only and uses your signed-in sessions. |

| Many tabs | History | Settings |
|---|---|---|
| ![Ten tabs with readable titles](docs/captures/onglets.png) | ![The day's history, as a list](docs/captures/historique.png) | ![The General page of the settings](docs/captures/reglages.png) |

The screenshots show a new profile and invented pages.

### What Fae contacts

- the pages you open and your search engine: Google by default, another one in the settings;
- the Chrome Web Store, to update your extensions;
- GitHub, once a day, to see whether a new version of Fae is out (installed copies only; can be turned off);
- Google Translate, only when you ask for a page to be translated;
- the sites of the bookmarks you import, for their icons, and the site of a playing sound, for its cover picture;
- Microsoft, through the WebView2 engine: SmartScreen checks, engine updates and diagnostics follow Microsoft's rules and your Windows settings.

## Install

1. Download [Fae-Setup.exe](https://github.com/peredchicago/fae/releases/latest/download/Fae-Setup.exe) (Windows 10 or 11, 64-bit).
2. Open it. Fae is not signed, so Windows may show a warning: *More info*, then *Run anyway*. The [release page](https://github.com/peredchicago/fae/releases/latest) gives the file's SHA-256 so you can check it first.

Fae is installed for your Windows account only, in `%LOCALAPPDATA%\Programs\Fae`, without administrator rights. Your profile (bookmarks, sessions, passwords) is in the same folder. Fae then keeps itself up to date (see below). Uninstall Fae from the Windows settings; it asks before deleting the profile.

### Updates

Once a day, Fae asks this repository's releases for a newer version and downloads it. It installs when you close Fae, or at once with *Restart Fae*; your tabs come back and your profile is kept. Each version is signed: before running an installer, Fae checks it against the public key it carries (`src/self-update.h`), so a file changed on the way, or on GitHub, is refused. *Settings › General › More options* has the switch and *Check for updates*. A folder you built yourself never updates.

Version 0.3.2161 does not have this yet: run the new installer once.

Fae then appears in Windows' list of default browsers. Only you can choose it there.

## Build

You need:

- Windows 10 or 11, 64-bit, with the WebView2 engine (already part of Windows 11);
- [Git](https://git-scm.com/) and [Python 3.12](https://www.python.org/downloads/);
- about 4 GB of free memory and 2 GB of disk space.

Clone the repository with Git. GitHub's ZIP archive is not enough: the build reads its commit from it. Then, in PowerShell, from the project folder:

```powershell
powershell -ExecutionPolicy Bypass -File .\setup.ps1   # compiler and WebView2 SDK, checked by hash
py -3.12 build-lottie.py                               # ThorVG animation library
py -3.12 tools\release\build.py --preview --out build\fae
.\build\fae\fae.exe
```

Everything goes into the project folder, and the profile stays next to `fae.exe`, without administrator rights. The build takes about five minutes. A new build replaces the program and keeps the profile in the same folder.

For a Start menu shortcut:

```powershell
powershell -ExecutionPolicy Bypass -File .\install-shortcut.ps1 -Executable build\fae\fae.exe
```

## Check

```powershell
py -3.12 tests\run_native.py           # every native test, slow to compile
py -3.12 tests\run_native.py address   # only those with "address" in their name
py -3.12 tests\logo\run_tests.py       # one single drawing of the logo in the whole program
```

`tools\dev\` holds the benchmarks (smoothness, start-up, memory). They need `pip install psutil websockets`.

## Known limits

- Fae only updates when it closes: a window left open for weeks stays on its version. The WebView2 engine is updated by Microsoft.
- Tampermonkey installs but its scripts do not run: WebView2 does not give extensions the function it needs. Fae runs simple user scripts itself.
- Fae is not signed: Windows may show a warning the first time it runs.
- Some Chrome extensions do not work, or only in part: WebView2 does not give them everything Chrome does.
- `prototype.log`, next to `fae.exe`, keeps the names of the sites opened outside private windows, never the page or the search: 1 MB, then one older file. It never leaves your PC; clearing your browsing data deletes it.
- No sync between computers.
- 64-bit Windows only.
- The client of the Hermès bridge is not in this repository.
- Most design notes and some code comments are in French.

## Where to find things

| Folder or file | Contents |
|---|---|
| `src\main.cpp` | the window, the tabs and the engine; each panel has its own `src\*.h` header |
| `src\design-system.h`, [DESIGN.md](DESIGN.md) | the visual values and rules |
| `src\fae-logo.h` | the logo, single source |
| `src\i18n-catalog.inc` | the texts, French and English |

## Origin

Fae is a fork of [valsbrowser](https://github.com/VALXXII/valsbrowser) by Valentin Salvador (VALXXII), a native Windows browser on WebView2. Much of Fae's foundation is his work.

| | |
|---|---|
| **From valsbrowser** | the native window and its Direct2D drawing, tabs, split view, profiles, password vault, import from another browser, bookmarks, downloads, printing, sound per site |
| **Added in Fae** | tab unloading and memory presets, Chrome Web Store extensions, user scripts, translation, reader mode, side panel, the bridge for an agent, new interface and home pages |
| **Removed** | the chat, the built-in agents, page annotations, the original updater (Fae has its own) |
| **Changed** | the default search engine: Google instead of DuckDuckGo |

This repository starts from a clean copy, so the earlier history is not here.

## License

MIT, with the original copyright notice of Valentin Salvador (ValXXII): [LICENSE](LICENSE) and [FORK-NOTICE.txt](FORK-NOTICE.txt). Third-party components: [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md). Fae's name and logo are not covered by the MIT License: [TRADEMARKS.md](TRADEMARKS.md). To report a vulnerability: [SECURITY.md](SECURITY.md).
