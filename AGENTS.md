# AGENTS.md — eenk Project Guide

This file provides context and instructions for AI coding agents working on the eenk ecosystem.

---

## Ecosystem Overview

The eenk project is an interactive fiction runtime for the **Xteink X4 and X4Pro** e-ink devices. It consists of three repositories:

| Repository | Description |
|-----------|-------------|
| **[eenk](https://github.com/t0mg/eenk)** | Core C++ firmware for the ESP32-C3 hardware and SDL desktop simulator. This is the **primary** repository. |
| **[eenky](https://github.com/t0mg/eenky)** | Electron + Vue 3 IDE for authoring Ink stories, running the SDL simulator, and flashing firmware to the device via USB. Fork of inkle's Inky. |
| **[inkcpp](https://github.com/t0mg/inkcpp)** | Fork of the inkcpp C++ Ink runtime with eenk-specific patches (branch: `eenk-patches`). Used as a submodule by both eenk and eenky. |

---

## Repository Architecture & Submodule Rules

The repositories are cross-linked via git submodules:

```
eenk (primary repo)
├── lib/freeink-sdk  → Free-Ink/freeink-sdk (main branch)
└── lib/inkcpp       → t0mg/inkcpp (eenk-patches branch)
```

eenky is a **separate repository** (not a submodule of eenk). It has its own submodule structure:

```
eenky
├── eenk/    → t0mg/eenk (submodule pointing at the primary repo)
└── inkcpp/  → t0mg/inkcpp (eenk-patches branch)
```

> [!CAUTION]
> **Never modify `lib/freeink-sdk` submodule files.**
> `freeink-sdk` is an upstream hardware SDK. Do NOT make changes inside `lib/freeink-sdk/`. Any host/native build shims, wrappers, or mock headers must be placed in `src/hal/sdl/mock/` or within `eenk`'s own source tree, never directly in `freeink-sdk`.

> [!IMPORTANT]
> **Submodule Pointer & CI Release Synchronization**:
> In Git, `eenky` pins a specific commit SHA of the `eenk` submodule. GitHub Actions CI (`build-executables.yaml`) checks out this exact pinned commit.
> Whenever you make changes in `eenk` (such as firmware, simulator binaries, `WritingForEenk.md`, or documentation):
> 1. Commit and push changes in the primary `eenk` repository.
> 2. In `eenky`, run the one-step updater from `app/`:
>    ```sh
>    cd app
>    npm run update-submodules
>    ```
>    *(This runs `git submodule update --remote`, rebuilds `eenk-sim.exe` & `inkcpp_cl.exe`, synchronizes `eenk_version.txt`, and rebuilds `CombinedDocumentation.md` & `embedded.html`).*
> 3. Verify submodule status via `git submodule status` (a `+` prefix indicates your local submodule commit differs from the committed pointer).
> 4. Stage and commit the updated submodule pointer and generated files in `eenky`:
>    ```sh
>    git add eenk app/main-process/ink/eenk_version.txt app/resources/Documentation/
>    git commit -m "Update eenk submodule, binaries, and documentation"
>    git push origin master
>    ```
> Failing to commit the updated submodule pointer in `eenky` will cause GitHub Actions packaging workflows to package old documentation and old simulator binaries.

---

## eenk Repository (Firmware & Simulator)

### Build System

eenk uses **PlatformIO** with the following build environments defined in `platformio.ini`:

| Environment | Target | Purpose |
|------------|--------|---------|
| `native` | Host (MinGW/SDL2) | Desktop simulator, renders to SDL2 window |
| `x3x4` | ESP32-C3 | Main firmware for Xteink X3 and X4 hardware (unlocked & USB-locked) |
| `x4pro` | ESP32-S3 | Main firmware for Xteink X4 Pro hardware |
| `x4c` | ESP32-S3 | Main firmware for Xteink X4 Classic hardware |
| `sticky` | ESP32-S3 | Main firmware for Seeed Studio reTerminal Sticky hardware |

**Build commands:**
```sh
pio run -e native          # Desktop simulator
pio run -e x3x4            # Main firmware (X3 / X4)
pio run -e x4pro           # Main firmware (X4 Pro)
pio run -e x4c             # Main firmware (X4 Classic)
pio run -e sticky          # Main firmware (Seeed Sticky)
pio test -e native         # Unit tests (native only)
```

> [!NOTE]
> All ESP32 targets (`x3x4`, `x4pro`, `x4c`, `sticky`) use symmetric A/B OTA partitions (CrossPoint-compatible layout in `partitions.csv`) and perform in-app SD firmware updates via `src/fwupdate/`. There is no separate `esp32c3_updater` environment.

> [!IMPORTANT]
> **After making changes, always build `native`, `x3x4`, `x4pro`, `x4c`, and `sticky` targets** to verify cross-platform compatibility. The native build uses host g++ with SDL2; the ESP32 builds use the ESP-IDF Arduino framework.

### Partition Layout

Both ESP32-C3 (X3/X4) and ESP32-S3 (X4 Pro) share the same 16 MB CrossPoint-compatible partition table (`partitions.csv`):

| Partition | Type | Offset | Size | Purpose |
|-----------|------|--------|------|---------|
| `nvs` | data | 0x9000 | 20 KB | Non-volatile storage (settings, boot state; shared with CrossPoint's `devid`) |
| `otadata` | data | 0xE000 | 8 KB | OTA boot selection metadata |
| **`app0`** | app (ota_0) | 0x10000 | **6.25 MiB** | Primary OTA slot — full interactive fiction runtime |
| **`app1`** | app (ota_1) | 0x650000 | **6.25 MiB** | Alternate OTA slot — full runtime (symmetric A/B updates) |
| `spiffs` | data (spiffs) | 0xC90000 | **3.375 MiB** | Raw Ink story cache on X3/X4 (unused on X4 Pro, which loads stories into PSRAM) |
| `coredump` | data | 0xFF0000 | 64 KB | Crash dump storage |

**Key constraints:**
- `app0` and `app1` are symmetric 6.25 MiB OTA slots so devices (including USB-locked units) can update `eenk` or switch back to CrossPoint directly from the MicroSD card without repartitioning.
- On X3/X4 (no PSRAM), `FlashCache` uses `spiffs` as a raw erase/write/mmap story cache (max 3.375 MiB) and falls back to legacy `ink_cache` partitions if present.
- On ESP32-S3 targets (X4 Pro, X4 Classic, Seeed Sticky), stories load directly into PSRAM (`HAS_FLASH_CACHE = 0`).
- `src/fwupdate/` contains verbatim CrossPoint Reader flasher files (MIT licensed, see `src/fwupdate/LICENSE`). Never edit the verbatim files directly; extend `src/fwupdate/compat/HalStorage.h` instead.

### Source Code Layout

```
src/
├── main.cpp                  # Application entry point, main loop
├── book/
│   ├── BookEngine.cpp/.h     # Core EPUB reader runtime engine
│   ├── BookFontManager.cpp/.h # FontChain builder and font loader
│   ├── EpdBookFont.cpp/.h    # EpdFont/StreamingEpdFont to RenderFont adapter
│   ├── SdBookSource.cpp/.h   # BookSource file I/O adapter (SD / stdio)
│   └── SdCacheStorage.cpp/.h # CacheStorage cache directory adapter
├── engine/
│   ├── InkEngine.cpp/.h      # Core Ink story execution engine
│   ├── ZMachineEngine.cpp/.h # Z-machine parser runtime (touch S3 + native, via EenkZCore + FreeInkUI OSK)
│   └── StorySaveManager.cpp/.h # ENK2 save game serialization & checkpoint manager
├── fwupdate/
│   ├── FirmwareFlasher.cpp/.h  # Verbatim CrossPoint SD firmware flasher (MIT)
│   ├── OtaBootSwitch.cpp/.h    # Verbatim CrossPoint raw otadata switcher (MIT)
│   ├── FirmwareBoardTag.cpp/.h # Verbatim CrossPoint board-tag guard (MIT)
│   ├── EenkAppDesc.c           # Weak esp_app_desc override ("eenk" + version)
│   ├── OtaSlotDesc.h           # Freestanding ESP32 esp_app_desc_t + SHA-256 parser
│   ├── skip_efuse_blk_check.c  # C3/X3 eFuse block revision check override (MIT)
│   ├── SdFirmwareUpdate.cpp/.h # Blocking eenk UI flow for SD firmware updates
│   ├── compat/HalStorage.h     # Minimal HalStorage shim over SD_FS (SD / SD_MMC)
│   └── LICENSE                 # CrossPoint Reader MIT license notice
├── i18n/
│   ├── I18n.cpp/.h           # Runtime UI language selection (tr, setLanguage), format & UTF-8 uppercase helpers
│   ├── StringIds.h           # X-macro list of every UI string id (enum class StrId)
│   ├── I18nTables.h          # constexpr table builder shared by the language files
│   ├── lang_en.cpp           # English UI strings (complete; fallback for every language)
│   └── lang_fr.cpp           # French UI strings
├── hal/
│   ├── IDisplay.h            # Display hardware abstraction interface
│   ├── IFrontlight.h         # Frontlight hardware abstraction interface
│   ├── IInput.h              # Input hardware abstraction interface
│   ├── IStorage.h            # Storage hardware abstraction interface
│   ├── esp32/                # Unified BoardConfig-driven ESP32-C3/S3 HAL
│   │   ├── HalTypes.h        # Target capability macros & type aliases
│   │   ├── HalInit.cpp/.h    # Power rails, cold-boot recovery, sleep, peripherals
│   │   ├── EspEinkDisplay.cpp/.h   # FreeInkDisplay + GfxRenderer wrapper
│   │   ├── EspInput.cpp/.h         # FreeInk InputManager (buttons + touch)
│   │   ├── EspFrontlight.h         # FreeInk FrontlightManager wrapper
│   │   ├── EspSdStorage.cpp/.h     # SPI SD storage (X3/X4, Sticky)
│   │   ├── EspSdmmcStorage.cpp/.h  # SDMMC storage (X4 Pro, X4 Classic)
│   │   └── FlashCache.cpp/.h       # Raw flash mmap story cache (non-PSRAM)
│   └── sdl/                  # SDL2 desktop simulation implementations
│       └── mock/             # Mock Arduino/ESP headers for native build
├── os/
│   ├── AppSettings.cpp/.h    # User preferences (fonts, margins, sleep)
│   ├── BootManager.cpp/.h    # Boot mode management (NVS-based)
│   └── SdFontCatalogue.cpp/.h # SD card font discovery
├── serial/
│   └── SerialFileServer.cpp/.h # USB serial file transfer protocol
├── ui/
│   ├── SystemUI.cpp/.h       # Top-level UI coordinator
│   ├── Library.cpp/.h        # Story library browser
│   ├── MenuModalWidget.cpp/.h # Selectable menu modal widget (story menu & submenus)
│   ├── SettingsView.cpp/.h   # Settings menu
│   ├── BatteryWidget.cpp/.h  # Battery indicator
│   ├── HeaderWidget.cpp/.h   # Header bar
│   ├── FooterWidget.cpp/.h   # Footer bar
│   └── StoryMetadata.cpp/.h  # Story metadata parsing
```

> [!NOTE]
> **Keep this layout up to date.** When adding new source files or directories, update the tree above so agents can orient themselves.

### Libraries (`lib/`)

| Library | Purpose |
|---------|---------|
| `ArabicShaper` | Arabic text shaping for RTL rendering |
| `EenkCore` | Freestanding interactive fiction engine core (metadata, markup, tags, pager, package planner, ENK3 saves, `inkcpp` runner) shared with CrossPlay |
| `EenkZCore` | Freestanding Z-machine (v1–v5, v7–v8, Z-Blorb, Quetzal, lexicon, session controller) shared between `eenk` firmware and `eenk-dessen` |
| `EpdFont` | Bitmap font format and rendering |
| `ExternalFont` | SD card font loading |
| `FsAdapter` | Filesystem abstraction (SD/SPIFFS/Stdio) |
| `GfxRenderer` | High-level graphics renderer (text layout, drawing primitives) |
| `Hyphenation` | Text hyphenation for justified text |
| `Logging` | Debug logging utilities |
| `ScriptDetector` | Script/language detection (Latin, Arabic, Thai, etc.) |
| `ThaiShaper` | Thai text shaping |
| `Utf8` | UTF-8 encoding/decoding utilities |
| `freeink-sdk` | **Submodule** — Hardware abstraction SDK (BoardConfig, EInkDisplay, InputManager, BatteryMonitor, PowerManager, XteinkDetect) |
| `inkcpp` | **Submodule** — Custom inkcpp Ink runtime |

> [!NOTE]
> **Keep this table up to date.** When adding new libraries under `lib/`, add a row here.

### Golden Screenshot Testing

When making **display-related changes**, always add or update golden screenshot tests in `test/test_main.cpp`:

1. The tests use the native simulator to render UI components.
2. Output screenshots are saved as `.bmp` files to `test/golden/`.
3. Golden reference files are tracked in git (e.g., `test_battery_widget.bmp`, `test_library.bmp`).
4. There is **no automated pixel comparison** — after running the tests, use `git diff` (or your git client) to check whether any golden files have changed.

**Workflow:**
```sh
pio test -e native            # Run all tests — regenerates golden screenshots
git diff test/golden/          # Check for visual changes
```
If diffs are intentional (the UI changed), commit the updated golden files. If not, fix the regression.

Existing golden tests cover: battery widget, external fonts, built-in fonts, game library, modal dialogs, settings view, story player, and system UI.

### Papyrix Heritage

eenk uses a lot of code originally from the [papyrix-reader](https://github.com/bigbag/papyrix-reader) firmware (though it is NOT a git fork). When implementing new features, always consider:
- Does papyrix already implement this feature? If so, study its approach.
- Are there relevant utility classes or hardware drivers in papyrix that could be adapted?
- The BootManager's NVS strategy and display driver architecture were influenced by papyrix patterns.

### Hardware Notes

- **Supported Devices**: Xteink X3 (792×528, UC8253/UC8279), Xteink X4 (800×480, SSD1677), Xteink X4 Pro (800×480, SSD1677/UC8179, touch + frontlight), Xteink X4 Classic (800×480, SSD1677/UC8179/UC8279, buttons-only), Seeed Studio reTerminal Sticky (800×480, SSD1677, touch)
- **Display**: Monochrome e-ink display driven via FreeInk SDK facade
- **MCU**: ESP32-C3 (X3/X4) or ESP32-S3 (X4 Pro, X4 Classic, Sticky)
- **Storage**: SD card (SPI/SDMMC) + 16 MB flash
- **Power**: Latching power circuit — deep sleep physically cuts power, destroying RTC memory. Always test sleep/wake on battery, NOT USB (USB keeps the MCU powered, giving false results).

### Story Format & Sidecar Files

Stories go through a two-stage compilation pipeline in eenky:

1. **inklecate** compiles `.ink` source to `.json` (standard Ink JSON).
2. **inkcpp_cl** compiles `.json` to `.bin` (compact binary for the inkcpp runtime).
3. eenky then **prepends a 128-byte metadata header** (`StoryMetadata` in `src/ui/StoryMetadata.h`) containing title, author, compile timestamp, flags, and an optional font hint. The device reads this header to populate the game library without loading the full story.

**Sidecar files** are placed alongside the `.bin` on the SD card:

- **Fonts**: `.epdfont` files converted from `.ttf` by eenky at compile time. Font resolution is multi-layered:
  1. Check built-in font tokens (e.g. `sans`, `serif`).
  2. Search the story's own folder on SD (e.g. `/eenk/mystory/myfont.epdfont`).
  3. Search the global `/fonts/` folder on SD.
  4. Fall back to the user's device font setting.
  
  Variants (`-bold`, `-italic`, `-bolditalic`) follow the same resolution chain; missing variants trigger synthetic fallbacks.

See `WritingForEenk.md` for the full authoring-facing documentation of metadata tags, fonts, and SD card layout.

---

## eenky Repository (IDE)

### Technology Stack

| Layer | Technology |
|-------|-----------|
| Desktop framework | Electron |
| Frontend | Vue 3 + Vite |
| Code editor | CodeMirror 6 with Ink language support |
| State management | Pinia |
| Backend tests | Mocha + Chai |
| Frontend tests | Vitest + Vue Test Utils |
| Ink compilation | inklecate (`.ink` → `.json`) + inkcpp_cl (`.json` → `.bin`) |

### Key eenky Commands

```sh
# From app/ directory:
npm run setup              # Build/copy simulator and compiler binaries into place
npm run update-submodules  # Pull latest submodule commits, rebuild binaries, sync docs & version
npm start                  # Launch dev mode (Vite + Electron concurrently)
npm run test               # Run Mocha unit tests

# From app/renderer/ directory:
npm run test               # Run Vitest frontend tests
npm run dev                # Vite dev server only
npm run build              # Production build of the Vue renderer
```

> [!IMPORTANT]
> **Run `npm run setup`** (from the `app/` directory) whenever the parent `eenk` repo has changes that affect the native simulator binary. This rebuilds and copies `eenk-sim.exe` and `inkcpp_cl.exe` into the expected locations.

> [!NOTE]
> If you have **uncommitted changes** in the primary `eenk` repository that you want to test in the simulator, `npm run setup` will not pick them up (it pulls and builds the submodule from HEAD). Instead, build the native target manually in the primary `eenk` repo and copy the binary directly:
> ```powershell
> # From eenk/ directory
> pio run -e native
> Copy-Item -Path ".pio\build\native\program.exe" -Destination "..\eenky\app\main-process\ink\win\eenk-sim.exe" -Force
> ```

### IDE Architecture

```
eenky/
├── app/
│   ├── main-process/
│   │   ├── main.js            # Electron main process entry
│   │   ├── appmenus.js        # Application menus & keyboard shortcuts
│   │   ├── projectWindow.js   # Project/editor window management
│   │   ├── eenkCompiler.js    # ink → json → bin compilation pipeline
│   │   ├── simulator.js       # SDL simulator process management
│   │   ├── inklecate.js       # inklecate process wrapper
│   │   ├── inkSnippets.js     # Code snippet templates
│   │   ├── preload.js         # Electron preload (IPC bridge)
│   │   ├── deviceWindow.js    # USB device management window
│   │   ├── aboutWindow.js     # About dialog
│   │   └── i18n/              # Internationalization strings
│   ├── renderer/              # Vue 3 + Vite frontend
│   │   ├── src/               # Vue components and stores
│   │   ├── public/            # Static assets
│   │   └── vitest.config.js   # Frontend test configuration
│   ├── test/                  # Mocha backend tests
│   └── resources/             # Documentation, icons, assets
├── scripts/
│   ├── setup.js               # Builds and copies backend binaries
│   └── copy-sim.js            # Copies simulator binary
├── bin/                       # Platform-specific compiled binaries
├── eenk/                      # Submodule → t0mg/eenk
└── inkcpp/                    # Submodule → t0mg/inkcpp
```

### Binary Resolution

The IDE expects these backend binaries in `app/main-process/ink/<platform>/`:

| Binary | Source | Purpose |
|--------|--------|---------|
| `inklecate_*` | Bundled from Inky fork | Converts `.ink` → `.json` |
| `inkcpp_cl` | Built from `inkcpp/` submodule | Converts `.json` → `.bin` for hardware |
| `eenk-sim` | Built from `eenk/` submodule via PlatformIO | Pixel-accurate e-ink simulator |

### Testing Guidelines

- Write unit tests for every new feature.
- Increase test coverage where it's lacking — especially around the compilation pipeline and serial communication.
- Backend tests (Mocha) go in `app/test/`.
- Frontend tests (Vitest) go alongside Vue components in `app/renderer/src/`.

### Keyboard Shortcuts

Shortcuts are defined in `app/main-process/appmenus.js`. Key shortcuts include `Ctrl+P`/`Cmd+P` for Goto Anything.

> [!IMPORTANT]
> When adding or modifying keyboard shortcuts, always:
> 1. Update the shortcuts definition in `appmenus.js`.
> 2. Verify the Shortcuts help window (`app/renderer/src/components/Modals.vue`) is properly updated to reflect the change.
> 3. Check for conflicts with existing Electron or CodeMirror shortcuts.
> 4. Update the shortuts table in `eenky/docs/pages/eenky.md` in the root repository.

---

## General Conventions

### Documentation

> [!IMPORTANT]
> Always check whether `README.md` files need updating after making feature changes — both in eenk and eenky. Also consider updating `WritingForEenk.md` if authoring-facing features change (tags, fonts, Ink extensions).

### Build Verification Checklist

After making firmware changes in eenk:
- [ ] `pio run -e native; Copy-Item -Path ".pio\build\native\program.exe" -Destination "..\eenky\app\main-process\ink\win\eenk-sim.exe" -Force` builds successfully
- [ ] `pio run -e x3x4` builds successfully
- [ ] `pio run -e x4pro` builds successfully
- [ ] `pio run -e x4c` builds successfully
- [ ] `pio run -e sticky` builds successfully
- [ ] `pio test -e native` passes (golden screenshots match or are intentionally updated)

### Commit & Release Workflow

1. Make firmware or documentation changes in the **primary eenk repo** and commit/push them to `origin/main`.
2. Test `native`, `x3x4`, `x4pro`, `x4c`, and `sticky` targets before finishing firmware changes.
3. If changes affect the simulator, `WritingForEenk.md`, or web tools:
   - Switch to the `eenky` repository.
   - Run `cd app && npm run update-submodules` to pull the latest `eenk` commit, recompile binaries, synchronize `eenk_version.txt`, and regenerate `CombinedDocumentation.md` / `embedded.html`.
   - Run `git submodule status` to verify the `eenk` submodule is tracking the expected commit.
   - Stage and commit the submodule pointer and generated assets:
     ```sh
     git add eenk app/main-process/ink/eenk_version.txt app/resources/Documentation/
     git commit -m "Update eenk submodule, binaries, and documentation"
     git push origin master
     ```
4. If `inkcpp` was modified, update and commit the submodule pointer in both `eenk` and `eenky`.
5. Trigger GitHub Actions packaging workflow only **after** the submodule pointer in `eenky` has been pushed.

### UI Strings & Localization

- Never hard-code user-visible text: add the key to `EENK_I18N_KEYS` in `src/i18n/StringIds.h` and its English text to `lang_en.cpp` (a compile-time check requires English to be complete), then use `I18n::tr(StrId::KEY)`. Other languages may lag behind: missing keys fall back to English, but please add translations when you can.
- Use `I18n::format()` for strings with parameters; every translation must keep the English `%` conversions (enforced by `test_i18n_tables`).
- The language is chosen at runtime (`AppSettings::language`, Options → Language), so never cache `I18n::tr()` results in statics, default arguments or files.
- Uppercase UI text with `I18n::toUpper()` (UTF-8 aware), never byte-wise `toupper()`.

### Platform Macros

| Macro | When Defined | Use For |
|-------|-------------|---------|
| `PLATFORM_ESP32` | ESP32-C3 & ESP32-S3 builds | Hardware-specific code (GPIO, SPI, NVS, I2C) |
| `PLATFORM_NATIVE` | Native/SDL builds | Desktop simulation stubs and SDL rendering |
| `HAS_SD_CARD` | ESP32-C3 builds | SD card filesystem access |

### Code Style

- C++17 (`-std=gnu++17`) across all targets.
- Use the HAL interfaces (`IDisplay`, `IInput`, `IStorage`) to keep hardware-specific code isolated in `hal/esp32/` and `hal/sdl/`.
- Keep the inkcpp runtime compiled with `-DINKCPP_NO_STD -DINKCPP_NO_RTTI -DINKCPP_NO_EXCEPTIONS` on ESP32 for size.
- Use `#ifdef PLATFORM_ESP32` / `#ifdef PLATFORM_NATIVE` guards for platform-specific code in shared files.
