"""Determinism levels of doc/nexttoonz_cli_ci.md, section 3.4.

  exact     same platform and Skia version: byte for byte
  tolerant  across platforms only within the golden tolerance
  pinned    depends on the machine's state (fonts, GLSL):
            compare only renders made the same day on the same machine
  unstable  not deterministic: report, never judge. No scene is, since
            the OpenGL fallback with several threads was fixed (known
            issue 26)

Until baselines carry a BASELINE.json (section 5.4) the level comes from the
scene name, with the same patterns as tests/golden/CMakeLists.txt.
"""

from __future__ import annotations

import re

PINNED = re.compile(r"^(fx_sweep_font_|fx_sweep_gpu_|fx_sweep_gpuin_)")
TOLERANT = re.compile(r"^vector_styles$")

LEVELS = ("exact", "tolerant", "pinned", "unstable")

# Scenes whose goldens are compared on Linux only (tests/golden/CMakeLists.txt).
GOLDEN_LINUX_ONLY = re.compile(r"^(fx_sweep_font_|fx_sweep_gpu_|vector_styles$)")
# Rendered everywhere, their pixels compared on Linux only (the same file).
GOLDEN_RENDERED_ONLY = re.compile(r"^fx_sweep_gpuin_")


def level(scene: str, rasterizer: str | None = None, threads: int = 1) -> str:
    if PINNED.match(scene):
        return "pinned"
    if TOLERANT.match(scene):
        return "tolerant"
    return "exact"
