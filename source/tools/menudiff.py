"""The shipped form of the main menu's background: its difference from the menu movie's still.
usage: python menudiff.py PICTURE STILL OUT
  PICTURE  the owner's picture (any size; made 640 x 448 the way the game makes it, src/game/menuart.cpp)
  STILL    the movie's still as the game decodes it (S2_MENU_STILL_DUMP=<file> in a run that shows the main menu)
  OUT      textures/menu/main_menu_difference.png: (picture - still + 256) / 2 in each colour, 640 x 448"""
import sys
import numpy as np
from PIL import Image

W, H = 640, 448
pic = np.asarray(Image.open(sys.argv[1]).convert('RGB')).astype(np.int32)
h, w = pic.shape[:2]
art = np.zeros((H, W, 3), np.int32)
for y in range(H):   # each pixel the mean of the source pixels it covers, in whole numbers, as menuart.cpp
    y0 = y * h // H; y1 = max(y0 + 1, (y + 1) * h // H)
    for x in range(W):
        x0 = x * w // W; x1 = max(x0 + 1, (x + 1) * w // W)
        art[y, x] = pic[y0:y1, x0:x1].reshape(-1, 3).sum(axis=0) // ((y1 - y0) * (x1 - x0))
still = np.asarray(Image.open(sys.argv[2]).convert('RGB')).astype(np.int32)
assert still.shape == (H, W, 3), still.shape
diff = np.clip((art - still + 256) // 2, 0, 255).astype(np.uint8)
Image.fromarray(np.dstack([diff, np.full((H, W), 255, np.uint8)]), 'RGBA').save(sys.argv[3])
back = np.clip(still + diff.astype(np.int32) * 2 - 256, 0, 255)
print('largest error after the round trip:', int(np.abs(back - art).max()))