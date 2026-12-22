#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Builds the Homebrew App Store images from brand/ files and app screenshots.

    uv run --with pillow docs/publishing/hbas/make_assets.py SHOTS_DIR

SHOTS_DIR is the output of tools/app_shots.py (PC build, test data). Brand pixel art is
only placed on a canvas and scaled by whole numbers with nearest neighbour; brand files
themselves are not changed. Sizes follow existing packages in
fortheusers/switch-hbas-repo: icon 256x150, banner 848x208, screenshots 1280x720.
"""
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
TOK = json.load(open(os.path.join(ROOT, "brand", "tokens.json"), encoding="utf-8"))


def colour(name):
    v = TOK["color"][name]
    v = v["value"] if isinstance(v, dict) else v
    return tuple(int(v[i : i + 2], 16) for i in (1, 3, 5))


def font(weight, size):
    return ImageFont.truetype(os.path.join(ROOT, "brand", "fonts", f"SofiaSans-{weight}.ttf"), size)


def mascot(name, scale):
    m = Image.open(os.path.join(ROOT, "brand", "mascot", "png", name + ".png")).convert("RGBA")
    return m.resize((m.width * scale, m.height * scale), Image.NEAREST)


def icon():
    im = Image.new("RGB", (256, 150), colour("night"))
    m = mascot("idle", 2)
    im.paste(m, (4, 150 - m.height), m)
    d = ImageDraw.Draw(im)
    d.text((134, 38), "Faina", font=font("ExtraBold", 40), fill=colour("cream"))
    d.text((136, 88), "Sniff. Learn.\nDefend.", font=font("SemiBold", 18), fill=colour("amber"), spacing=2)
    return im


def banner():
    scene = Image.open(os.path.join(ROOT, "brand", "scenes", "rooftops-wide.png")).convert("RGB")
    im = scene.crop((scene.width - 848, scene.height - 208, scene.width, scene.height))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, 430, 208), fill=colour("night"))
    d.text((32, 40), "Faina", font=font("ExtraBold", 72), fill=colour("cream"))
    d.text((34, 130), "Sniff. Learn. Defend.", font=font("SemiBold", 30), fill=colour("amber"))
    return im


def main(shots):
    out = HERE
    icon().save(os.path.join(out, "icon.png"))
    banner().save(os.path.join(out, "screen.png"))
    for i, name in enumerate(["05-scan-done", "06-host", "07-lesson", "16-diagnostics"]):
        Image.open(os.path.join(shots, "en-US", name + ".png")).convert("RGB").save(os.path.join(out, f"screen-{i}.png"))


if __name__ == "__main__":
    main(sys.argv[1])
