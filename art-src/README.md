# Picture sources of the two screens

The pictures of the shield `nice_view_cat` are drawn as PNG files, pure black and pure white, one PNG pixel for one
screen pixel. `make.sh` turns them into the four generated files `cat_art.c`, `cat_art.h`, `moon_art.c` and
`moon_art.h` in `boards/shields/nice_view_cat/widgets/`.

To change a picture: edit the PNG file, run `sh art-src/make.sh` (Python 3 with Pillow), and commit the PNG file
together with the four generated files. A picture must stay pure black and white, without transparent pixels.

## Left screen

- `room/`: the room. `scene_base.png` (68 x 140; its rows 0 to 47 and 116 to 139 are used, the 68 rows between them
  come from the cat's `mid.png`), the skies of the window (`sky_night`, `sky_day`, `sky_dusk`; `sky_dawn` is optional,
  without it dawn is the dusk picture mirrored), the twelve dials of the wall clock in one file
  (`clock.png`, one under the other, 12 o'clock on top) and `fields.json`, the places
  where the firmware draws (`sky`, `clock`, `wpm`, `layer`; other entries are not read).
- `room-metal/`: another room, the same files drawn differently. A cat sits in `room/` unless its line in
  `make.sh` names another room after an `@`.
- `cats/1-big-face/`: Big face
- `cats/2-big-face-metal/`: Big face, metallic (in `room-metal/`)
- `cats/3-b4-original/`: The original cat
- `cats/4-b4-original-metal/`: The original cat, metallic (in `room-metal/`)
- `cats/5-wildcard/`: Lying behind the keyboard
- `cats/6-wildcard-metal/`: Lying behind the keyboard, metallic (in `room-metal/`)
- `cats/7-laptop-front/`: Behind the laptop
- `cats/8-laptop-front-metal/`: Behind the laptop, metallic (in `room-metal/`)

Each cat folder holds the middle part of the room with the resting cat (`mid.png`, 68 x 68), the cat pictures
(`cat_idle`, `cat_left`, `cat_right` and, for some cats, `cat_hyper_a` and `cat_hyper_b`) and `fields.json` with the
rectangle that the cat pictures fill and the white field for the computer number.

## Right screen

One PNG file of 68 x 140 for each picture; the 20 rows above it belong to the battery and the link sign.

- `right/1-m2.png`: Moon with seas, white rabbit
- `right/2-m2m.png`: Moon, metallic
- `right/3-p1.png`: Child and dog under the cloud
- `right/4-p1m.png`: Child and dog, metallic
- `right/5-p2.png`: Kitten with the cartoon fish
- `right/6-p2m.png`: Kitten, cartoon fish, metallic
- `right/7-p3.png`: Child on the rock
- `right/8-p3m.png`: Child on the rock, metallic
- `right/9-p2c.png`: Kitten with the surprised fish
- `right/10-p2cm.png`: Kitten, surprised fish, metallic

## Adding and removing

To add or remove a cat or a picture, add or remove its line in `make.sh`. The order of the lines is the order in which
the key steps through them.

To add a room, copy `room/` under a new name, redraw its PNG files and leave its `fields.json` as it is (all rooms use
the same places), then write `@` and the new folder name after a cat folder in `make.sh`. The folder named after
`--b4` is the room of every cat without an `@`; it must stay.

`nv_gen_art4.py` and `make.sh` are under the MIT licence, like the screen code.
