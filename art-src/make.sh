#!/bin/sh
# SPDX-License-Identifier: MIT
# Writes the eleven generated files of the screen code from the files in this folder:
# cat_art.c, cat_art.h, moon_art.c, moon_art.h (the two screens), then
# nvc_art.c, nvc_art.h, nvc_left_art.c, nvc_left_art.h (the menu and the timer, from the folder menu/), then
# nvc_letters_data.c, nvc_letters_themes.h, nvc_letters_themes.cmake (the font of the left screen and its
# themes, from letters/letters.json; the pictures in letters/sheets/ are made again too).
# Needs Python 3 with Pillow (pip install pillow).
set -e
CDPATH= cd -- "$(dirname -- "$0")"
python3 nv_gen_art4.py --b4 room \
    --cute cats/1-big-face \
    --cute cats/2-big-face-metal@room-metal \
    --cute cats/3-b4-original \
    --cute cats/4-b4-original-metal@room-metal \
    --cute cats/5-wildcard \
    --cute cats/6-wildcard-metal@room-metal \
    --cute cats/7-laptop-front \
    --cute cats/8-laptop-front-metal@room-metal \
    --right right/1-m2.png \
    --right right/2-m2m.png \
    --right right/3-p1.png \
    --right right/4-p1m.png \
    --right right/5-p2.png \
    --right right/6-p2m.png \
    --right right/7-p3.png \
    --right right/8-p3m.png \
    --right right/9-p2c.png \
    --right right/10-p2cm.png \
    --out ../boards/shields/nice_view_cat/widgets
python3 nv_gen_menu.py --menu menu --out ../boards/shields/nice_view_cat/widgets
python3 nv_gen_letters.py --letters letters --out ../boards/shields/nice_view_cat/widgets
