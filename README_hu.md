# BM::SafeBrowser()

[English](README.md) | **Magyar**

> [!CAUTION]
> **Erősen fejlesztés alatt áll (Early Alpha / WIP)**
> A `BM::SafeBrowser()` még korai, intenzív fejlesztési szakaszban van.
>
> - **A Shields / reklám- és nyomkövető-blokkoló még NEM készült el teljes körűen:** jelenleg csak egy alap C++ `QWebEngineUrlRequestInterceptor` domain/erőforrástípus prototípus (`ShieldInterceptor`) és egy alapértelmezetten nincs-bekötött Rust C-ABI váz (`rust/bm_shield_core`) létezik. A kozmetikai elemrejtés (`##`), a teljes `adblock-rust` motor, az ujjlenyomat-/WebRTC-védelem és az automatikus szűrőlista-frissítés **még nincs kész**.
> - **A jelszókezelő (`data/passwords.json`)** egyelőre **titkosítatlan prototípus** (a mesterjelszavas titkosítás és az automatikus kitöltés még hátravan).
> - **A bővítmények (`.crx` / `.xpi`)** jelenleg csak a `manifest.json` `content_scripts` (`js`/`css`) fájljait csomagolják ki és injektálják az oldalakra; a teljes `chrome.*` / `browser.*` API (háttér scriptek, popup ablakok, `webRequest`) nem támogatott.
> - **Mindennapi, éles adatvédelmi használatra még nem ajánlott.**

100%-ban **portable Qt 6 + Qt WebEngine (Blink)** alapú asztali böngésző, amely a **Wavebox**, **Sidekick**, **Brave**, **Dissenter (Defiant)**, **Zen Browser** és **Microsoft Edge** legjobb munkaterület- és produktivitási ötleteit ötvözi — Electron és 100+ GB-os Chromium forrásfordítás nélkül.

Eredeti tároló: <https://github.com/dabzse/BM-SafeBrowser>  
Tükör: <https://gitlab.com/dabzse/BM-SafeBrowser>

![BM::SafeBrowser() Képernyőkép](<BM_SafeBrowser().png>)

---

## Főbb funkciók (jelenlegi állapot)

- **Teljesen portable felépítés:** minden adat (`data/`, `fonts/`, `icons/`, `wallpapers/`, `extensions/`, `plugins/`, `captures/`, `downloads/`, `docs/`) közvetlenül a `bmsb` bináris mellett tárolódik.
- **Wavebox & Sidekick bal oldali dokk (`AppSidebar` + `SidebarPreviewPopup`):**
  - Akár 5 izolált `QWebEngineProfile` konténer (`Alap`, `Munkahely`, `Kutatás`, `Közösségi`, `Szórakozás`), saját ikonokkal és opcionális **2×2-es app-mozaikkal**.
  - Konténerhez kötött rögzített appok mentett faviconnal, drag-and-drop sorrendezéssel, futó-állapot jelzéssel és **`Alt + Kattintás`** osztott nézetes indítással.
  - Lebegő előnézeti kártyák: **Konténer előnézet** (élő bélyegképek, egykattintásos konténer-altatás `🌙` és -némítás `🔊`, gyorsműveletek) és **App Drawer** (`LEGUTÓBB HASZNÁLT`, nyitás másik konténerben/fiókkal, `Close App`).
  - Globális Ne zavarjanak (`🔔`/`🔕`) és PIN/jelszavas **Konténer-zárolás (`🔒`)**.
- **Edge & Brave fülkezelés (`TabSearchPopup` — `⌄` / `Ctrl+Shift+A`):**
  - Kétsoros nyitott fülkereső faviconnal, domainnel, relatív aktivitási idővel és sorvégi `×` bezárással.
  - **Függőleges lapok (`Ctrl+Shift+V`)**, **Lapok rendszerezése** (duplikátumok törlése, domain sorrend, azonnali altatás), valamint tételes **Legutóbb bezárt** lista.
- **Sidekick Globális Kereső 2.0 (`CommandPaletteDialog` — `🔍` / `Ctrl+K` / `Alt+S`):**
  - Keret nélküli Spotlight-panel gyorsbillentyűkhöz (billentyűsapkákkal), nyitott fülekhez, appokhoz, könyvjelzőkhöz, előzményekhez és parancsokhoz.
- **Memória- és fókuszeszközök:**
  - **Alvó fülek** (`QWebEnginePage::LifecycleState::Discarded`) Linuxon valós `/proc/<pid>/statm` RSS-méréssel (más rendszereken becsléssel), élő **Megtakarított memória** számlálóval a kezdőlapon.
  - **Fókusz mód (`Ctrl+Shift+F`)**, **Kompakt mód (`Ctrl+Shift+C`)**, **Split View**, **Olvasómód** és időbélyeges **Képernyőmentés (`Ctrl+Shift+S` → `captures/capture_YYYYMMDD_HHmmss.png`)**.
- **Dissenter oldalsó kommentréteg & korai Shields napló (`SidePanelWidget`):**
  - URL-szintű perzisztens jegyzetek (`data/comments.json`), Olvasólista (`data/reading_list.json`), valamint blokkolt kérések listája *(a Shields motor még fejlesztés alatt áll)*.
- **Kétnyelvű (`hu` / `en`) & témázható felület:**
  - Azonnali **Sötét / Világos** téma (`Theme`), többprofilos kezelő saját avatarral, sötét témás DevTools (`F12` / `Ctrl+Shift+I`), forráskód (`Ctrl+U`), és testreszabható offline kezdőlap / `wallpapers/`.

---

## Fordítás forrásból

Lásd a [`BUILD.md`](BUILD.md) fájlt, valamint a részletes ütemtervet a [`DEVPLAN_hu.md`](DEVPLAN_hu.md) ([English DevPlan](DEVPLAN.md)) dokumentumban.

### Linux függőségek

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

### Fordítás és futtatás

```bash
cmake -B build -S . -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/bmsb
```

---

## Licencelés

Kettős licenc: **`AGPL-3.0-or-later`** + külön **Kereskedelmi licenc**:

- Nyílt forráskód: [`LICENSE`](LICENSE)
- Kereskedelmi felhasználás: [`LICENSE-COMMERCIAL.md`](LICENSE-COMMERCIAL.md)
- Harmadik féltől származó komponensek: Qt 6 / Qt WebEngine (LGPLv3 / GPLv3) és Chromium (BSD jellegű licencek).
