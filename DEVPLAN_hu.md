# BM::SafeBrowser() — Fejlesztési Terv (DevPlan — Magyar)

> [!WARNING]
> **Aktív fejlesztés alatt (Early Alpha / WIP):** A projekt erősen fejlesztés alatt áll. A felület, a portable felépítés és a produktivitási eszközök már működnek, **a beépített Shields / reklám- és nyomkövető-blokkoló motor, a titkosított jelszókezelő és a bővítmény-futásidejű API-k azonban még nem készültek el teljes körűen.** Éles biztonsági vagy adatvédelmi védelemre önmagában még nem alkalmas.

---

## 1. Alapkoncepció, motor és architektúra

- **Böngészőmotor:** Blink (`Qt WebEngine` — előre fordított Chromium/Blink alap, nincs szükség 100+ GB-os Chromium forrásfordításra és nincs Electron).
- **Keretrendszer és nyelv:** Qt 6 (`C++20`) + `Qt6Widgets` + `Qt6WebEngineWidgets` + QSS témázás (`dark` / `light`).
- **Opcionális natív szűrőmag:** Rust C-ABI könyvtár ([`rust/bm_shield_core`](rust/bm_shield_core/)), később `adblock-rust`-ra cserélhető azonos FFI határral.
- **100%-ban portable működés:** minden konfiguráció, profil, konténer, könyvjelző, előzmény, letöltés, képernyőmentés, betűtípus, ikon és háttérkép a `bmsb` bináris melletti könyvtárakban (`data/`, `fonts/`, `icons/`, `wallpapers/`, `extensions/`, `plugins/`, `captures/`, `downloads/`, `docs/`) tárolódik.
- **Kettős licenc:** `AGPL-3.0-or-later` + kereskedelmi opció ([LICENSE](LICENSE), [LICENSE-COMMERCIAL.md](LICENSE-COMMERCIAL.md)).

---

## 2. Inspiráló böngészők és átvett / tervezett funkciók

### Sidekick és Wavebox (Elsődleges UX pillér — oldalsáv, appok és izoláció)

- **Bal oldali dokk (`AppSidebar`):** akár 5 elkülönített `QWebEngineProfile`-alapú konténer (`Alap`, `Munkahely`, `Kutatás`, `Közösségi`, `Szórakozás`), saját ikonokkal, letiltással, átnevezéssel, törléssel, és választható **2×2 app-mozaik ikonnal**.
- **Konténerhez kötött rögzített webalkalmazások (`PinnedAppItem`):** drag-and-drop sorrendezés, favicon mentése `data/favicons/` alá, futó-állapot jelzőcsík (`●`), és **`Alt + Kattintás`** osztott nézetes indítás.
- **Lebegő előnézeti kártyák (`SidebarPreviewPopup`):**
  - *Wavebox konténer-előnézet:* élő fül-bélyegképek (`QWebEngineView::grab()`), gyors **Konténer altatás (`🌙`)**, **Konténer némítás (`🔊`)**, szerkesztés, gyorsműveletek és app-lista.
  - *Sidekick app-drawer:* app-szintű előzmények (`LEGUTÓBB HASZNÁLT`), megnyitás másik konténerben/fiókkal, némítás és **`Close App (Altatás)`**.
- **Globális kereső 2.0 (`CommandPaletteDialog`, `🔍` / `Ctrl+K` / `Alt+S`):** Spotlight-szerű, keret nélküli kereső szekciókkal (Gyorsbillentyűk, Fülek, Konténerek/Appok, Könyvjelzők, Előzmények, Parancsok), jobb oldali billentyűsapkákkal és `↑↓` navigációval.
- **Valós „Megtakarított memória” számláló + Start Page:** Linuxon `/proc/<pid>/statm` RSS-méréssel követi az altatott fülekkel felszabadított RAM-ot, és az `about:blank` kezdőlapon órával, központi keresővel, gyors import/testreszabás linkekkel együtt jeleníti meg.
- **Globális „Ne zavarjanak (`🔔`/`🔕`) és „Konténer-zárolás” (`🔒`)** PIN/jelszó védelemmel.

### Dissenter / Defiant (közösségi és oldal-jegyzet réteg)

- URL-szintű, perzisztens (`data/comments.json`) komment- és jegyzetréteg a jobb oldalsó panelben (`SidePanelWidget`), automatikus tracking/UTM paraméter-tisztítással és olvasólistával (`data/reading_list.json`).

### Brave (adatvédelem, biztonság és fülkereső)

- **Shields / Blocker (*Prototípus — még fejlesztés alatt!*):** `QWebEngineUrlRequestInterceptor` alapú kérés-elfogó (`ShieldInterceptor`) előkészítve hosts/EasyList/uBO/AdGuard/uMatrix szabályokhoz, HTTPS-Only móddal és élő blokkolt-elem listával a jobb oldali panelben.
- **Jobb oldali gyorsdokk (`RightQuickDock`):** `always` / `never` / `hover` megjelenítési módokkal.
- **Brave-stílusú „Lapkereső” (`Ctrl+Shift+A`, `TabSearchPopup`):** kétsoros füllista faviconnal, domainnel, a `lastActiveUtc` alapján számolt relatív aktivitási idővel (`X másodperce/perce/órája`) és azonnali `×` bezárás gombbal.

### Zen Browser (letisztultság és fókusz)

- **Letisztult fülcsík (`ZenTabBar`)**: keret nélküli inaktív fülek, kiemelt aktív kártya, aktív konténer-jelvény a fülsáv elején, Kompakt mód (`Ctrl+Shift+C`), **Fókusz mód (`Ctrl+Shift+F`)** és Split View.

### Microsoft Edge (Chromium/Blink produktivitási eszközök)

- **Sleeping Tabs** (inaktív fülek automatikus és kézi altatása `Discarded` állapottal + `💤` jelzés).
- **Lapműveletek központ (`⌄` a fülsáv elején):** gyors váltás **Függőleges lapokra (`Ctrl+Shift+V`)**, **Lapok rendszerezése** (duplikátumok törlése, domain szerinti rendezés, azonnali altatás), valamint tételes **Legutóbb bezárt** lista.
- **Web Capture (`Ctrl+Shift+S`):** képernyőmentés vágólapra és időbélyeges (`capture_YYYYMMDD_HHmmss.png`) PNG fájlba a `captures/` mappába.

---

## 3. Megvalósított lépések (1–14)

- **1–7. lépés (kész):** Qt 6 + Qt WebEngine (Blink) alap, 5 izolált konténer (`Alap`, `Munkahely`, `Kutatás`, `Közösségi`, `Szórakozás`), Dissenter kommentréteg, Sleeping Tabs, Split View, Kompakt mód, Függőleges fülek, Web Capture.
- **8. lépés (kész):** Teljes portable mappastruktúra, menüsáv, ikonok, `about:blank` offline háttérkép (`wallpapers/`), bővítménykezelő és portable jelszókezelő dialógus (titkosítás még hátravan).
- **9. lépés (alapok kész, motor fejlesztés alatt):** `ShieldInterceptor` hálózati szűrő-prototípus (`data/lists/`, `@@` kivételek, `$script|image|frame|xhr|css|3p`, HTTPS-Only, jobb oldali uMatrix panel).
- **10. lépés (kész):** GitHub Actions CI ([`.github/workflows/ci.yml`](.github/workflows/ci.yml)), AGPL-3.0-or-later + kereskedelmi kettős licenc, letöltéskezelő, `Ctrl+F` keresősáv, `.js` UserScript motor, kényszerített sötét mód.
- **11. lépés (kész):** Kétnyelvű (`hu`/`en`) `I18n` réteg, könyvjelzők és mappák (`bookmarks.json`), előzmények + URL-kiegészítés (`history.json`), munkamenet-visszaállítás (`session.json`), fül rögzítése/némítása.
- **12. lépés (prototípus kész):** Önálló Rust `bm_shield_core` C-ABI crate (`rust/bm_shield_core/`, `-DBM_ENABLE_RUST_SHIELD=ON` opcionális flag) + `WebExtensionBridge` (`.crx`/`.xpi` `content_scripts` kicsomagolása és injektálása Linuxon `unzip`-pel).
- **13. lépés (kész):** Sötét / Világos téma (`Theme`), Sidekick/Chrome/Edge/Brave-stílusú többprofilos kezelő saját avatarral, F12 / `Ctrl+Shift+I` DevTools sötét témával, `Ctrl+U` forráskód, jobb oldali hamburgermenü.
- **14. lépés (kész):**
  - Sidekick + Wavebox + Edge + Brave integrált UI/UX: `CommandPaletteDialog` 2.0 (Spotlight + shortcut keycaps + history), `TabSearchPopup` (`⌄` / `Ctrl+Shift+A`), `SidebarPreviewPopup` (élő thumbnail + app drawer), 2×2 mozaik opció, globális DND, konténer zárolás, Fókusz mód (`Ctrl+Shift+F`), `/proc/<pid>/statm` alapú `Saved memory` számláló, megújult `about:blank` Start Page (`bmsb://` belső akciókkal).
  - Időbélyeges képernyőmentés (`capture_YYYYMMDD_HHmmss.png`).
  - `CMAKE_EXPORT_COMPILE_COMMANDS ON` + `.clangd` támogatás.
  - Multi-platform Release workflow ([`.github/workflows/release.yml`](.github/workflows/release.yml)) automatikus `master` merge-dzsel és pushsal.

---

## 4. Hátralévő / fejlesztés alatt álló feladatok (Következő fázisok)

- **15. fázis — Valódi Shields / Adblocker befejezése (magas prioritás):**
  - A Rust `bm_shield_core` bekötése közvetlenül a `ShieldInterceptor`-ba alapértelmezettként (`adblock-rust` motorral).
  - Kozmetikai szűrés (`##` / `#@#` CSS elemrejtés), automatikus EasyList/uBlock lista-frissítő, CNAME/tracking tisztítás és WebRTC/fingerprinting védelem.
- **16. fázis — Biztonságos jelszókezelő és automatikus kitöltés:**
  - `data/passwords.json` titkosítása mesterjelszóval (Argon2id kulcslevezetés + AES-256-GCM / libsodium), automatikus űrlap-kitöltő `QWebEngineScript`.
- **17. fázis — WebExtension bővítmény-támogatás kiterjesztése:**
  - Cross-platform `.zip`/`.crx`/`.xpi` kicsomagolás külső `unzip` parancs nélkül (Windows/macOS kompatibilitás).
  - Alap `chrome.storage` / `chrome.runtime` polyfill réteg az egyszerűbb kiegészítőkhöz.
- **18. fázis — Power-user testreszabás és tesztek:**
  - Testreszabható gyorsbillentyű-szerkesztő (`Configure shortcuts`), nevesített mentett munkamenet-csomagok (*Collections / Sessions*), automatizált Qt Test egységtesztek.
