#!/usr/bin/env python3
"""(0.10.15, the owner's: "the Mosin blued steel and wood textures: coloured like the others rather than a fixed colour")
Makes the owner's coloured finish pictures (assets/textures/originals/) into light-grey ones the part's colour tints,
like every other finish, and prints the colour that gives back the original look (core design.cpp `ownFinishColour`).
The grey keeps each pixel's brightness relative to the picture's average (mean MEAN); the colour is the original's
average divided by MEAN, so grey x colour is close to the original. Then run tools/embed_textures.py."""
import os
from PIL import Image, ImageStat
HERE = os.path.dirname(os.path.abspath(__file__))
TEX = os.path.join(HERE, '..', 'assets', 'textures')
MEAN = 0.75
for name in ['stained_wood', 'blued_steel']:
    im = Image.open(os.path.join(TEX, 'originals', name + '.jpg')).convert('RGB')
    avg = ImageStat.Stat(im).mean
    lum = im.convert('L')
    m = ImageStat.Stat(lum).mean[0]
    grey = lum.point(lambda v: max(0, min(255, round(v / m * MEAN * 255))))
    grey.convert('RGB').save(os.path.join(TEX, name + '.jpg'), quality=92)
    tint = [max(0, min(255, round(c / MEAN))) for c in avg]
    print(name, '#%02x%02x%02x' % tuple(tint))
