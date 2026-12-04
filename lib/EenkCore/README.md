# EenkCore

Freestanding C++17 interactive fiction engine core shared between the `eenk`
firmware (`t0mg/eenk`) and the CrossPlay `eenk` app (`t0mg/crossplay`).

## Constraints

- **Freestanding:** no Arduino, no `GfxRenderer`, no `EpdFont`, no `SdFile` /
  `HalStorage`, no exceptions (`-fno-exceptions`), no RTTI (`-fno-rtti`).
- **Headers under `eenk/`:** consumers include `<eenk/EenkMeta.h>`,
  `<eenk/EenkSave.h>`, etc. to avoid header collisions across host firmwares.
- **No `word()` or `bit()` methods:** Arduino.h defines function-like macros
  with those names.
- **`inkcpp` isolated to `EenkStory.cpp`:** the public headers do not expose
  `inkcpp` headers, so pure-logic tests compile with or without `inkcpp`.
