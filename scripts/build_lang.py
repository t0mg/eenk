#!/usr/bin/env python3
"""
scripts/build_lang.py — PlatformIO pre-build UI language selection
=================================================================
Invoked automatically by PlatformIO before every compilation via:
    extra_scripts = pre:scripts/build_lang.py   (in [common], platformio.ini)

Selects which UI string table (src/i18n/lang_<code>.h) is compiled into the
firmware. The language is resolved in this order:

    1. EENK_LANG environment variable     e.g.  EENK_LANG=fr pio run -e x4c
    2. custom_lang option of the env      e.g.  custom_lang = fr  (platformio.ini)
    3. "en" (default)

Macros injected:
    EENK_LANG_<CODE>   — e.g. EENK_LANG_FR (selects the table in src/i18n/I18n.h)
    EENK_LANG_CODE     — string literal, e.g. "fr"

Unit test builds (pio test) ignore custom_lang and use English so golden
screenshots stay deterministic. An explicit EENK_LANG is still honoured, which
is handy to preview a translation (do not commit the resulting golden files):
    EENK_LANG=fr pio test -e native
"""

import glob
import os
import sys

Import("env")  # noqa: F821  (PlatformIO injects this into the SCons context)

DEFAULT_LANG = "en"


def _is_test_build() -> bool:
    return (
        any("test" in arg for arg in sys.argv)
        or bool(os.environ.get("PIO_UNIT_TESTING"))
        or "test" in [str(t) for t in env.get("BUILD_TARGETS", [])]  # noqa: F821
        or "test" in [str(t) for t in env.get("COMMAND_LINE_TARGETS", [])]  # noqa: F821
    )


def _available_languages(project_dir: str) -> list:
    pattern = os.path.join(project_dir, "src", "i18n", "lang_*.h")
    return sorted(os.path.basename(p)[len("lang_"):-len(".h")] for p in glob.glob(pattern))


project_dir = env.subst("$PROJECT_DIR")  # noqa: F821
available = _available_languages(project_dir)

requested = os.environ.get("EENK_LANG") or env.GetProjectOption("custom_lang", DEFAULT_LANG)  # noqa: F821
lang = (requested or DEFAULT_LANG).strip().lower()

if _is_test_build() and not os.environ.get("EENK_LANG") and lang != DEFAULT_LANG:
    print(f"*** eenk UI language: {lang} requested, using '{DEFAULT_LANG}' for unit tests ***")
    lang = DEFAULT_LANG

if lang not in available:
    sys.stderr.write(
        f"Error: unknown eenk UI language '{lang}'. "
        f"Available: {', '.join(available)} (see src/i18n/).\n"
    )
    env.Exit(1)  # noqa: F821

print(f"*** eenk UI language: {lang} ***")

defines = [
    ("EENK_LANG_" + lang.upper(), 1),
    ("EENK_LANG_CODE", f'\\"{lang}\\"'),
]
env.Append(CPPDEFINES=defines)  # noqa: F821
