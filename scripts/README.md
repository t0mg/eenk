# eenk Scripts

This directory contains various utility scripts used for development and firmware preparation.

## Build Scripts

### `build_version.py` / `build_lang.py`
PlatformIO pre-build scripts. `build_version.py` injects `EENK_VERSION_STR` from `git describe`; `build_lang.py` selects the UI language (`EENK_LANG` env var or `custom_lang` in `platformio.ini`, default `en`) and defines `EENK_LANG_<CODE>`.

## Font Conversion Scripts

### `fontconvert.py`
A python script used to convert TTF/OTF font files into the `.epdfont` binary format or C++ headers used by the eenk firmware.

### `h2epdfont.py`
Converts C++ header fonts (e.g., Adafruit GFX style headers) into the `.epdfont` binary format.

### `strip_heading_font.py`
Strips unused glyphs from an `EpdFont` C++ header file, keeping only standard ASCII characters in the range `0x20-0x7E`. This is especially useful for reducing the binary footprint of all-caps display/heading fonts where you don't need international character sets or lowercase characters.

**Usage:**
```sh
python scripts/strip_heading_font.py <font_name>
```

**Example:**
```sh
python scripts/strip_heading_font.py syne_bold_10
```
To keep extra glyphs (e.g. accented capitals for translated UI labels), pass `--keep MIN,MAX` ranges. The built-in `syne_bold_10` heading font is generated this way from `docs/assets/fonts/syne-latin.woff2` (converted to TTF) at weight 700:
```sh
python scripts/fontconvert.py syne_bold_10 10 syne.ttf --weight 700 > lib/EpdFont/src/builtinFonts/syne_bold_10.h
python scripts/strip_heading_font.py syne_bold_10 --keep 0xA0,0xFF --keep 0x152,0x153
```

*Note: The script reads the source file from `lib/EpdFont/src/builtinFonts/<font_name>.h`, and outputs the stripped version to `lib/EpdFont/src/builtinFonts/<font_name>_stripped.h`. You must manually rename the stripped file to replace the original if desired.*

