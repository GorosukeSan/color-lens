"""Draws assets/icon.svg into assets/icon.ico. Needs Pillow; run it after a change of the SVG.

Understands what the icon uses: circles with a fill, optionally clipped by another circle.
"""
import pathlib
import re
import xml.etree.ElementTree as ElementTree

from PIL import Image, ImageChops, ImageDraw

ASSETS = pathlib.Path(__file__).resolve().parent.parent / "assets"
SVG = "{http://www.w3.org/2000/svg}"
SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]
OVERSAMPLING = 8


def disc(circle, scale, size):
    mask = Image.new("L", (size, size), 0)
    x, y, r = (float(circle.get(name)) * scale for name in ("cx", "cy", "r"))
    ImageDraw.Draw(mask).ellipse((x - r, y - r, x + r, y + r), fill=255)
    return mask


def draw(root, size):
    large = size * OVERSAMPLING
    scale = large / float(root.get("viewBox").split()[2])
    clips = {clip.get("id"): disc(clip.find(SVG + "circle"), scale, large) for clip in root.iter(SVG + "clipPath")}
    picture = Image.new("RGBA", (large, large), (0, 0, 0, 0))
    for circle in root.findall(SVG + "circle"):
        mask = disc(circle, scale, large)
        clip = re.fullmatch(r"url\(#(.+)\)", circle.get("clip-path", ""))
        if clip:
            mask = ImageChops.multiply(mask, clips[clip.group(1)])
        picture.paste(circle.get("fill"), mask=mask)
    return picture.resize((size, size), Image.Resampling.BOX)


def main():
    root = ElementTree.parse(ASSETS / "icon.svg").getroot()
    pictures = [draw(root, size) for size in SIZES]
    pictures[-1].save(ASSETS / "icon.ico", sizes=[(size, size) for size in SIZES], append_images=pictures[:-1])


if __name__ == "__main__":
    main()
