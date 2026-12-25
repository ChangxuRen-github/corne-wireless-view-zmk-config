# Picture sources of the two screens

The pictures of the shield `nice_view_cat` are drawn as PNG files, pure black and pure white, one PNG pixel for one
screen pixel. `make.sh` turns them into the four generated files `cat_art.c`, `cat_art.h`, `moon_art.c` and
`moon_art.h` in `boards/shields/nice_view_cat/widgets/`. The pictures of the menu and the timer have their own
folder, their own rules and four more generated files: see "The menu" below. The letters of the left screen's
words and numbers are not PNG files: they have their own folder and three more generated files: see "The font of
the left screen and its themes" below.

To change a picture: edit the PNG file, run `sh art-src/make.sh` (Python 3 with Pillow), and commit the PNG file
together with the generated files that changed. A picture of the two screens must stay pure black and white, without
transparent pixels.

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

## The menu

The menu and the timer have their own pictures, in `menu/`. `make.sh` runs `nv_gen_menu.py`, which turns them into
four more generated files: `nvc_art.c` and `nvc_art.h` (right screen), `nvc_left_art.c` and `nvc_left_art.h` (left
screen).

These PNG files are 8-bit grey and hold only three values: 0 is black, 255 is white, and 128 means see-through (the
screen keeps what is already there). Do not save them in colour or with transparent pixels.

- One file per picture. The candle: `holder`, `flame_a`, `flame_b`, `flame_small`, `wick`, `drip`, `smoke`. The
  kitten: `dome` (its light), `kitten`, `marks`, `eye_left`, `eye_shut`, `eye_up`, `zzz`. Time up: `awake`,
  `awake_shut`, `bubble`. The sky of the clock: `sun`, `half_sun`, `moon`. The signs of the top strip:
  `sign_hourglass`, `sign_pause`. Lists and choosers: `ear`, `chev_up`, `chev_down`, `check`, `arrow_l`, `arrow_r`.
  The box of the large number: `box`.
- `digits.png`: the large digits 0 to 9 side by side, each 13 x 21.
- `font.png`: the letters of the menu side by side, 8 rows tall.
- `dial.png`: the white dial of a running timer on the left screen at its twelve steps, one under the other, each
  14 x 14, pure black and white like the hour dials.
- `menu_art.json`: the list of these files. For each picture: its name, its size and its kind (`white`, `black`, or
  `two` for both colours). For the letters: the signs, where each one starts in `font.png` and how wide it is. Also
  the short names of the looks of the left screen (`look_names`) and the number of pictures of the right screen
  (`right_pictures`).

`box.png` is the one picture without see-through pixels. Only its white pixels are stored; the screen code paints its
place black first. Its entry in `menu_art.json` says so with `"ground": "black"`.

To change a picture of the menu: edit its PNG file, keep its size, run `sh art-src/make.sh`, and commit the PNG file
together with `nvc_art.c` (for the dial: `nvc_left_art.c`). A picture of another size, or a new picture, also needs
its entry in `menu_art.json` and a change in the screen code that draws it.

`nv_gen_menu.py` stops with a message when a PNG file holds another grey value, has another size than its entry
says, or when a look name does not fit (one or two lines, each at most 8 letters and 56 pixels wide).

The pictures in `menu/` were exported, pixel for pixel, from the simulator page on which the menu was designed.

## The font of the left screen and its themes

The words and numbers of the left screen are written in a font that you choose in the menu (FONT). Each choice is
called a theme. The themes have their own folder, `letters/`. `make.sh` runs `nv_gen_letters.py`, which turns
`letters/letters.json` into three more generated files: `nvc_letters_data.c` (left screen), `nvc_letters_themes.h`
(both screens) and `nvc_letters_themes.cmake` (the names of the themes, for the build).

These are the themes of the left screen's font. `letters.json` holds every letter as a small text picture (`#` is a
drawn pixel) and says which letters each theme uses in the box, on the hanging sign and for the number of the
computer. The pictures in `sheets/` show the same letters; they are made from `letters.json`. To change a letter,
edit its text picture and run `sh art-src/make.sh`. To take a theme out, remove its entry under `themes`, run
`make.sh`, and correct the names in `config/corne.conf`. Then raise the version of the menu by one
(`NVC_MENU_VERSION` and the word MENU V2 in `nvc_menu_def.h`) and flash both halves: both must carry the same list.
The theme called bold-night must stay. A cat that is added or removed also needs its look added to or removed from
`looks` and `rooms` in `letters/letters.json`; `make.sh` stops with a message when they do not agree.

Commit `letters.json` together with the generated files and the pictures in `sheets/` that changed.

`nv_gen_letters.py` stops with a message, and writes nothing, when `letters.json` cannot be used: for example when a
letter is wider than 10 pixels, when the name of a theme is longer than 15 letters, or when a name does not fit the
card of the menu (one or two lines, cut at the first hyphen, each at most 8 letters and 56 pixels wide).

## Adding and removing

To add or remove a cat or a picture, add or remove its line in `make.sh`. The order of the lines is the order in which
you step through them on the keyboard. Then change `menu/menu_art.json` too: `look_names` holds one short name per
cat, in the order of the `--cute` lines, and `right_pictures` is the number of `--right` lines. `make.sh` stops with a
message when they do not agree. The menu can step through at most 16 cats and 16 pictures. A cat that is added or
removed must also be added to or removed from `letters/letters.json`: see the part about the font above.

To add a room, copy `room/` under a new name, redraw its PNG files and leave its `fields.json` as it is (all rooms use
the same places), then write `@` and the new folder name after a cat folder in `make.sh`. The folder named after
`--b4` is the room of every cat without an `@`; it must stay.

`nv_gen_art4.py`, `nv_gen_menu.py`, `nv_gen_letters.py` and `make.sh` are under the MIT licence, like the screen code.
