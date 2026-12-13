# BM::SafeBrowser() — Development Plan (English)

> [!WARNING]
> **Actively Under Heavy Development (Early Alpha / WIP):** This browser is in an early, fast-moving stage of development. The portable Qt UI shell, multi-container workspace model, and productivity features already run, **while the built-in Shields / ad & tracker blocker, encrypted password vault, and full extension API runtime are NOT complete yet.** Do not rely on it as a finished privacy/security browser yet.

---

## 1. Core Concept & Architecture

- **Rendering Engine:** Blink (`Qt WebEngine` — prebuilt Chromium/Blink stack without compiling 100+ GB Chromium sources and without Electron).
- **Framework & Language:** Qt 6 (`C++20`) + `Qt6Widgets` + `Qt6WebEngineWidgets` + QSS theming (`dark` / `light`).
- **Optional Native Filter Core:** Standalone Rust C-ABI crate ([`rust/bm_shield_core`](rust/bm_shield_core/)), structured to be swapped to `adblock-rust` behind the same FFI boundary.
- **100% Portable Layout:** All settings, profiles, isolated containers, bookmarks, history, downloads, screenshots, fonts, icons, and wallpapers live beside the `bmsb` executable (`data/`, `fonts/`, `icons/`, `wallpapers/`, `extensions/`, `plugins/`, `captures/`, `downloads/`, `docs/`).
- **Dual License:** `AGPL-3.0-or-later` + Commercial option ([LICENSE](LICENSE), [LICENSE-COMMERCIAL.md](LICENSE-COMMERCIAL.md)).

---

## 2. Browser Inspirations & Features Adopted

### Sidekick & Wavebox (Primary UX Pillar — Docks, Apps & Isolation)

- **Left Dock (`AppSidebar`):** Up to 5 isolated `QWebEngineProfile`-backed containers (`Default`, `Work`, `Research`, `Social`, `Entertainment`) with custom icons, enable/disable, rename/delete, and optional **2×2 app-mosaic icons**.
- **Container-Bound Pinned Web Apps (`PinnedAppItem`):** Drag-and-drop reordering, saved site favicons in `data/favicons/`, active memory indicator dot (`●`), and **`Alt + Click`** to open directly in Split View.
- **Floating Hover Preview Cards (`SidebarPreviewPopup`):**
  - *Wavebox Container Preview:* Live tab thumbnails (`QWebEngineView::grab()`), one-click **Sleep Container (`🌙`)**, **Mute Container (`🔊`)**, container settings, fast actions, and container apps list.
  - *Sidekick App Drawer:* Per-app **`RECENTLY USED`** URLs, multi-container/account launching, per-app mute, and **`Close App`** unloading.
- **Global Search 2.0 (`CommandPaletteDialog`, `🔍` / `Ctrl+K` / `Alt+S`):** Frameless Spotlight-style modal with grouped sections (Shortcuts, Open Tabs, Containers & Apps, Bookmarks, History, Commands), right-aligned shortcut keycaps, and continuous `↑↓` keyboard navigation.
- **Live "Saved Memory" Counter + Start Page:** Reads actual renderer RSS via Linux `/proc/<pid>/statm` (with fallback estimate on non-Linux OSes) when sleeping tabs, shown alongside a live clock/date, search box, quick bookmark import, and customize button on `about:blank`.
- **Global Do Not Disturb (`🔔`/`🔕`) & Container Locking (`🔒`)** protected by session PIN/password.

### Dissenter / Defiant (Page Commentary Layer)

- Built-in URL-level persistent notes/comments (`data/comments.json`) inside the collapsible right side panel (`SidePanelWidget`), with tracking/UTM query normalization and a Reading List (`data/reading_list.json`).

### Brave (Privacy Tools & Tab Search)

- **Shields / Blocker (*Early Prototype — Not Finished!*):** `QWebEngineUrlRequestInterceptor` skeleton (`ShieldInterceptor`) supporting basic domain/hosts/EasyList-style rules from `data/lists/`, HTTPS-Only redirects, and a live blocked-request log + uMatrix-style per-site controls in the side panel.
- **Right Quick Dock (`RightQuickDock`):** Container-independent quick apps (`always` / `never` / `hover`).
- **Brave-Style Tab Search (`Ctrl+Shift+A`, `TabSearchPopup`):** Two-line open tab rows showing favicon, title, domain, relative activity age (`lastActiveUtc`), and inline `×` close button.

### Zen Browser (Clarity & Focus)

- **Minimal Button Tab Strip (`ZenTabBar`):** Borderless inactive tabs, highlighted active tab card, active container pill at the start of the tab bar, Compact Mode (`Ctrl+Shift+C`), **Focus Mode (`Ctrl+Shift+F`)**, and Split View.

### Microsoft Edge (Blink Productivity Refinements)

- **Sleeping Tabs:** Automatic timeout + manual sleep (`QWebEnginePage::LifecycleState::Discarded`) with `💤` indicator and click-to-wake.
- **Tab Actions Hub (`⌄` on tab strip):** One-click **Vertical Tabs (`Ctrl+Shift+V`)**, **Organize Tabs** (close duplicate URLs, sort by domain, sleep inactive), and browsable **Recently Closed** list.
- **Web Capture (`Ctrl+Shift+S`):** Screenshot to clipboard + timestamped PNG (`capture_YYYYMMDD_HHmmss.png`) in `captures/`.

---

## 3. Completed Milestones (Steps 1–14)

- **Steps 1–7 (Done):** Qt 6 + Qt WebEngine (Blink) foundation, 5 isolated containers, Dissenter side panel, Sleeping Tabs, Split View, Compact Mode, Vertical Tabs, Web Capture.
- **Step 8 (Done):** Portable directory layout, menu bar, SVG/app icons, offline `about:blank` wallpaper loader (`wallpapers/`), Extensions UI, and portable Password Manager dialog (encryption pending).
- **Step 9 (Skeleton Done — Engine WIP):** `ShieldInterceptor` network filter prototype (`data/lists/`, `@@` exceptions, `$script|image|frame|xhr|css|3p`, HTTPS-Only, right-panel uMatrix log).
- **Step 10 (Done):** GitHub Actions CI ([`.github/workflows/ci.yml`](.github/workflows/ci.yml)), dual licensing (`AGPL-3.0-or-later` + Commercial), portable Downloads manager, `Ctrl+F` find bar, `.js` UserScripts, Forced Dark Mode.
- **Step 11 (Done):** Bilingual (`hu`/`en`) `I18n` layer, Bookmarks & folders (`bookmarks.json`), History + URL completer (`history.json`), Session save/restore (`session.json`), Tab Pin/Mute.
- **Step 12 (Prototype Done):** Standalone Rust `bm_shield_core` C-ABI crate (`rust/bm_shield_core/`, optional `-DBM_ENABLE_RUST_SHIELD=ON`) + `WebExtensionBridge` (`.crx`/`.xpi` `content_scripts` unpacking & injection via `unzip` on Linux).
- **Step 13 (Done):** Dark/Light `Theme`, Chrome/Edge/Brave-style multi-profile switcher with custom avatars, F12 / `Ctrl+Shift+I` dark-themed DevTools, `Ctrl+U` page source, right hamburger menu.
- **Step 14 (Done):**
  - Wavebox + Sidekick + Edge + Brave unified UX: Global Search 2.0 (`CommandPaletteDialog`), Tab Hub (`TabSearchPopup`), Container & App Hover Drawers (`SidebarPreviewPopup`), 2×2 mosaic toggle, Global DND, Container Lock, Focus Mode (`Ctrl+Shift+F`), `/proc/<pid>/statm` Saved Memory counter, revamped `about:blank` Start Page with `bmsb://` internal actions.
  - Timestamped screenshot filenames (`capture_YYYYMMDD_HHmmss.png`).
  - `CMAKE_EXPORT_COMPILE_COMMANDS ON` + `.clangd` configuration.
  - Multi-OS Release workflow ([`.github/workflows/release.yml`](.github/workflows/release.yml)) with automated `master` merge/push.

---

## 4. Remaining / In-Progress Roadmap (Next Phases)

- **Phase 15 — Complete Shields & Ad/Tracker Blocker (High Priority):**
  - Wire `rust/bm_shield_core` directly into `ShieldInterceptor` by default and upgrade it to `adblock-rust`.
  - Add cosmetic CSS element hiding (`##` / `#@#`), automatic filter-list subscription updates, CNAME/tracking parameter stripping, and WebRTC/fingerprinting defenses.
- **Phase 16 — Encrypted Password Vault & Autofill:**
  - Encrypt `data/passwords.json` with a user master password (Argon2id + AES-256-GCM) and add opt-in form autofill scripts.
- **Phase 17 — Cross-Platform WebExtension Improvements:**
  - Replace external `unzip` call in `WebExtensionBridge` with native C++/Qt ZIP extraction for full Windows/macOS archive unpacking.
  - Add minimal `chrome.storage` / `chrome.runtime` shims where feasible inside `QWebEngineScript`.
- **Phase 18 — Customization & Automated Testing:**
  - Interactive shortcut editor (`Configure shortcuts`), named saved workspace sessions (*Collections / Sessions*), and automated Qt Test suites.
