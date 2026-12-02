#!/usr/bin/env python3
"""Generate LVGL CJK fonts for the gamepad UI.

The generated sources are committed, so firmware builds do not need Node,
network access, or the source OTF. Regenerate after changing UI text.
"""
import hashlib
import subprocess
import sys
from pathlib import Path
from urllib.request import urlopen

ROOT = Path(__file__).resolve().parent.parent
FONT_REVISION = "f8d157532fbfaeda587e826d4cd5b21a49186f7c"
FONT_URL = (
    "https://raw.githubusercontent.com/notofonts/noto-cjk/" + FONT_REVISION
    + "/Sans/OTF/SimplifiedChinese/NotoSansCJKsc-Regular.otf"
)
FONT_SHA256 = "2c76254f6fc379fddfce0a7e84fb5385bb135d3e399294f6eeb6680d0365b74b"
FONT = ROOT / "build/NotoSansCJKsc-Regular.otf"
OUT = ROOT / "assets/fonts"
SIZES = (16, 20, 24)

sys.path.insert(0, str(ROOT / "tools"))
import check_glyphs  # noqa: E402


def ensure_font() -> None:
    if FONT.is_file() and hashlib.sha256(FONT.read_bytes()).hexdigest() == FONT_SHA256:
        return
    FONT.parent.mkdir(parents=True, exist_ok=True)
    data = urlopen(FONT_URL, timeout=60).read()
    if hashlib.sha256(data).hexdigest() != FONT_SHA256:
        raise SystemExit("font SHA-256 mismatch; refusing to write")
    FONT.write_bytes(data)
    print(f"downloaded {FONT}")


def collect_codepoints() -> list[int]:
    points = set(range(0x20, 0x7F))
    for path in sorted((ROOT / "main").rglob("*")):
        if path.suffix not in {".c", ".h"}:
            continue
        text = path.read_text(encoding="utf-8")
        for literal in check_glyphs.scan_source(text):
            points.update(p for p in literal.codepoints if p >= 0x80)
    return sorted(points)


def main() -> int:
    ensure_font()
    points = collect_codepoints()
    symbols = "".join(chr(p) for p in points if p >= 0x80)
    OUT.mkdir(parents=True, exist_ok=True)
    for size in SIZES:
        target = OUT / f"gamepad_cjk_{size}.c"
        subprocess.run(
            [
                "npx", "--yes", "lv_font_conv@1.5.3",
                "--font", str(FONT),
                "--range", "0x20-0x7E",
                "--symbols", symbols,
                "--size", str(size),
                "--bpp", "4",
                "--format", "lvgl",
                "--no-compress",
                "--lv-font-name", f"gamepad_cjk_{size}",
                "--lv-include", "lvgl.h",
                "--output", str(target),
            ],
            check=True,
        )
        print(f"generated {target} ({len(points)} codepoints)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
