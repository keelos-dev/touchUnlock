"""Makes windows/app/app.ico from the Mac app's icon (mac/Resources/AppIcon.icns),
so both apps look the same. Run again after the Mac icon changes:

    python tools/mkico.py

Needs Pillow. macOS icons leave a transparent margin around the rounded square;
Windows icons fill their box, so the margin is cropped first.
"""
import io
import struct
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
ICNS = ROOT / "mac" / "Resources" / "AppIcon.icns"
ICO = ROOT / "windows" / "app" / "app.ico"
SIZES = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]


def largest_png(icns: bytes) -> Image.Image:
    best = None
    offset = 8  # after "icns" and the total length
    while offset + 8 <= len(icns):
        length = struct.unpack(">I", icns[offset + 4 : offset + 8])[0]
        data = icns[offset + 8 : offset + length]
        if data.startswith(b"\x89PNG"):
            image = Image.open(io.BytesIO(data))
            if best is None or image.width > best.width:
                best = image
        offset += length
    if best is None:
        raise SystemExit(f"no PNG in {ICNS}")
    return best.convert("RGBA")


def main() -> None:
    image = largest_png(ICNS.read_bytes())
    box = image.getchannel("A").getbbox()  # the rounded square without the margin
    image = image.crop(box)
    side = max(image.size)
    square = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    square.paste(image, ((side - image.width) // 2, (side - image.height) // 2))
    square.save(ICO, format="ICO", sizes=[(s, s) for s in SIZES])
    print(f"{ICO.relative_to(ROOT)}: {', '.join(map(str, SIZES))} px from {square.width} px")


if __name__ == "__main__":
    main()
