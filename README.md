# eenk - Interactive Fiction Firmware for ESP32 based Xteink ereaders

Welcome to **eenk**, a custom firmware designed to run **Ink** interactive fiction stories on the ESP32 based Xteink ereaders (X3, X4, X4 Pro), utilizing the [inkcpp](https://github.com/t0mg/inkcpp) C++ runtime.

> [!TIP]
> If you are interested in installing and using eenk rather than looking at firmware development, check out the [eenk website](https://t0mg.github.io/eenk/)!

> [!NOTE]
> **USB-Lock & Dual-Boot support (since v0.2.0)**: Because `eenk` shares the symmetric A/B partition table with [CrossPoint](https://crosspointreader.com/), both USB-unlocked and USB-locked X3/X4/X4 Pro devices can **dual-boot `eenk` alongside CrossPoint** (flashing `x3x4-firmware.bin` / `x4pro-firmware.bin` from MicroSD or via the OTA-aware Web Flasher) and switch back in ~1 second from **Options → Switch Firmware** or the **Story Menu**.

This project supports the following build configurations managed via PlatformIO:
- **`native`**: A desktop simulation of the runtime, using an 800x480 SDL2 graphical window to simulate the e-ink display for testing.
- **`x3x4`**: The main firmware build for ESP32-C3 hardware (Xteink X3 and X4, both USB-unlocked and USB-locked).
- **`x4pro`**: The firmware build for ESP32-S3 hardware (Xteink X4 Pro).
- **`x4c`**: The firmware build for ESP32-S3 hardware (Xteink X4 Classic).
- **`sticky`**: The firmware build for ESP32-S3 hardware (Seeed Studio reTerminal Sticky).

> [!CAUTION]
> X4 Classic and Sticky have not yet been tested on actual hardware and are therefore currently not distributed in eenk releases.

---

## Project Architecture

The eenk ecosystem relies on two repositories working together through git submodules:

- **`eenk`** (the firmware, this repository): The core C++ firmware and SDL simulation runtime. It handles rendering to the e-ink display (or SDL window) and executing the compiled Ink binary using the `inkcpp` runtime. This is a PlatformIO project.
- **`eenky`** (the desktop IDE, [that repository](https://github.com/t0mg/eenky)): The Electron-based editor and toolchain. It provides the UI to write Ink stories, compile them to JSON and then to `.bin`, run the SDL simulator from `eenk`, and finally flash the compiled firmware to the device via Web Serial.

> [!NOTE]
> `eenky` includes `eenk` as a submodule to build the simulator backend.

---

## Desktop Simulation (`native` configuration)

The native configuration compiles a host executable that runs the compiled story interactively in an 800x480 SDL2 graphical window, to simulate the e-ink experience. This executable is used by the eenky IDE to preview stories before flashing them to the device.

### Building the Native Target

Ensure that the MinGW compiler suite (`g++`) is in your PATH. For example on Windows, you can install it via [MSYS2](https://www.msys2.org/), and the compiler path is typically `C:\msys64\mingw64\bin`.

```powershell
# Add MinGW bin folder to PATH and run PlatformIO build
$env:PATH="C:\msys64\mingw64\bin;$env:PATH"
pio run -e native
```

### Running the Native Target
Once built, the executable is created at `.pio/build/native/program.exe`. The runtime standard libraries and SDL2 are statically linked, so you can execute the program directly with a compiled story file:

```powershell
# Run with a compiled story
.pio\build\native\program.exe path/to/story.bin
```

Use the **Arrow Keys** to navigate choices, and **Enter** to confirm.

### Running Unit Tests
Unit tests are built using the PlatformIO Unity framework. The tests cover scripting detection, rendering components, and generate E-Ink simulator screenshots in `test/golden`.

```powershell
pio test -e native
```

---

## ESP32-C3 Target (`x3x4` configuration)

The `x3x4` environment builds the firmware for physical ESP32-C3 hardware (Xteink X3 and X4).

### Story Caching & Memory Mapping (`spiffs`)

Because the ESP32-C3 lacks onboard PSRAM, its 400KB of internal SRAM is insufficient to keep full Ink story binaries in memory (in addition to the firmware itself). To address this:
1. The currently selected story binary is copied from the SD card to the `spiffs` flash partition (raw erase/write, no filesystem).
2. The `inkcpp` runtime utilizes ESP-IDF memory mapping (`esp_partition_mmap`) to map the partition memory directly into the MCU's address space.
3. This enables zero-copy execution of Ink stories up to **3.375 MiB** directly from flash without consuming scarce RAM.

### Building & Flashing

To compile the firmware for the Xteink X3 / X4:
```powershell
pio run -e x3x4
```
This produces `.pio/build/x3x4/firmware.bin` (app-only, SD-flashable on locked & unlocked devices) and **`.pio/build/x3x4/firmware-factory.bin`** (merged bootloader + partition table + app, used by the Web Flasher and eenky IDE).

Flashing via CLI:
```powershell
pio run -e x3x4 -t upload
```

Alternatively, you can flash using the **Flash** tab within the eenky IDE, or copy `firmware.bin` to your MicroSD card and flash via **Settings → SD Firmware Update**.

---

## ESP32-S3 Targets (`x4pro`, `x4c`, `sticky`)

The `x4pro`, `x4c`, and `sticky` environments build firmware for ESP32-S3 hardware (Xteink X4 Pro, Xteink X4 Classic, and Seeed Studio reTerminal Sticky).

### Key Architectural Differences

The ESP32-S3 targets differ from the ESP32-C3 implementation in a couple of key ways:

- **Direct PSRAM Execution**: ESP32-S3 targets include onboard PSRAM, allowing Ink stories to be loaded directly into memory rather than using flash memory mapping.
- **Hardware Enhancements**: Board-specific capabilities (such as **touchscreen input**, **frontlight controls**, and I²C fuel-gauge battery monitoring) are driven directly from `freeink-sdk`'s `BoardConfig`.

### Building & Flashing

To compile the firmware for the Xteink X4 Pro (or `x4c` / `sticky`):
```powershell
pio run -e x4pro
```

Flashing via CLI:
```powershell
pio run -e x4pro -t upload
```

---

## UI Language

The device interface (menus, settings, dialogs, error messages) is translated at **compile time**. Available languages: `en` (default) and `fr`.

Pick the language for one build with the `EENK_LANG` environment variable:
```sh
EENK_LANG=fr pio run -e x4c                 # Linux / macOS
$env:EENK_LANG="fr"; pio run -e x4c          # PowerShell
```
or set it permanently in `platformio.ini`, globally in `[common]` or per environment:
```ini
[env:x4c]
custom_lang = fr
```

Story and book content are never translated: only the firmware's own interface is. Unit tests (`pio test`) ignore `custom_lang` and always use English so golden screenshots stay stable.

**Adding a language:** copy `src/i18n/lang_en.h` to `src/i18n/lang_<code>.h`, translate every string (keep the `%` conversions of `*_FMT` strings identical), add an `#elif defined(EENK_LANG_<CODE>)` branch in `src/i18n/I18n.h`, then build with `EENK_LANG=<code>`. A missing key is a compile error. The built-in heading font covers Latin-1 and Œ/œ; the body fonts also cover Latin Extended, Greek, Cyrillic, Arabic and Thai.

---

## Releases & Versioning

### Version scheme

eenk uses [Semantic Versioning](https://semver.org/) with a `v` prefix, starting from `v0.1.0`.
- **Stable releases** - `v0.x.y` - pushed when a milestone is ready for general use.
- **Beta releases** - `v0.x.y-beta.N` - opt-in previews of the next point release.
- **Nightly builds** - auto-tagged `nightly-YYYYMMDD-<run>` - manual dispatch, no stability guarantee.

eenky (the IDE) uses the same scheme but is versioned **independently** - its `package.json` is the single source of truth.

### CI release channels

The GitHub Actions workflow ([`.github/workflows/deploy-docs.yml`](.github/workflows/deploy-docs.yml)) handles all firmware builds and creates GitHub Releases automatically.

| Trigger | Tag generated | `prerelease` flag | Web flasher |
|---------|--------------|-------------------|-------------|
| Push `v*` tag (e.g. `git tag v0.1.0 && git push --tags`) | The tag itself - `v0.1.0` | `false` | ✅ Shown as stable |
| `workflow_dispatch` with a tag supplied | The supplied tag | Configurable | Depends on flag |
| `workflow_dispatch` with no tag | `nightly-YYYYMMDD-<run>` | `true` | ⚠ Shown as pre-release only |

> [!NOTE]
> **All releases are manually triggered.** There are no automatic builds on commits to `main`. This keeps GitHub Releases clean during active development.

### Firmware version in device settings

Every build compiles `EENK_VERSION_STR` into flash via `scripts/build_version.py`, which runs `git describe --tags --always --dirty`. The string is surfaced in the device **Settings → Firmware** row.

| Build context | Example string |
|--------------|---------------|
| Clean tag build (CI) | `v0.1.0` |
| Local build, commits past tag | `v0.1.0-3-ga1b2c3` |
| Local build with uncommitted changes | `v0.1.0-3-ga1b2c3-dirty` |
| No tags in repo at all | `a1b2c3` (short SHA) |

---

## Credits & Acknowledgments

eenk builds upon the work of open-source firmware projects, drivers, and runtime libraries. See [here](credits.md) for the complete list of credits and software acknowledgments.

## License

MIT; see [LICENSE](LICENSE).
