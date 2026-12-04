#!/usr/bin/env python3
"""Turns a folder of consecutive frames (-GPFrames=<folder>, Debug/GPMotionProbe) into a contact
sheet and a GIF, so motion can be looked at without playing. Copyright 2026-2027 Cinqic. All
rights reserved.

    python3 -I Tools/proof/frames_sheet.py <frames folder> [--every N] [--width W] [--crop x0,y0,x1,y1]

Writes <folder>/sheet.png (every Nth frame in a grid, numbered) and <folder>/motion.gif (every
frame, at the capture's rate). --crop looks at one part of the screen (the hands: the bottom
third). Needs Pillow (Ubuntu's python3-pil).
"""
import argparse
import glob
import os

from PIL import Image, ImageDraw


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("folder")
    parser.add_argument("--every", type=int, default=3, help="sheet: every Nth frame")
    parser.add_argument("--width", type=int, default=480, help="width of each frame on the sheet and in the GIF")
    parser.add_argument("--crop", default="", help="x0,y0,x1,y1 in the frames' pixels")
    parser.add_argument("--fps", type=float, default=30.0, help="GIF playback rate")
    args = parser.parse_args()

    files = sorted(glob.glob(os.path.join(args.folder, "frame_*.png")))
    if not files:
        raise SystemExit("no frame_*.png in " + args.folder)
    box = tuple(int(v) for v in args.crop.split(",")) if args.crop else None

    def load(path):
        image = Image.open(path).convert("RGB")
        if box:
            image = image.crop(box)
        height = round(image.height * args.width / image.width)
        return image.resize((args.width, height), Image.LANCZOS)

    frames = [load(path) for path in files]
    w, h = frames[0].size

    picked = list(range(0, len(frames), max(1, args.every)))
    columns = 6
    rows = (len(picked) + columns - 1) // columns
    sheet = Image.new("RGB", (columns * w, rows * h), (10, 10, 12))
    draw = ImageDraw.Draw(sheet)
    for slot, index in enumerate(picked):
        x, y = (slot % columns) * w, (slot // columns) * h
        sheet.paste(frames[index], (x, y))
        draw.rectangle((x, y, x + 34, y + 16), fill=(10, 10, 12))
        draw.text((x + 3, y + 2), "%03d" % index, fill=(243, 240, 234))
    sheet.save(os.path.join(args.folder, "sheet.png"))

    frames[0].save(os.path.join(args.folder, "motion.gif"), save_all=True, append_images=frames[1:],
                   duration=round(1000 / args.fps), loop=0, optimize=True)
    print("%d frames: sheet.png (%d of them), motion.gif" % (len(frames), len(picked)))


if __name__ == "__main__":
    main()
