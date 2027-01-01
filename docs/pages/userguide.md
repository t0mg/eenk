<div class="page-content">

# eenk User Guide

Welcome to the **eenk** User Guide! This guide covers everything you need to know about using your Xteink e-ink device running the eenk interactive fiction firmware.

## Overview & Supported Hardware

**eenk** transforms your pocket e-reader into a dedicated, distraction-free Interactive Fiction player for stories written in [inkle's Ink](https://www.inklestudios.com/ink/) narrative language.

### Supported Devices

Both **USB-unlocked** and **USB-locked** Xteink devices are supported. USB-unlocked devices can use the Web Flasher or SD card; USB-locked devices flash the app-only `.bin` directly from the MicroSD card (no repartitioning required).

| Device | Processor | Notes |
|---|---|---|
| **Xteink X4** | ESP32-C3 | Reference platform |
| **Xteink X4 Classic** | ESP32-S3 | Physical buttons only (no touch or frontlight); extra PSRAM is used for faster story loading |
| **Xteink X4 Pro** | ESP32-S3 | Touch and backlight are supported; extra PSRAM is used for faster story loading |
| **Xteink X3** | ESP32-C3 | Same chip as X4 with different screen resolution, now also supported |


## Flashing eenk

eenk works alongside stock Xteink firmware and [CrossPoint Reader](https://crosspointreader.com/) (dual-boot) on both USB-unlocked and USB-locked devices.

### Method 1: Web Flasher (USB-Unlocked Devices)

1. Connect your device via USB-C and open the [Web Flasher](../flasher/) in Chrome or Edge (or inside the [eenky IDE](../eenky)).
2. Select your device (`X3`, `X4`, `X4 Classic`, or `X4 Pro`).
3. Choose a mode:
   - **Install or Update eenk (Recommended):** Works for both first-time installs and updates. If CrossPoint or another firmware is detected, you can choose **Dual-boot** (keep both) or **Overwrite**.
   - **Clean Install (Erase All):** Wipes everything and installs eenk from scratch. Only needed when upgrading from eenk 0.1.x or fixing a broken install.
   - **Backup Full Flash:** Saves a full `.bin` backup of your device (recommended before a Clean Install).
4. Click **Connect Device**, then **Flash Now**.

### USB-Locked Devices

USB-locked devices cannot use the Web Flasher, but you can install and update eenk directly from your MicroSD card.

**Prerequisite:** [CrossPoint Reader](https://crosspointreader.com/) installed on your device (if you are still on stock firmware, install CrossPoint first via their site).

1. Download the app-only firmware from the [latest GitHub Release](https://github.com/t0mg/eenk/releases/latest):
   - **X3 or X4:** `x3x4-firmware.bin`
   - **X4 Classic:** `x4c-firmware.bin`
   - **X4 Pro:** `x4pro-firmware.bin`
   *(Do **not** use `*-firmware-factory.bin`.)*
2. Copy the `.bin` file to your MicroSD card (outside `/stories`, `/books`, and `/fonts`).
3. On your device in CrossPoint, open **SD Firmware Update**, pick the `.bin` file, and confirm.
4. Wait ~15 seconds for the device to flash and reboot into eenk. CrossPoint stays installed alongside it.

**Adding stories on a USB-locked device:** Copy `.eenk` / `.bin` stories into `/stories/` on your MicroSD card from a computer, or switch to CrossPoint and transfer them over Wi-Fi.

---

## Dual-Booting with CrossPoint

Both the Web Flasher (**Install or Update eenk** → **Dual-boot**) and CrossPoint's SD updater install eenk alongside CrossPoint (or another compatible firmware) in the device's two OTA slots (`app0` and `app1`) automatically.

### Switching Firmwares

Right now, switching is one-tap from **eenk**, while returning from **CrossPoint or stock firmware** takes an extra step because those firmwares do not yet include a built-in partition switcher:

- **eenk → CrossPoint / other firmware (~1 second):**
  Open **Options → Switch Firmware**, or select **Switch to CrossPoint** in the Story Menu. Your story progress is saved automatically and the device reboots straight into the other slot.
- **CrossPoint → eenk (on-device, no computer needed):**
  1. Make sure you have a copy of the app-only eenk binary on your MicroSD card (outside `/stories`, `/books`, and `/fonts`): `x3x4-firmware.bin` for X3/X4, `x4c-firmware.bin` for X4 Classic, or `x4pro-firmware.bin` for X4 Pro from the [latest GitHub Release](https://github.com/t0mg/eenk/releases/latest).
  2. In CrossPoint, open **SD Firmware Update**, pick the eenk `.bin` file, and confirm (~15 seconds). CrossPoint remains installed in its own slot.
  *(Tip: If you installed dual-boot over USB using the Web Flasher, copy this `.bin` to your MicroSD card once so you can switch back to eenk anytime without a computer.)*
- **CrossPoint / Stock / other firmware → eenk (over USB, unlocked devices only):**
  If you don't have the eenk `.bin` on your MicroSD card (or your other firmware has no SD updater, such as stock Xteink firmware):
  - Open the [eenk Web Flasher](../flasher/), choose **Switch / Restore Firmware**, connect your device, and click **Swap Boot Partition** to flip directly back to eenk's partition without reflashing.
  - *(Alternatively, you can also use **Switch Partition** on [CrossPoint Debug Tools](https://crosspointreader.com/debug).)*
- **Other firmwares with a built-in slot switcher:**
  If your other firmware provides a **Switch Firmware** or **Switch Partition** option, you can boot straight back into eenk from there.

### Updating Without Losing Dual-Boot

| Goal | USB-Unlocked (Web Flasher) | SD Card / USB-Locked |
|---|---|---|
| **Update eenk** *(keep CrossPoint)* | Run **Install or Update eenk** → **Update eenk & keep CrossPoint**. | Boot into **CrossPoint**, then flash the new eenk `.bin` via CrossPoint's SD updater. |
| **Update CrossPoint** *(keep eenk)* | Boot into **CrossPoint** and use CrossPoint's web flasher, or flash via SD from eenk. | Boot into **eenk**, then flash the new CrossPoint `.bin` via **Options → Firmware Update**. |

> **Note:** Running CrossPoint's Wi-Fi updater while booted in CrossPoint overwrites eenk, but your stories and saves on the MicroSD card are never affected. Just re-flash eenk from SD to restore dual-boot.

## Basic Device Interactions

### Power & Sleep / Wake

- **Power On / Wake Up**: Press and hold the **Power** button for ~2–3 seconds until the display refreshes.
- **Power Off / Sleep**: Press and hold the **Power** button for ~2–3 seconds. The device will save your current progress and show the sleep cover before cutting power.
- **Auto-Sleep**: By default, the device will automatically save and sleep after 2 minutes of inactivity (configurable in Settings).

> Note: When connected via **USB**, the microcontroller remains powered by the USB host. To test true deep sleep and battery longevity, disconnect the USB cable.

### Hardware Controls & Navigation

The Xteink X3 and X4 have 4 chin buttons that we call (from left to right) **BACK**, **CONFIRM**, **LEFT**, **RIGHT**. Additionally there are 3 buttons on the right side of the display, from top to bottom: **POWER**, **UP**, **DOWN**.

The Xteink X4 Classic has the same 4 chin buttons (**BACK**, **CONFIRM**, **LEFT**, **RIGHT**), plus side page-turn buttons (**UP** on the left side, **DOWN** and **POWER** on the right side), with no touchscreen or frontlight.

The Xteink X4 Pro has 3 physical buttons on the sides: **LEFT** on one side, and **RIGHT** and **POWER** on the other. A single additional capacitive button (**MENU**) is located at the center of the chin below the display.

Buttons are used as follows in eenk:

| Control | In Story Player | In EPUB Reader | In Library / Menus | In Settings View |
|---|---|---|---|---|
| **UP / LEFT** | Scroll text up / Previous choice | Previous page | Move selection up | Move selection up |
| **DOWN / RIGHT** | Scroll text down / Next choice | Next page | Move selection down | Move selection down |
| **BACK / QUIT / MENU** | Open exit dialog (save & pause) | Open exit dialog (save & pause) | Open Settings panel | Exit Settings (saves automatically) |
| **CONFIRM / SELECT / POWER (Short press)** | Confirm selected choice | Next page | Launch selected story | Cycle value / Run action |
| **CONFIRM / OPEN (Hold 2 s)** | — | — | Delete selected story or book (asks first) | — |
| **POWER (Long Press)** | Save progress and sleep | Bookmark page and sleep | Sleep | Save settings and sleep |

Generally speaking when there are modal windows or a footer with labels, the corresponding chin button should be used.

In the first example below, the leftmost chin button (BACK) is used to close the modal window, and the rightmost (RIGHT) is used for the Confirm action (the 2 central chin buttons are not used in this case).

![Footer buttons](../assets/images/chin.png)

In the second example above, BACK button is for Back, CONFIRM button is for Change, LEFT button for Prev and RIGHT button for Next.

> Note: In eenky's simulator, arrow keys are used for UP/DOWN/LEFT/RIGHT and the Enter key for CONFIRM.

### Touchscreen Controls (Xteink X4 Pro)

The X4 Pro features a capacitive touchscreen with full touch gestures offering alternative controls:

- **Scroll Narrative**: Swipe **UP** or **DOWN** anywhere on the screen to scroll through previous text.
- **Select Choices**: Tap directly on any choice button on the screen to choose it.
- **Quick Settings Menu**: Swiping **down from the top edge** of the screen opens the Quick Settings panel (see below).

### Quick Settings Menu (X4 Pro)

On the X4 Pro, swipe down from the top edge to access quick controls:

- **Brightness**: Adjust backlight display brightness.
- **Warmth**: Adjust backlight color warmth.
- **Toggles**: Toggle backlight on/off and enable/disable touch controls for scrolling and story choices.
- **Sleep Device**: Put the device to sleep instantly.

## Getting & Transferring Stories

Stories in eenk are distributed as **`.eenk` story packages** compiled with the companion [**eenky IDE**](../eenky/) or downloaded from the [**Stories Catalog**](../stories/) and author websites. A `.eenk` file is a self-contained archive (ZIP format under the hood) that bundles everything needed to run your story.

### Transfer via USB Device Manager (Recommended)

The simplest and fastest way to install stories is over USB without removing the MicroSD card:

1. Turn on your eenk device and remain on the **Library** screen.
2. Connect your device to your computer via USB-C.
3. Open the **Device Manager** in the [eenky IDE](../eenky/) or open the [Web Device Manager](../device-manager/) in a browser that supports Web Serial (such as Google Chrome or Microsoft Edge).
4. Click **Connect** and select your device port (typically named `USB JTAG/serial debug unit` or `USB Serial`)
5. Drag your `.eenk` file onto the upload area. The Device Manager automatically inspects the package and uploads the story into a dedicated folder on your device.
6. When the transfer finishes, click **Disconnect**. The device will refresh its library and your new story will be ready to play immediately.

> **Tip:** You can also install curated stories with a single click directly from the [Stories Catalog](../stories/)!

### Manual Transfer via MicroSD Card

> **Warning:** Direct MicroSD card transfer is **not recommended** because `.eenk` packages cannot be read by the firmware as a single file on the SD card. You must manually extract the package contents first.

If you cannot connect your device via USB, you can unpack and copy stories manually:

1. Turn off your device, remove the MicroSD card, and connect it to your computer using an SD card reader.
2. Rename your story package file from `storyname.eenk` to `storyname.zip`.
3. Extract the ZIP archive on your computer. You will find `story.bin` and any accompanying `.media` or `.epdfont` files.
4. On the MicroSD card, navigate to the `/stories/` folder (create it if it doesn't exist).
5. Create a **new subfolder** named after your story (e.g. `/stories/my_adventure/`).
6. Copy the extracted `story.bin` and sidecar files into that subfolder:

```text
MicroSD Root
├── stories/
│   ├── the_intercept/
│   │   ├── story.bin
│   │   ├── story.media
│   │   └── SpecialElite.epdfont
│   └── my_adventure/
│       ├── story.bin
│       └── story.media
├── books/
│   └── frankenstein.epub
├── fonts/
│   ├── Literata.epdfont
│   └── Literata-bold.epdfont
└── .eenk_saves/
    └── the_intercept.sav
```

7. Eject the MicroSD card safely, insert it back into your device, and power on.

## Playing Stories on eenk

### The Library Browser

When you power on the device, the **Library** displays all available stories found on your SD card:

- Each entry displays the story's title, author, file size, and thumbnail preview.
- Stories that are currently loaded or have existing save states display a badge indicator.
- Use **UP / DOWN** to navigate and **CONFIRM** or a short press on **POWER** to launch a story.
- To delete the selected story or book, hold the **CONFIRM / OPEN** button for 2 seconds. A dialog asks for confirmation: **Confirm** deletes the file from the SD card, together with its save and cached data (the `.media` sidecar of a story, the page cache of a book); **Cancel** returns to the library unchanged. Folders and fonts are never removed, nor a save or cache another entry still uses. Holding **POWER** still puts the device to sleep, and touch screens have no long press: delete from a computer there.

### Loading & Memory Architecture

The loading process differs depending on your hardware model:

- **Xteink X4 / X3 (ESP32-C3)**:
  Because the ESP32-C3 has less internal RAM than an original [Commodore Amiga 500](https://en.wikipedia.org/wiki/Amiga_500), eenk uses the unused **3.375 MB `spiffs` partition** in the CrossPoint-compatible layout as a raw flash cache for Ink stories (with automatic fallback to legacy `ink_cache` partitions). When you select a new story, eenk streams it from the SD card into flash and runs it via zero-copy memory-mapped flash. Resuming the same story is fast because it is already cached; switching stories rewrites the cache.
- **Xteink X4 Pro / X4 Classic (ESP32-S3)**:
  With 8MB of additional PSRAM, the X4 Pro and X4 Classic load stories directly into memory every time, without needing a flash cache.

  > Note: All supported devices (X3, X4, X4 Classic, and X4 Pro) use the same CrossPoint-compatible symmetric A/B partition table (`6.25 MB app0 / 6.25 MB app1 / 3.375 MB spiffs`), so you can switch between eenk and CrossPoint via SD card without repartitioning.

### Reading, Scrolling & Making Choices

- **Reading**: Story text is automatically formatted, hyphenated, and paginated for the e-ink screen.
- **Scrolling**: Use **UP / DOWN** or touch swipe to scroll through previous story paragraphs.
- **Choices**: At the end of each turn's text output, a separator line and downward indicator (`▼`) indicate that choices are available:
  - Scroll down (via **DOWN / RIGHT**, **SWIPE UP**, or **POWER** button click) to reveal all available choices.
  - Cycle through options with **UP / DOWN** (or tap directly on touch screens).
  - Selected choices display focused highlighting.
  - Press **CONFIRM** or short press **POWER** to make your choice and advance the story.

### Automatic Save States & Resuming

eenk automatically saves your full story state whenever you exit or put the device to sleep:

- Save files are stored on the SD card in `/.eenk_saves/<story_name>.sav`.
- The save file captures the complete Ink virtual machine state (variables, callstack, visited knots, and full reading history).
- When you launch a previously played story from the library, eenk will automatically resume right where you left off.

### Exiting or Restarting a Story

- **Exit during play**: Press **BACK / QUIT** at any time. A confirmation dialog will appear: choose **Confirm** to save and return to the library, or **Cancel** to continue reading.
- **End of Story**: When you reach the end of a story, eenk presents two options:
  - **Exit Story**: Save and return to the library.
  - **Restart Story**: Clear the save file and begin again from the beginning.

## System Settings

Access the **Settings View** by pressing **BACK** or **MENU** from the Library screen.

This UI screen is still a work in progress and likely to be adjusted in the near future.

<!-- | Setting | Options | Description |
|---|---|---|
| **Story Font** | Default / SD Fonts | Select your preferred font family for story text. |
| **Choice Font** | Small, Medium, Large | Adjust the font size used for choice buttons. |
| **Margin** | 8px (Tight), 16px (Normal), 24px (Wide), 32px (Extra Wide) | Adjust horizontal reading margins. |
| **Full Refresh** | Every 5, 10, 15, 20 updates, or Off | Periodically trigger a full e-ink waveform refresh to eliminate ghosting. |
| **Sleep & Save** | 1 min, 2 min, 5 min, Never | Set inactivity timeout before auto-saving and deep sleeping. |
| **Override Story Font** | On / Off | If enabled, your device font setting will override any `@font` hint defined by the story. |
| **SD Firmware Update** | Flash `.bin` | Flash an eenk or CrossPoint firmware `.bin` from the MicroSD card. |
| **Format SD** | Erase SD Card | Formats the MicroSD card to FAT32 filesystem. |
| **Firmware** | Version String | Displays the currently installed eenk firmware version. | -->

## EPUB reading

eenk also includes a basic EPUB reader so you can take the occasional break between your adventures and read some traditional books.

EPUB files can be uploaded via the Device Manager or copied directly to the `/books` folder on your MicroSD card. Books will appear in your Library alongside your interactive fiction stories.

> **Important Note on Large EPUB Files (> 2 MB):**
> Due to USB serial bandwidth limitations and hardware transfer timing constraints, transferring EPUB files larger than 2 MB over USB serial may be very slow or fail with transfer errors.
> For books larger than 2 MB (especially EPUBs containing illustrations or complex layouts), **copying files directly to the `/books` folder on your MicroSD card via an SD card reader is strongly recommended**.

A bookmark is stored in `.eenk_saves/` for each book you open. The `.eenk_cache` folder contains processed content such as images for faster loading between readings. This cache is cleaned up when you delete the book from the device manager.

## Font Management

eenk features a versatile typography engine adapted from the [Papyrix](https://github.com/bigbag/papyrix-reader) firmware.

### Built-in Fonts

The firmware includes embedded bitmap fonts ready to use out of the box:
- `sans` / `sans-medium`: Clean 16pt sans-serif font (Open Sans).
- `sans-small`: Compact 14pt sans-serif font.
- `serif` / `serif-medium`: Elegant 16pt serif font (Literata).
- `serif-large`: Larger serif font for comfortable reading.

### Custom Fonts

Custom fonts can be bundled with stories, but you can also manually add global fonts by placing `.epdfont` files created with the eenky IDE into the `/fonts/` directory on your SD card.

#### Font Family Naming

To support bold and italic formatting, provide matching style suffixes:

  - `myfont.epdfont` (Regular)
  - `myfont-bold.epdfont` (Bold)
  - `myfont-italic.epdfont` (Italic)
  - `myfont-bolditalic.epdfont` (Bold Italic)

> **Note:** If your custom font does not include separate bold or italic files, eenk automatically generates synthetic bold and oblique styles on the fly. These fallbacks are not as good as a dedicated font variant.

#### Creating global custom fonts

You can convert standard TrueType (`.ttf`) or OpenType (`.otf`) fonts to `.epdfont` format using the [eenky IDE](../eenky/).

1. Create a new (empty) ink project file.
2. Use the metadata header to attach your `.ttf` font to the story.
3. Build the story to trigger the coversion tools
4. Rename the resulting `.eenk` file to `.zip` and unpack it.
5. Retreive the `.epdfont` file(s).
6. Place them in the `fonts/` directory on your MicroSD card.
7. Reboot your device and select the font from the settings menu.

#### Creating custom fonts per story

You can also embed fonts in individual stories. See [Fonts](../stories/fonts) for more information on how to do this.

## Recovery & Troubleshooting

If you ever encounter an issue or a corrupted firmware flash, eenk provides built-in recovery mechanisms:

### Hardware Recovery Modes

- **Xteink X3 / X4 Recovery**:
  Power on the device while holding the **UP** button. This launches the in-app SD Firmware Updater in recovery mode before loading any story. (Long-press **Power** to sleep and exit recovery without flashing.)
- **Xteink X4 Pro / X4 Classic Recovery**:
  Power on the device while holding the left side button (**LEFT** on X4 Pro / **UP** on X4 Classic, GPIO0) to launch the in-app SD Firmware Updater in recovery mode.
- **USB Bootloader Reflash**:
  If the device does not turn on normally, hold the **UP/BOOT** button while plugging in the USB cable to enter ESP32 ROM bootloader mode, then reflash using the [Web Flasher](../flasher/).

### Frequently Asked Questions

TODO !

<!-- 
<details>
<summary><strong>My SD card is not recognized or stories don't appear.</strong></summary>
<p>Ensure your MicroSD card is formatted as <strong>FAT32</strong> (or exFAT on supported builds) and that story files have the <code>.bin</code> extension inside the <code>/eenk/</code> directory.</p>
</details>

<details>
<summary><strong>Why does loading a story take a few seconds on the X4?</strong></summary>
<p>The X4 copies the story from SD card to internal flash cache on the first launch so it can execute smoothly without stuttering. Resuming the same story afterwards is instantaneous.</p>
</details>

<details>
<summary><strong>How do I clean up e-ink ghosting?</strong></summary>
<p>Open Settings and adjust <strong>Full Refresh</strong> to <code>Every 5 updates</code> or <code>Every 10 updates</code>. This periodically triggers a complete screen refresh to clear residual ghost images.</p>
</details> -->

</div>
