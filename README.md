# BM::SafeBrowser()

**English** | [Magyar (Hungarian)](README_hu.md)

> [!CAUTION]
> **Heavily Under Active Development (Early Alpha / WIP)**
> `BM::SafeBrowser()` is still in active early development.
>
> - **Shields / Ad & Tracker Blockers are NOT finished yet:** only a basic C++ `QWebEngineUrlRequestInterceptor` domain/resource-type prototype (`ShieldInterceptor`) and an unlinked Rust C-ABI skeleton (`rust/bm_shield_core`) exist today. Cosmetic element hiding (`##`), full `adblock-rust` filtering, fingerprint randomization, WebRTC hardening, and auto-updating filter subscriptions are **not completed yet**.
> - **Password Manager (`data/passwords.json`)** is currently an **unencrypted prototype** (master-password encryption and autofill are still pending).
> - **Extensions (`.crx` / `.xpi`)** currently only unpack and inject `manifest.json` `content_scripts` (`js`/`css`) into pages; full `chrome.*` / `browser.*` extension APIs (background service workers, extension popups, `webRequest`) are not supported.
> - **Do not rely on this release yet as a hardened daily-driver privacy/security browser.**

A **100% portable Qt 6 + Qt WebEngine (Blink)** desktop browser combining workspace productivity ideas from **Wavebox**, **Sidekick**, **Brave**, **Dissenter (Defiant)**, **Zen Browser**, and **Microsoft Edge** — without Electron and without compiling 100+ GB of Chromium from scratch.

Original repo: <https://github.com/dabzse/BM-SafeBrowser>  
Mirror: <https://gitlab.com/dabzse/BM-SafeBrowser>

![BM::SafeBrowser() Screenshot](<BM_SafeBrowser().png>)

---

## Key Features (Implemented So Far)

- **Portable Architecture:** All runtime data (`data/`, `fonts/`, `icons/`, `wallpapers/`, `extensions/`, `plugins/`, `captures/`, `downloads/`, `docs/`) stays beside the `bmsb` binary.
- **Wavebox & Sidekick Left Dock (`AppSidebar` + `SidebarPreviewPopup`):**
  - Up to 5 isolated `QWebEngineProfile` containers (`Alap`, `Munkahely`, `Kutatás`, `Közösségi`, `Szórakozás`) with custom SVG/emoji icons and optional **2×2 app-mosaic icons**.
  - Container-bound pinned web apps with saved favicons, drag-and-drop reordering, running-state indicators, and **`Alt + Click`** to open directly in Split View.
  - Hover preview drawers: **Container Preview** (live tab thumbnails, 1-click container sleep `🌙` & mute `🔊`, fast actions) and **Pinned App Drawer** (`RECENTLY USED` history, multi-container/account launch, `Close App`).
  - Global Do Not Disturb (`🔔`/`🔕`) and PIN/password **Container Locking (`🔒`)**.
- **Edge & Brave Tab Management (`TabSearchPopup` — `⌄` / `Ctrl+Shift+A`):**
  - Two-line open tab search with favicons, domain + relative activity age, and inline `×` close.
  - Toggle **Vertical Tabs (`Ctrl+Shift+V`)**, **Organize Tabs** (close duplicate URLs, sort by domain, sleep inactive tabs), and browsable **Recently Closed** tab list.
- **Sidekick Global Search 2.0 (`CommandPaletteDialog` — `🔍` / `Ctrl+K` / `Alt+S`):**
  - Frameless Spotlight-style modal across shortcuts (with keycaps), open tabs, containers/apps, bookmarks, history, and commands.
- **Memory & Focus Tools:**
  - **Sleeping Tabs** (`QWebEnginePage::LifecycleState::Discarded`) with real Linux `/proc/<pid>/statm` RSS measurement (fallback estimate on other OSes) displayed as live **Saved Memory** on the Start Page.
  - **Focus Mode (`Ctrl+Shift+F`)**, **Compact Mode (`Ctrl+Shift+C`)**, **Split View**, **Reader Mode**, and timestamped **Web Capture (`Ctrl+Shift+S` → `captures/capture_YYYYMMDD_HHmmss.png`)**.
- **Dissenter-Inspired Side Panel & Early Shields Log (`SidePanelWidget`):**
  - Persistent per-URL comments/notes (`data/comments.json`), Reading List (`data/reading_list.json`), and live blocked-request viewer + basic uMatrix-style per-site toggles *(Shields engine still WIP)*.
- **Customization & Bilingual UI (`hu` / `en`):**
  - Instant **Dark / Light** theme switching (`Theme`), Chrome/Brave/Edge-style user profiles with custom avatars, dark-themed DevTools (`F12` / `Ctrl+Shift+I`), View Source (`Ctrl+U`), and customizable offline Start Page / `wallpapers/`.

---

## Building from Source

See [`BUILD.md`](BUILD.md) for quick commands and [`DEVPLAN.md`](DEVPLAN.md) ([Magyar terv](DEVPLAN_hu.md)) for full architecture & roadmap details.

### Linux Prerequisites

- **Fedora:**

```bash
sudo dnf install -y cmake ninja-build gcc-c++ pkgconf-pkg-config qt6-qtbase-devel qt6-qtwebengine-devel qt6-qtsvg-devel
```

- **Debian:**

```bash
sudo apt update
sudo apt install -y build-essential cmake ninja-build pkg-config qt6-base-dev qt6-webengine-dev qt6-svg-dev libgl1-mesa-dev
```

- **Arch Linux:**

```bash
sudo pacman -S --needed cmake ninja base-devel qt6-base qt6-webengine qt6-svg
```

### Build & Run

```bash
cmake -B build -S . -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/bmsb
```

---

## Licensing

Dual-licensed under **`AGPL-3.0-or-later`** and a separate **Commercial License**:

- Open Source: [`LICENSE`](LICENSE)
- Commercial inquiries: [`LICENSE-COMMERCIAL.md`](LICENSE-COMMERCIAL.md)
- Third-party notice: Qt 6 / Qt WebEngine are used under LGPLv3 / GPLv3 alongside Chromium BSD-style components.
