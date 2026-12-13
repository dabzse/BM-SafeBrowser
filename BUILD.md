# Building BM::SafeBrowser()

> **Portable output:** All runtime folders (`data/`, `fonts/`, `icons/`, `wallpapers/`, `extensions/`, `plugins/`, `captures/`, `downloads/`, `docs/`) are automatically created beside the `bmsb` binary inside `build/`.

---

## 1. Linux Prerequisites

### Fedora

```bash
sudo dnf install -y cmake ninja-build gcc-c++ pkgconf-pkg-config qt6-qtbase-devel qt6-qtwebengine-devel qt6-qtsvg-devel
```

### Debian

```bash
sudo apt update
sudo apt install -y build-essential cmake ninja-build pkg-config qt6-base-dev qt6-webengine-dev qt6-svg-dev libgl1-mesa-dev
```

### Arch Linux

```bash
sudo pacman -S --needed cmake ninja base-devel qt6-base qt6-webengine qt6-svg
```

---

## 2. Configure, Build & Run

```bash
cmake -B build -S . -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 8
./build/bmsb
```

*(Optional)* Enable the experimental Rust `bm_shield_core` C-ABI crate check/link during build (requires `cargo` / `rustc`):

```bash
cmake -B build -S . -G Ninja -DCMAKE_BUILD_TYPE=Release -DBM_ENABLE_RUST_SHIELD=ON
cmake --build build -j 8
```

---

## 3. Parallel Build Flag (`-j 4` vs `-j 8`)

The `-j` (`--parallel`) flag specifies the **maximum number of C++ compilation jobs** run simultaneously:

- **`-j 4`**: compiles up to **4** translation units in parallel.
- **`-j 8`**: compiles up to **8** translation units in parallel.

**Key differences:**

1. **Identical output:** The resulting `bmsb` binary is completely identical either way.
2. **Speed:** For a clean/full build (or when many files change), `-j 8` is noticeably faster on machines with 8 or more CPU threads. On incremental builds (1–2 changed files), there is no real difference.
3. **CPU & RAM usage:** `-j 8` uses roughly twice as much RAM during compilation (each C++/Qt compilation unit can take several hundred MB of memory). Use `-j 4` if you have limited RAM or want the system to stay responsive while multitasking.

---

## 4. Windows & macOS Notes

- **Windows:** Qt WebEngine requires **MSVC** (`win64_msvc2022_64`, not MinGW). Configure from an MSVC x64 Developer Command Prompt with Qt 6 (`qtwebengine`, `qtpositioning`, `qtwebchannel`, `qtsvg`) on `CMAKE_PREFIX_PATH`, then deploy runtime DLLs beside `bmsb.exe` using `windeployqt`.
- **macOS:** Build with Qt 6 (`clang_64` + `qtwebengine`, `qtpositioning`, `qtwebchannel`, `qtsvg`), bundle Qt/WebEngine frameworks into an `.app` via `macdeployqt`, and keep the portable runtime folders inside `Contents/MacOS/`.

See [`.github/workflows/release.yml`](.github/workflows/release.yml) for the exact automated build and packaging commands for Linux, Windows, and macOS.
