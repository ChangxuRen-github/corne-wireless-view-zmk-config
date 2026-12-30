# nice_view_cat

Screens for the two nice!view displays of this Corne, with a small menu, a timer and a choice of
fonts for the left screen. It replaces ZMK's `nice_view` shield in `build.yaml` and is built for
ZMK v0.3 (it uses the drawing calls of LVGL 8).

## Putting it into the repository

1. Add `zephyr/module.yml` and the folder `boards` at the top of the repository.
2. In `build.yaml` write `nice_view_cat` in place of `nice_view` for both halves:
   `shield: corne_left nice_view_adapter nice_view_cat` and
   `shield: corne_right nice_view_adapter nice_view_cat`.
3. In `config/corne.keymap` add the layer `Menu` and the `&nvc_menu` keys, and in
   `config/corne.conf` the two lines for the clock keys (see "Keys" and "What the keymap needs"
   below).

Keep this order: each step then builds. Once the keymap holds `&nvc_menu` (or `&nvc_art`), both
halves must use `nice_view_cat`; a half that still uses `nice_view` stops with "undefined node
label 'nvc_menu'". With a keymap that has no layer `Menu` and no `&nvc_menu` there is no menu and
no timer, and both screens are the screens without them.
The firmware files are then called `corne_left nice_view_adapter nice_view_cat-nice_nano_v2-zmk.uf2`
and `corne_right nice_view_adapter nice_view_cat-nice_nano_v2-zmk.uf2`. Both halves must carry
firmware built from the same version of this folder: the left half tells the right half what to
draw, and the right half ignores a message of another version of the menu. This is version 2 (the
entry ABOUT shows it). With two different versions the right screen keeps what it showed: its
picture, if no timer was on, and nothing new of the menu or of a timer; the left half still opens
its menu (the box says `MENU`, and the keys type nothing until it is closed). A timer that was on
when the left half got another version goes on showing on the right screen (the candle, or
`TIME UP`), and no key reaches it, at the latest until the right half is flashed too or switched
off and on. So break a timer off before you flash, and flash both halves.

To go back, undo the steps in reverse order: first take the layer `Menu` and every `&nvc_menu`
(and `&nvc_art`, if a key still has it) out of the keymap, then write `nice_view` in `build.yaml`
again. The folders can stay. Before deleting them, remove any `CONFIG_NICE_VIEW_CAT_` line from
`config/corne.conf`.

## What the screens show

**Left half**

- Top strip: battery and connection sign, as on the stock screen.
- A room at night ("night shift"). The window shows the sky for the hour of the keyboard's own
  clock (dawn at 6, day from 7, dusk at 18, night from 19) and the wall clock shows that hour.
  While a timer runs or is paused, the wall clock is a white dial: its hand shows how much of the
  time is gone.
- The hanging sign shows the typing speed in words per minute. With the `corne.conf` of this
  repository it is the speed of the last half second, with a new number every quarter second
  (five keys count as a word, so each key is worth 24), and half a second after the last key it
  is 0. By itself the module shows the speed of the last three seconds, with a new number every
  half second and 4 for a key (see the options below). While a timer is on the sign shows the
  time left instead: `10m` (minutes, rounded up), in the last minute `45s`, at the end `0s`.
- A cat at a keyboard. Every key press makes the cat press a key, at most ten a second; it rests
  a second and a half after the last key. From a speed of 100 on it uses its excited pictures
  (the cats that have them) and goes back to the normal ones when the speed falls below 75. On
  the sign, where a key is worth 24, that is from 120 on and back at 72 or less. (100 is set in
  the `corne.conf` of this repository; without that line it is 80, and back below 60.)
  There are several cats to step through; each one sits in its room, so a cat can bring another
  drawing of the window, the clock and the layer box. When a timer is up the cat types by itself
  for ten seconds. A key that the menu takes does not move the cat.
- The number of the selected computer (1 to 5) and, at the bottom, a box with the name of the
  layer, in capitals: the text after `label` of the highest layer that is on. In the keymap of
  this repository the layer at rest has the label `Mac`, so the box says `MAC`. A layer without
  a label shows as `LAYER` and its number.
  The box says `MENU` while the menu is open, `PAUSED` while a timer is paused and the menu is
  closed, and `TIME UP` when a timer is up.
- The word in the box, the hanging sign and the number of the computer are written in the font
  that you chose. Each font is called a theme; you pick one in the menu (FONT, see below). A theme
  has its own letters, drawn dot by dot for this screen, and says whether they stand dark on
  light or light on dark. No font of LVGL is used for them.
  The name in the box stands on one line. In small letters about eight letters of average width
  fit (`FUNCTION`, `LOWER 2`). A theme with heavy letters has room for about six (`SYSTEM`) and
  writes a longer name in its small letters. A name that is still too wide loses its two ends,
  without a sign (`ADJUSTMENT`). The letters are capitals, digits and, in some themes, a few
  signs; a sign that a theme does not have is left blank. Layer names are written in plain
  letters (ASCII).

**Right half**

- Top strip: battery and the sign for the link to the left half. An hourglass next to them while
  a timer runs, two bars while it is paused.
- One still picture, out of several to step through.
- While the menu is open: the menu. While a timer is on and the menu is closed: a candle that
  burns down, and the time left under it.

With the menu closed and no timer, the right screen shows its picture and nothing of the menu,
and the left screen its room, with its words and numbers in the letters of the theme.

## Keys

On the System layer (press Raise and Lower, the two outer thumb keys, at the same moment and keep
both held):

| Key | What it does | How it is set up |
|---|---|---|
| top-left key (Tab) | opens the menu, and closes it from anywhere; ends "Time up" | `&nvc_menu NVC_K_TAB` in the keymap, on the layers `System` and `Menu` |
| Ctrl key (left of A) | breaks a timer off; ends "Time up" | `&nvc_menu NVC_K_ESC` in the keymap, on the layers `System` and `Menu` |
| Right Shift | clock one hour forward | key position 35, read by the screen code; `&none` in the keymap; `CONFIG_NICE_VIEW_CAT_CLOCK_HOUR_UP_POSITION=35` in `corne.conf` |
| Left Shift | clock one hour back | key position 24, read by the screen code; `&none` in the keymap; `CONFIG_NICE_VIEW_CAT_CLOCK_HOUR_DOWN_POSITION=24` in `corne.conf` |

While the menu is open (the layer `Menu` is on):

| Key | What it does | How it is set up |
|---|---|---|
| M , . / | left, down, up, right | `&nvc_menu NVC_K_LEFT`, `NVC_K_DOWN`, `NVC_K_UP`, `NVC_K_RIGHT` on the layer `Menu` |
| right inner thumb key (Enter) | Enter: go in, choose, keep, start | `&nvc_menu NVC_K_ENTER` on the layer `Menu` |
| Ctrl key (left of A) | Esc: one step back; on the first list it closes the menu | `&nvc_menu NVC_K_ESC` on the layer `Menu` |
| every other key | nothing, and nothing is sent to the computer | `&none` on the layer `Menu` |

By itself the top-left key does nothing in the menu. The Ctrl key is Esc by itself; with Raise
and Lower held it breaks a timer off, in the menu too. The two clock keys do nothing while the
menu is open. Without the two lines in `corne.conf` the clock keys are P (position 10, forward)
and the top-right corner key (position 11, back).

The clock has no battery of its own: after the left half restarts it shows 12:00. Setting it
puts it at half past the chosen hour, so the hour shown is never more than half an hour off.

`&nvc_art` (the next picture on the screen of the half on which the key is) still exists for a
keymap that binds it. The keymap of this repository does not use it any more: the pictures are
chosen in the menu.

## The menu

The menu shows on the right screen. The first list has five entries. Up and down move the two
cat ears to an entry. Enter or right goes in. Esc goes one step back; on the first list it closes
the menu.

| Entry | What it does |
|---|---|
| PICTURES | LEFT SCREEN and RIGHT SCREEN. Left and right step through the cats of the left screen or the pictures of the right screen; the screen shows each one at once. Enter keeps the one shown (a mark shows for half a second). Esc brings back the one from before. |
| TIMER | Up or right: five minutes more; down or left: five minutes less (5 to 60; 10 after a restart). Enter starts the timer: a candle burns down. Two seconds later the menu closes by itself and the keys type again. A menu key in these two seconds brings up the timer's list instead. |
| CLOCK | The hour of the keyboard's own clock. Up: one hour forward; down: one hour back. |
| FONT | The font of the left screen: the word in the box, the hanging sign and the number of the computer. Each font is called a theme. Left and right step through the themes, round and round; the left screen shows each one right away, and a card on the right screen says FONT, the place (for example 4/4) and the name of the theme. Enter keeps the one shown (a mark shows for half a second). Esc brings back the one from before. While you choose, the box says `MENU`, because the menu is open; close the menu to see the word at rest. |
| ABOUT | The battery of both halves and the version of the menu (`MENU V2`). |

While a timer is on, the top-left key with Raise and Lower held opens a list for it:
PAUSE, +5 MIN, -5 MIN, CANCEL while it runs (never more than 60 minutes, never less than one),
GO ON, CANCEL while it is paused. The Ctrl key with Raise and Lower held breaks the timer off at
once, from anywhere: the candle goes out, and a second later the right screen shows its picture
again.

When the time is up the lights go on in the candle's room, both screens flash three times, the cat
types for ten seconds and the layer box says `TIME UP`. The top-left key or the Ctrl key, with
Raise and Lower held, ends it. It ends by itself after ten minutes.

Good to know:

- The menu closes by itself 30 seconds after the last menu key. Once a timer was started or GO ON
  was chosen, it closes 2 seconds after the last menu key instead, for as long as it stays open.
  It also closes when a timer is up, and a few seconds after the right half is switched off or
  out of reach.
- If the menu closes while you choose a theme (by itself, by the top-left key with Raise and
  Lower held, because a timer is up or because the right half is out of reach), the theme from
  before is back. With a timer on, the menu opens on the timer's list: press Esc, then go down
  to FONT.
- While the menu is open no key reaches the computer.
- The cat, the picture and the theme kept in the menu are stored 5 seconds after the choice and
  are still there after the keyboard was switched off (the "settings reset" firmware clears them;
  the theme is then the one of `config/corne.conf` again, see the options below). The
  timer, the minutes set and the hour of the clock are not stored: after a restart of the left
  half there is no timer, 10 minutes are set and the clock shows 12:00.
- The right half counts the seconds of a timer by itself. If the left half is switched off while
  a timer runs, the candle burns down and "Time up" ends after ten minutes; a paused candle waits
  until the left half is back.
- If the right half is switched off, a timer goes on on the left screen. The menu cannot be
  opened then and a timer cannot be broken off (the two outer thumb keys are one on each half);
  "Time up" then ends by itself after ten minutes.

## What the keymap needs

- A layer with `label = "Menu"`, as the last layer, so that it lies on top of all others. The
  screen code switches it on while the menu is open and off again; no key does. On it: the seven
  `&nvc_menu` keys of the tables above and `&none` on every other key. Never `&trans` there: such
  a key would type through the menu.
- On the layer with `label = "System"`: `&nvc_menu NVC_K_TAB` on the top-left key and
  `&nvc_menu NVC_K_ESC` on the Ctrl key, and `&none` on the two clock keys.
- The numbers after `&nvc_menu`. The keymap gives them names with seven `#define` lines at its
  top; they must be the numbers of `widgets/nvc_menu_def.h`:

  | Name | Number |
  |---|---|
  | `NVC_K_UP` | 0 |
  | `NVC_K_DOWN` | 1 |
  | `NVC_K_LEFT` | 2 |
  | `NVC_K_RIGHT` | 3 |
  | `NVC_K_ENTER` | 4 |
  | `NVC_K_ESC` | 5 |
  | `NVC_K_TAB` | 6 |

The screen code finds the two layers by these names, not by their numbers. If a layer gets
another name in the keymap, say so in `config/corne.conf` (see the options below). If no layer is
called `Menu`, the menu is off and `&nvc_menu` does nothing.

`nvc_scr` in `nice_view_cat.overlay` is not for a keymap: the left half uses it to send the
right half what to draw.

## Options

They go into `config/corne.conf`. All are optional.

| Option | Default | Meaning |
|---|---|---|
| `CONFIG_NICE_VIEW_CAT_LIGHT_STRIP` | `n` | `n`: light battery and sign on a dark strip; `y`: dark on light. The two timer signs and the place of the right-screen chooser are made for the dark strip; with the light strip switched on the signs cannot be seen (not supported in this version) |
| `CONFIG_NICE_VIEW_CAT_MIN_SWAP_MS` | `100` | shortest time between two cat pictures, 50 to 1000; a larger value saves battery |
| `CONFIG_NICE_VIEW_CAT_HYPER_WPM` | `80` | speed from which the cat uses its excited pictures (back to normal below three quarters of it; the `corne.conf` of this repository sets 100) |
| `CONFIG_NICE_VIEW_CAT_WPM_WINDOW_MS` | `3000` | the typing speed is that of the last so many milliseconds, 500 to 10000. A longer time gives a calmer number that follows later; one key is worth 12000 divided by this time (the `corne.conf` of this repository sets 500) |
| `CONFIG_NICE_VIEW_CAT_WPM_STEP_MS` | `500` | milliseconds between two numbers of the typing speed, 100 to 1000. The time above must be two or more whole steps, else the build stops and says so (the `corne.conf` of this repository sets 250) |
| `CONFIG_NICE_VIEW_CAT_CLOCK_START_HOUR` | `12` | hour shown after a restart |
| `CONFIG_NICE_VIEW_CAT_CLOCK_LAYER` | `3` | layer on which the two clock keys work; counts only if no layer is called System (`CONFIG_NICE_VIEW_CAT_SYSTEM_LAYER_NAME`) |
| `CONFIG_NICE_VIEW_CAT_CLOCK_HOUR_UP_POSITION` | `10` | key position for one hour forward (the `corne.conf` of this repository sets 35, Right Shift) |
| `CONFIG_NICE_VIEW_CAT_CLOCK_HOUR_DOWN_POSITION` | `11` | key position for one hour back (the `corne.conf` of this repository sets 24, Left Shift) |
| `CONFIG_NICE_VIEW_CAT_MENU_SLIDE` | `y` | `y`: the pictures of the right screen slide when you step through them in the menu; `n`: they change in one step (for a screen on which the slide smears) |
| `CONFIG_NICE_VIEW_CAT_SYSTEM_LAYER_NAME` | `"System"` | name (`label`) of the keymap layer on which the clock keys and the menu key work |
| `CONFIG_NICE_VIEW_CAT_MENU_LAYER_NAME` | `"Menu"` | name (`label`) of the keymap layer that is on while the menu is open; if no layer has this name there is no menu |
| `CONFIG_NICE_VIEW_CAT_FONT` | `"bold-night"` | name of the theme that the left screen shows until another one is kept in the menu (FONT). Once a theme is kept in the menu, the menu's choice counts and this line is no longer looked at. The names of the themes stand in the comment above this line in `config/corne.conf`. Write the name between the quotation marks, exactly as it stands there. If the name is not a theme, the build of both halves stops with a sentence that lists the right names |

## Files

Today's screens:

- `widgets/status.c`: the left screen. `widgets/peripheral_status.c`: the right screen.
- `widgets/art_store.c`: remembers which picture each half shows.
  `widgets/art_store.h`: the declarations for `art_store.c`.
- `widgets/behavior_art.c`: the key action `&nvc_art`.
- `widgets/nvc_wpm_core.c`, `nvc_wpm_core.h`: the typing speed: the keys of the time that is set,
  counted in slices of one step. Plain C without ZMK. Left half.
- `widgets/nvc_wpm.c`, `nvc_wpm.h`: hand that counter every key that is released and tell the left
  screen when the number changes. ZMK's own counter (`CONFIG_ZMK_WPM`) is not used: it starts its
  count anew every five seconds. Left half.
- `widgets/cat_art.c`, `cat_art.h`, `moon_art.c`, `moon_art.h`: the pictures, generated from the
  PNG files in `art-src/` at the top of the repository (`sh art-src/make.sh`, see the README
  there). Do not edit them by hand.

The menu and the timer, both halves:

- `widgets/nvc_menu_def.h`: the definition of the menu: its lists, its words, its times and its
  limits, and the version. One file for both halves.
- `widgets/nvc_msg.h`: the message from the left half to the right half. Every message holds the
  whole state, so a lost one is healed by the next. It is sent at every change, every 10 seconds
  while the menu is open or a timer is on, and once a minute otherwise.
- `widgets/nvc_geo.h`: where each thing is drawn on the right screen.
- `widgets/nvc_core.h`, `nvc_left.h`: what the files of the left half offer each other.
  `widgets/nvc_right.h`, `nvc_render.h`, `nvc_right_glue.h`: the same for the right half.

The menu and the timer, left half (it decides everything):

- `widgets/nvc_menu_core.c`: the menu itself: what each key does on each screen, the timer, and
  what happens by itself after a time. Plain C without ZMK.
- `widgets/nvc_left_pres.c`: what the left screen shows of a timer (sign, dial, layer box, flash).
- `widgets/nvc_left.c`: joins the menu to the keyboard: the keys, the layer `Menu`, the alarm for
  the next moment at which something happens, the message to the right half.
- `widgets/nvc_left_screen.c`: draws the timer's parts of the left screen (sign, dial, layer box,
  the flash at the end), lets the cat type when the time is up, and shows the cat or the theme of
  a chooser.
- `widgets/behavior_menu.c`: the key action `&nvc_menu`. It always runs on the left half, also for
  a key of the right half.
- `widgets/nvc_link.c`: tells the menu when the right half connects and when it goes away.
- `widgets/nvc_left_art.c`, `nvc_left_art.h`: the twelve dials of the timer. Generated.

The menu and the timer, right half (it draws what the left half says):

- `widgets/behavior_scr.c`: the action `nvc_scr`, through which the message arrives.
- `widgets/nvc_right_state.c`: what the right half knows: the last message, its own count of the
  timer's seconds, and from both what to show.
- `widgets/nvc_right_render.c`, `nvc_right_render_list.c`, `nvc_right_render_timer.c`: draw the
  whole screen as one picture: the top strip, the picture and its chooser; the lists and cards;
  the candle and the clock. Plain C without ZMK and without LVGL.
- `widgets/nvc_right_glue.c`: puts that picture on the screen and sends the panel only the lines
  that changed.
- `widgets/nvc_art.c`, `nvc_art.h`: the pictures, letters and digits of the menu. Generated.

The four generated files of the menu are made from the files in `art-src/menu/` by
`art-src/nv_gen_menu.py` (`sh art-src/make.sh` runs it too). Do not edit them by hand.

The font of the left screen and its themes:

- `widgets/nvc_letters.h`, `nvc_letters.c`: write the word in the box, the hanging sign and the
  number of the computer in the letters of the theme that is shown, and know which theme that
  is. Left half. Plain C without ZMK and without LVGL.
- `widgets/nvc_letters_store.c`: remembers the theme that was kept in the menu. Left half.
- `widgets/nvc_letters_data.c`: the letters of every theme, and which of them each theme uses
  where. Left half. Generated.
- `widgets/nvc_letters_themes.h`: the list of the themes: how many, their order, their names.
  Both halves: the left half draws them, the right half writes a theme's name on the card of
  FONT. Generated.
- `widgets/nvc_letters_themes.cmake`: the same names for `CMakeLists.txt`, which stops the build
  when `CONFIG_NICE_VIEW_CAT_FONT` names no theme of the list. Generated.

The three generated files of the themes are made from `art-src/letters/letters.json` by
`art-src/nv_gen_letters.py` (`sh art-src/make.sh` runs it too). Do not edit them by hand. The
README in `art-src` says how to change a letter and how to take a theme out.

The rest:

- The devicetree nodes of the three key actions are in `nice_view_cat.overlay`, their bindings in
  `dts/bindings/behaviors/` inside this folder.
- The other files started as copies of ZMK's `nice_view` shield with the names changed and were
  adapted for these screens: the options (`Kconfig.defconfig`), the list of C files for each half
  (`CMakeLists.txt`), the colours of the top strip (`widgets/util.c`, `widgets/util.h`,
  `widgets/bolt.c`), the display settings (`nice_view_cat.conf`: among them more memory and stack
  for drawing, which the menu needs) and no screen background (`custom_status_screen.c`).

Derived from ZMK's `nice_view` shield (MIT licence, see `LICENSE`).
