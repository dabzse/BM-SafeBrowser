# Bundled Fonts (`resources/fonts/`)

Place font files here so **BM::SafeBrowser()** can load them at startup via `QFontDatabase::addApplicationFont()`.

- **Qt Widgets UI (Sidebar, Tabs, URL Bar):** requires `.ttf` or `.otf` files (e.g. `Inter-Regular.ttf`, `Inter-SemiBold.ttf`, `JetBrainsMono-Regular.ttf`).
- **Note on `.woff2`:** `QFontDatabase` does not load `.woff2` directly for native Qt Widgets; `.woff2` files are only usable inside Blink/WebEngine internal HTML/CSS pages. If you want `Inter` and a monospace font for the browser UI itself, use `.ttf` or `.otf` here.
