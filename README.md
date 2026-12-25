<div align="center">

<img src="docs/captures/banner.png" alt="Fae: the logo, the name and the browser window on its home page" width="100%">

**The tabs, the address bar, the panels and the settings are drawn by the program, not by a web page.**

![Windows 10 and 11](https://img.shields.io/badge/Windows-10_and_11-5B4A86?style=flat-square) ![C++17](https://img.shields.io/badge/C++-17-5B4A86?style=flat-square) ![WebView2 engine](https://img.shields.io/badge/engine-WebView2-5B4A86?style=flat-square) [![MIT License](https://img.shields.io/badge/license-MIT-FFA98A?style=flat-square)](LICENSE)

[Promises](#promises) · [Install](#install) · [Build](#build) · [Known limits](#known-limits) · [Français](README.fr.md)

</div>

![A page open in Fae](docs/captures/page.png)

## Promises

Each one can be checked in the code or comes with its measurement.

1. **No telemetry.** Fae has no account, no server and no usage statistics. In the first minute after launch, on a new profile, `fae.exe` opened no network connection. The WebView2 engine opened one, to Microsoft (`tools\dev\startprobe.py`).
2. **What you type stays on your PC until you press Enter.** The address bar's suggestions are worked out locally. Nothing is sent to a search engine while you type.
3. **No ads in the browser itself.** No sponsored shortcut, no news feed, no promoted search engine.
4. **Your passwords stay with you.** They are encrypted by Windows for your user account and stored on your PC only.
5. **No agent gets in unless you let it.** The bridge is off by default and only answers programs on the same computer. An agent works in its own tabs. Of yours, it can only see the title and the site.
6. **Smooth first.** A memory saving that makes Fae stutter is refused.
7. **Light with many tabs.** Memory used by the whole browser, in MB, over two rounds:

| Open pages | Fae | Edge | Brave |
|---|---|---|---|
| 1 site | 416–421 | 447–448 | 411–418 |
| 5 sites | 810–815 | 790–798 | 957–980 |
| 15 sites | 562–915 | 1692–1697 | 1826–1846 |
| 15 sites + YouTube | 948–1006 | 2163–2176 | 2430–2433 |

Private memory, new profiles, one PC, December 2026. With one to five sites, the gap is small or goes the other way. Your numbers will differ.

## What it does

| | |
|---|---|
| **Tabs** | At the top or on the side. Their titles stay readable when there are many. Split view with up to three pages, inactive tabs put to sleep. |
| **Privacy** | Built-in ad blocker, private window, separate profiles. No Fae account, no Fae server. |
| **Passwords** | A vault encrypted by Windows, import from another browser. |
| **Extensions** | Those of the Chrome Web Store, and user scripts. |
| **Home page** | Three styles: ASCII, Calme and Plume. Interface in French and English. |
| **Bridge for an agent** | For the Hermès agent. Off by default, it listens on this computer only. |

| Many tabs | History | Settings |
|---|---|---|
| ![Ten tabs with readable titles](docs/captures/onglets.png) | ![The day's history, as a list](docs/captures/historique.png) | ![The General page of the settings](docs/captures/reglages.png) |

The screenshots show a new profile and invented pages.

### What Fae contacts

- the pages you open and the search engine you chose;
- the Chrome Web Store, to update your extensions;
- Google Translate, only when you ask for a page to be translated;
- the sites of the bookmarks you import, for their icons, and the site of a playing sound, for its cover picture;
- Microsoft, through the WebView2 engine: SmartScreen checks, engine updates and diagnostics follow Microsoft's rules and your Windows settings.

## Install

There is no ready-made download yet: build Fae, then run `fae.exe`. Nothing is installed in Windows. The profile (bookmarks, sessions, passwords) stays in the folder of `fae.exe`.

## Build

You need:

- Windows 10 or 11, 64-bit, with the WebView2 engine (already part of Windows 11);
- [Git](https://git-scm.com/) and [Python 3.12](https://www.python.org/downloads/);
- about 4 GB of free memory and 2 GB of disk space.

Clone the repository with Git. GitHub's ZIP archive is not enough: the version number comes from the history. Then, in PowerShell, from the project folder:

```powershell
powershell -ExecutionPolicy Bypass -File .\setup.ps1   # compiler and WebView2 SDK, checked by hash
py -3.12 build-lottie.py                               # ThorVG animation library
py -3.12 tools\release\build.py --preview --out build\fae
.\build\fae\fae.exe
```

Everything goes into the project folder, without administrator rights. The build takes about five minutes. A new build replaces the program and keeps the profile in the same folder.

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

- Fae does not update itself. A new version needs a new build.
- `fae.exe` is not signed: Windows may show a warning the first time it runs.
- Some Chrome extensions do not work, or only in part: WebView2 does not give them everything Chrome does.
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

## License

Fae is a fork of valsbrowser, by Valentin Salvador (ValXXII), under the MIT License: [LICENSE](LICENSE) and [FORK-NOTICE.txt](FORK-NOTICE.txt). Third-party components: [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md). Fae's name and logo are not covered by the MIT License: [TRADEMARKS.md](TRADEMARKS.md). To report a vulnerability: [SECURITY.md](SECURITY.md).
