# EenkZCore

Freestanding C++17 Z-machine (v1–v5, v7–v8) interactive fiction engine core designed for `eenk` (ESP32-C3 / ESP32-S3 / SDL) and `eenk-dessen` (CrossPoint RV32IM sandbox).

## Features
- Pure C++17 (`-fno-exceptions -fno-rtti`, integer-only, zero platform dependencies, MIT licensed)
- Yielding step-based VM (`EenkZMachine`) supporting Z-machine versions 1–5, 7, and 8
- Blorb (`.zblorb`) ZCOD extractor and Treaty of Babel (`IFmd`) metadata parser (`EenkZBlorb`)
- Standard Quetzal 1.4 IFF save/restore and in-memory undo stack (`EenkZQuetzal`)
- Game-agnostic story dictionary decoder, prefix autocomplete, and prose-to-dictionary matcher (`EenkZLexicon`)
