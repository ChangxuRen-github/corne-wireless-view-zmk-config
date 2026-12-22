# nice_view_cat

Screens for the two nice!view displays of this Corne. It replaces ZMK's `nice_view` shield in
`build.yaml` and is built for ZMK v0.3 (it uses the drawing calls of LVGL 8).

## Putting it into the repository

1. Add `zephyr/module.yml` and the folder `boards` at the top of the repository.
2. In `build.yaml` write `nice_view_cat` in place of `nice_view` for both halves:
   `shield: corne_left nice_view_adapter nice_view_cat` and
   `shield: corne_right nice_view_adapter nice_view_cat`.
3. In `config/corne.keymap` put `&nvc_art` on the two keys of the table below.

Keep this order: each step then builds. Once the keymap holds `&nvc_art`, both halves must use
`nice_view_cat`; a half that still uses `nice_view` stops with "undefined node label 'nvc_art'".
The firmware files are then called `corne_left nice_view_adapter nice_view_cat-nice_nano_v2-zmk.uf2`
and `corne_right nice_view_adapter nice_view_cat-nice_nano_v2-zmk.uf2`.

To go back, undo the steps in reverse order: first take `&nvc_art` out of the keymap, then write
`nice_view` in `build.yaml` again. The folders can stay. Before deleting them, remove any
`CONFIG_NICE_VIEW_CAT_` line from `config/corne.conf`.

## What the screens show

**Left half**

- Top strip: battery and connection sign, as on the stock screen.
- A room at night ("night shift"). The window shows the sky for the hour of the keyboard's own
  clock (dawn at 6, day from 7, dusk at 18, night from 19) and the wall clock shows that hour.
- The hanging sign shows the typing speed in words per minute.
- A cat at a keyboard. Every key press makes the cat press a key, at most ten a second; it rests
  a second and a half after the last key. From a speed of 80 on it uses its excited pictures
  (the cats that have them) and goes back to the normal ones when the speed falls below 60.
  There are several cats to step through; each one sits in its room, so a cat can bring another
  drawing of the window, the clock and the layer box.
- The number of the selected computer (1 to 5) and, at the bottom, the name of the layer. The
  name is drawn on one line. About eight letters of average width fit (`Function`, `Lower 2`).
  A longer name is cut off without a sign (`Adjustment` shows as `Adjustme`); of two words that
  do not fit together only the first is shown (`Media Keys` shows as `Media`).

**Right half**

- Top strip: battery and the sign for the link to the left half.
- One still picture, out of several to step through.

## Keys

All on the System layer (press Raise and Lower at the same moment and keep both held):

| Key | What it does | How it is set up |
|---|---|---|
| P | clock one hour forward | key position 10, read by the screen code; `&none` in the keymap |
| top-right corner | clock one hour back | key position 11, read by the screen code; `&none` in the keymap |
| Left Shift | next cat on the left screen | `&nvc_art` in the keymap |
| Right Shift | next picture on the right screen | `&nvc_art` in the keymap |

`&nvc_art` shows the next picture on the screen of the half on which the key is. Each half stores
its choice 5 seconds after the last press and then keeps it when it is switched off (the
"settings reset" firmware clears it).

The clock has no battery of its own: after the left half restarts it shows 12:00. Setting it
puts it at half past the chosen hour, so the hour shown is never more than half an hour off.

## Options

They go into `config/corne.conf`. All are optional.

| Option | Default | Meaning |
|---|---|---|
| `CONFIG_NICE_VIEW_CAT_LIGHT_STRIP` | `n` | `n`: light battery and sign on a dark strip; `y`: dark on light |
| `CONFIG_NICE_VIEW_CAT_MIN_SWAP_MS` | `100` | shortest time between two cat pictures, 50 to 1000; a larger value saves battery |
| `CONFIG_NICE_VIEW_CAT_HYPER_WPM` | `80` | speed from which the cat uses its excited pictures (back to normal below three quarters of it) |
| `CONFIG_NICE_VIEW_CAT_CLOCK_START_HOUR` | `12` | hour shown after a restart |
| `CONFIG_NICE_VIEW_CAT_CLOCK_LAYER` | `3` | layer on which the two clock keys work |
| `CONFIG_NICE_VIEW_CAT_CLOCK_HOUR_UP_POSITION` | `10` | key position for one hour forward |
| `CONFIG_NICE_VIEW_CAT_CLOCK_HOUR_DOWN_POSITION` | `11` | key position for one hour back |

## Files

- `widgets/status.c`: the left screen. `widgets/peripheral_status.c`: the right screen.
- `widgets/art_store.c`: remembers which picture each half shows.
- `widgets/behavior_art.c`: the key action `&nvc_art`. Its devicetree node is in
  `nice_view_cat.overlay`, its binding in `dts/bindings/behaviors/` inside this folder.
- `widgets/cat_art.c`, `cat_art.h`, `moon_art.c`, `moon_art.h`: the pictures, generated from the
  PNG files in `art-src/` at the top of the repository (`sh art-src/make.sh`, see the README
  there). Do not edit them by hand.
- `widgets/art_store.h`: the declarations for `art_store.c`.
- The other files started as copies of ZMK's `nice_view` shield with the names changed and were
  adapted for these screens: the options (`Kconfig.defconfig`), the key action and the picture
  files (`CMakeLists.txt`), the colours of the top strip (`widgets/util.*`, `widgets/bolt.c`),
  two display settings (`nice_view_cat.conf`) and no screen background
  (`custom_status_screen.c`).

Derived from ZMK's `nice_view` shield (MIT licence, see `LICENSE`).
