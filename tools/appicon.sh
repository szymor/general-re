#!/bin/sh
# Draws the program's icon from assets/icons/app/helmet.svg: PNG for the window, ICO for Windows,
# ICNS for macOS. Needs rsvg-convert (librsvg), ImageMagick 7 and Python 3.
set -e
cd "$(dirname "$0")/../assets/icons/app"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
for size in 16 24 32 48 64 128 256 512 1024; do rsvg-convert -w $size -h $size helmet.svg -o "$work/$size.png"; done
cp "$work/256.png" appicon.png
magick "$work/16.png" "$work/24.png" "$work/32.png" "$work/48.png" "$work/64.png" "$work/256.png" appicon.ico
python3 -I - "$work" <<'PYTHON'
import pathlib, struct, sys
# Kind of each entry and its size in pixels; the second of a pair is for high-density screens.
kinds = [("ic11", 32), ("ic12", 64), ("ic07", 128), ("ic13", 256), ("ic08", 256), ("ic14", 512), ("ic09", 512), ("ic10", 1024)]
entries = b""
for kind, size in kinds:
    data = pathlib.Path(sys.argv[1], f"{size}.png").read_bytes()
    entries += kind.encode() + struct.pack(">I", len(data) + 8) + data
pathlib.Path("appicon.icns").write_bytes(b"icns" + struct.pack(">I", len(entries) + 8) + entries)
PYTHON
