# SPDX-License-Identifier: MIT
"""Turn the letters of the left screen (the folder letters/) into three generated files of the screen code, and
into one picture per set of signs to look at:

  nvc_letters_data.c        left half: the sets of signs as plain bits, the paint and the table of the themes
                            (nvc_letters.h describes the format; no LVGL)
  nvc_letters_themes.h      both halves: how many themes there are, their order and names, the names as the
                            right screen writes them on its card, and which looks stand in the metal room
  nvc_letters_themes.cmake  the names once more, for the build: it stops when config/corne.conf names a theme
                            that is not on the list
  letters/sheets/<set>.png  the signs of one set side by side in the order of the set, one free column between
                            two signs, 8-bit grey: 0 = a drawn pixel, 128 = see-through. Only to look at: the
                            source is letters.json, and a sheet is never read back.

Usage: nv_gen_letters.py [--letters <folder>] [--menu <folder>] --out <widgets folder>

  --letters  the folder with letters.json; the sheets go into its folder "sheets".
             Without it: the folder "letters" next to this script
  --menu     the folder with menu_art.json (the letters of the menu, which write a theme's name on the card).
             Without it: the folder "menu" next to this script
  --out      where the three files are written (boards/shields/nice_view_cat/widgets)

What is read of letters.json (everything else in it is a note for the reader and is not read: "number", "order",
"widest", "stands_on_row", "ground", "in_words", and the parts "how_to_read", "texts", "drawing", ...):

  format     must be 1
  fields     "names": the three fields in the order of the screen code: layer, sign, computer
  looks      the looks of the left screen in the order of the --cute lines of make.sh; of each only "look" (its
             number, counted from 1) and "room"
  rooms      "plain" and "metal": the numbers of the looks of each room, every look once
  sets       the sets of signs by name. Of each: "height" (8 or 12 rows), "gap" (the free columns between two
             signs of a text) and "signs": for every sign its letter ("sign"), its width "w" (1 to 10) and its
             "rows" from the top as text: '#' is a drawn pixel, '.' a pixel that is left as it is
  themes     the list of the themes. A theme's number is its place in this list, counted from 0. Of each:
             "name", and under "fields" for each field and each room: "set", "case" (upper or keep), "ink"
             (dark or light), "top" (rows from the top of the field to the top of the signs), "paint" (the
             rectangles [dx, dy, width, height] that are filled dark or light before the text, counted from
             the top-left corner of the field) and "long" (null, or "from_width", "set", "ink", "top": the
             smaller signs for a text that is from_width columns or wider in "set")
  must_stay  the name of the theme that may not be taken out. Its number becomes NVC_THEME_FALLBACK: the theme
             that the screen code shows when it is built without a name that is on the list

Order: the sets in the order in which the themes first use them (theme by theme, field by field, plain before
metal, "set" before "long"); a set that no theme uses is left out, and so is its sheet. Paint lists that are
equal are stored once. The same input gives the same bytes on every run: no date and no path is written.

The script stops with a message, and writes nothing, when
  - a sign is wider than 10 columns, a set is not 8 or 12 rows tall, a row of a sign is not as long as its
    width or holds something else than '#' and '.', or a sign is in its set twice;
  - a name is longer than 15 letters, or two themes have the same name;
  - a line of a name on the card is empty, longer than 8 signs or wider than 56 pixels, or has a sign that the
    menu's letters lack. The card writes the name in capitals, cut at its first hyphen: "bold-night" is BOLD
    over NIGHT, a name without a hyphen is one line;
  - there are more than 16 themes or none, or the theme of "must_stay" is not in the list;
  - "rooms" does not name each look of "looks" once, or cat_art.h in the --out folder counts other looks;
  - an entry of a theme names a set that is not there, or a value is not of its kind.

A file that is already what this script would write is left alone; so is a sheet that already holds the same
pixels and nothing else. A PNG file in sheets/ that belongs to no set in use is removed."""
import argparse
import json
import os
import re
import sys

from PIL import Image

ME = "nv_gen_letters.py"
HERE = os.path.dirname(os.path.abspath(__file__))

FIELDS = ("layer", "sign", "computer")   # enum nvc_lfield of nvc_letters.h, in its order
ROOMS = ("plain", "metal")               # enum nvc_lroom
HEIGHTS = (8, 12)                        # the rows of a set
WIDEST = 10                              # the columns of a sign; a row is stored as one 16-bit word
NAME_MAX = 15                            # NVC_THEME_NAME_MAX: the letters of a theme's name
CARD_SIGNS = 8                           # a line of the card on the right screen ...
CARD_PIXELS = 56                         # ... and its width, as for a look name (nv_gen_menu.py)
MOST = 16                                # themes and looks: the message between the halves has four bits
INK, CLEAR = 0, 128                      # the two grey values of a sheet
PER_LINE = 15                            # widths in one line of the C text
LINE = 100                               # the longest line of a comment that is put together here


class Stop(Exception):
    """the input is not right: the message says what and where"""


def stop(message):
    raise Stop(message)


def whole(v, low, high):
    """is v a whole number from low to high?"""
    return isinstance(v, int) and not isinstance(v, bool) and low <= v <= high


def upper(text):
    """a to z become A to Z, nothing else changes (as the screen code writes capitals)"""
    return "".join(chr(ord(c) - 32) if "a" <= c <= "z" else c for c in text)


def cstr(text):
    """a C string literal; two question marks never stand side by side (a C99 compiler reads ??x as one sign)"""
    out = ""
    for c in text:
        if c in '"\\' or (c == "?" and out.endswith("?")):
            out += "\\"
        out += c
    return '"' + out + '"'


def load_json(path):
    def once(pairs):
        d = {}
        for key, value in pairs:
            if key in d:
                stop(f'{path}: "{key}" is there twice in one pair of braces')
            d[key] = value
        return d

    try:
        with open(path, "rb") as f:
            raw = f.read()
    except OSError as e:
        stop(f"{path}: cannot be read ({e.strerror})")
    try:
        text = raw.decode("ascii")
    except UnicodeDecodeError as e:
        stop(f"{path}: line {raw[:e.start].count(10) + 1} holds a sign that is not plain ASCII")
    try:
        return json.loads(text, object_pairs_hook=once)
    except ValueError as e:
        stop(f"{path}: this is not JSON any more ({e}). Look for a comma too many, or a bracket too few, there")


# ---------------------------------------------------------------- read and check letters.json

def read_looks(J, where):
    """-> (number of looks, the bits of the metal looks: bit i for look i + 1)"""
    looks, rooms = J.get("looks"), J.get("rooms")
    if not isinstance(looks, list) or not 1 <= len(looks) <= MOST:
        stop(f'{where}: "looks" must list 1 to {MOST} looks')
    for i, look in enumerate(looks):
        if not isinstance(look, dict) or look.get("look") != i + 1:
            stop(f'{where}: "looks": entry {i + 1} must be the look {i + 1} ("look": {i + 1})')
    if not isinstance(rooms, dict) or sorted(rooms) != sorted(ROOMS) or not all(isinstance(rooms[r], list) for r in ROOMS):
        stop(f'{where}: "rooms" must hold two lists of look numbers, "plain" and "metal"')
    named = rooms["plain"] + rooms["metal"]
    if not all(whole(n, 1, len(looks)) for n in named) or sorted(named) != list(range(1, len(looks) + 1)):
        stop(f'{where}: "rooms" must name each of the {len(looks)} looks once (1 to {len(looks)}); it names '
             f'plain {rooms["plain"]} and metal {rooms["metal"]}')
    metal = 0
    for i, look in enumerate(looks):
        room = "metal" if i + 1 in rooms["metal"] else "plain"
        if look.get("room", room) != room:
            stop(f'{where}: look {i + 1} is in the {room} room by "rooms", and its own entry in "looks" says '
                 f'{json.dumps(look["room"])}')
        if room == "metal":
            metal |= 1 << i
    return len(looks), metal


def read_menu_letters(path):
    """-> {sign of the menu's letters: its width}"""
    J = load_json(path)
    font = J.get("font") if isinstance(J, dict) else None
    if not (isinstance(font, dict) and isinstance(font.get("chars"), str) and isinstance(font.get("w"), list)
            and len(font["chars"]) == len(font["w"]) and all(whole(w, 1, 8) for w in font["w"])):
        stop(f'{path}: "font" must hold "chars" and "w", the signs of the menu and the width of each')
    return dict(zip(font["chars"], font["w"]))


def card_of(name, menu, where):
    """the one or two lines of a theme's name on the card of the right screen, checked"""
    head, hyphen, tail = upper(name).partition("-")
    lines = [head, tail] if hyphen else [head]
    if not all(lines):
        stop(f'{where}: the name "{name}" is cut at its first hyphen for the card of the right screen, and the line '
             f'{"before" if not head else "after"} the hyphen would be empty')
    for line in lines:
        said = f'{where}: the name "{name}" is written {" over ".join(lines)} on the card of the right screen; '
        if len(line) > CARD_SIGNS:
            stop(said + f"{line} has {len(line)} signs, and a line of the card takes {CARD_SIGNS}")
        for c in line:
            if c not in menu:
                stop(said + f"the menu's letters have no sign {json.dumps(c)} (they have: {''.join(menu)})")
        width = sum(menu[c] + 1 for c in line) - 1
        if width > CARD_PIXELS:
            stop(said + f"{line} is {width} pixels wide, and a line of the card takes {CARD_PIXELS}")
    return lines


def read_paint(e, where):
    """-> [(dx, dy, w, h, dark)]"""
    out = []
    if not isinstance(e.get("paint"), list) or len(e["paint"]) > 255:
        stop(f'{where}: "paint" must be a list of rectangles ([] for none)')
    for p in e["paint"]:
        rect = p.get("rect") if isinstance(p, dict) else None
        if not (isinstance(rect, list) and len(rect) == 4 and whole(rect[0], -128, 127) and whole(rect[1], -128, 127)
                and whole(rect[2], 1, 255) and whole(rect[3], 1, 255)) or p.get("color") not in ("dark", "light"):
            stop(f'{where}: a rectangle of "paint" must be {{"color": "dark" or "light", "rect": [dx, dy, width, '
                 f'height]}} with dx and dy from -128 to 127 and width and height from 1 to 255; this one is '
                 f'{json.dumps(p)}')
        out.append((rect[0], rect[1], rect[2], rect[3], 1 if p["color"] == "dark" else 0))
    return out


def read_entry(e, sets, where):
    """one field of one theme in one room -> dict(set, long_set, long_from, top, long_top, flags, paint)"""
    if not isinstance(e, dict):
        stop(f"{where}: the entry is missing")

    def letters(part, what):
        if not isinstance(part.get("set"), str) or part["set"] not in sets:
            stop(f'{what}: "set" must name one of the sets ({", ".join(sorted(sets))}); it is {json.dumps(part.get("set"))}')
        if part.get("ink") not in ("dark", "light"):
            stop(f'{what}: "ink" must be "dark" or "light"; it is {json.dumps(part.get("ink"))}')
        if not whole(part.get("top"), -128, 127):
            stop(f'{what}: "top" must be a whole number of rows; it is {json.dumps(part.get("top"))}')

    letters(e, where)
    if e.get("case") not in ("upper", "keep"):
        stop(f'{where}: "case" must be "upper" or "keep"; it is {json.dumps(e.get("case"))}')
    flags = (["NVC_LE_INK_LIGHT"] if e["ink"] == "light" else []) + (["NVC_LE_UPPER"] if e["case"] == "upper" else [])
    out = {"set": e["set"], "long_set": None, "long_from": 0, "top": e["top"], "long_top": 0,
           "paint": read_paint(e, where)}
    if "long" not in e or not (e["long"] is None or isinstance(e["long"], dict)):
        stop(f'{where}: "long" must be there: null, or the smaller signs of a long text')
    if e["long"] is not None:
        long = e["long"]
        letters(long, where + ', "long"')
        if not whole(long.get("from_width"), 0, 255):
            stop(f'{where}, "long": "from_width" must be a whole number of columns from 0 to 255; it is '
                 f'{json.dumps(long.get("from_width"))}')
        out.update(long_set=long["set"], long_from=long["from_width"], long_top=long["top"])
        if long["ink"] == "light":
            flags.append("NVC_LE_LONG_INK_LIGHT")
    out["flags"] = " | ".join(flags) if flags else "0"
    return out


def read_set(name, s, where):
    """-> dict(name, c, rows, gap, signs [(sign, width, rows as text)])"""
    where = f'{where}: set "{name}"'
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]*", name):
        stop(f"{where}: the name of a set takes letters, digits, - and _ only")
    if not isinstance(s, dict):
        stop(f"{where}: it must hold \"height\", \"gap\" and \"signs\"")
    if not whole(s.get("height"), 1, 255) or s["height"] not in HEIGHTS:
        stop(f'{where}: its signs must be {" or ".join(str(h) for h in HEIGHTS)} rows tall ("height"); it says '
             f'{json.dumps(s.get("height"))}')
    if not whole(s.get("gap"), 0, 255):
        stop(f'{where}: "gap" must be the number of free columns between two signs; it is {json.dumps(s.get("gap"))}')
    if not isinstance(s.get("signs"), list) or not 1 <= len(s["signs"]) <= 255:
        stop(f'{where}: "signs" must list 1 to 255 signs')
    signs, seen = [], set()
    for g in s["signs"]:
        c = g.get("sign") if isinstance(g, dict) else None
        if not isinstance(c, str) or len(c) != 1 or not 32 <= ord(c) <= 126:
            stop(f'{where}: "sign" must be one plain ASCII sign; it is {json.dumps(c)}')
        said = f"{where}, the sign {json.dumps(c)}"
        if c in seen:
            stop(f"{said}: it is in the set twice")
        seen.add(c)
        if not whole(g.get("w"), 1, 255):
            stop(f'{said}: its width "w" must be a whole number from 1 to {WIDEST}; it is {json.dumps(g.get("w"))}')
        if g["w"] > WIDEST:
            stop(f'{said}: it is {g["w"]} columns wide; a sign can be at most {WIDEST} wide')
        rows = g.get("rows")
        if not isinstance(rows, list) or len(rows) != s["height"]:
            stop(f'{said}: it must have {s["height"]} rows, as the set is tall; it has '
                 f'{len(rows) if isinstance(rows, list) else "none"}')
        for r, row in enumerate(rows):
            if not isinstance(row, str) or len(row) != g["w"] or set(row) - set("#."):
                stop(f'{said}: row {r + 1} must be {g["w"]} signs, each # or . (as wide as "w" says); it is '
                     f'{json.dumps(row)}')
        signs.append((c, g["w"], list(rows)))
    return {"name": name, "c": "nvc_set_" + re.sub(r"[^A-Za-z0-9]", "_", name), "rows": s["height"], "gap": s["gap"],
            "signs": signs}


def read_letters(path, menu):
    """-> (themes [dict(name, card, fields {field: {room: entry}})], sets in use [dict], must_stay, looks, metal)"""
    J = load_json(path)
    where = path
    if not isinstance(J, dict) or J.get("format") != 1:
        stop(f'{where}: "format" must be 1; this script knows no other')
    if not isinstance(J.get("fields"), dict) or J["fields"].get("names") != list(FIELDS):
        stop(f'{where}: "fields": "names" must be {json.dumps(list(FIELDS))}, the three fields of the screen code')
    looks, metal = read_looks(J, where)
    if not isinstance(J.get("sets"), dict):
        stop(f'{where}: "sets" must hold the sets of signs by name')
    if not isinstance(J.get("themes"), list) or not J["themes"]:
        stop(f'{where}: "themes" must list at least one theme')
    if len(J["themes"]) > MOST:
        stop(f'{where}: "themes" lists {len(J["themes"])} themes; the menu can step through at most {MOST}')

    themes, names, order = [], set(), []
    for number, t in enumerate(J["themes"]):
        name = t.get("name") if isinstance(t, dict) else None
        if not isinstance(name, str) or not name:
            stop(f'{where}: theme {number} (counted from 0) needs a "name"')
        said = f'{where}: theme "{name}"'
        if len(name) > NAME_MAX:
            stop(f"{said}: the name has {len(name)} letters; at most {NAME_MAX} are possible")
        if name in names:
            stop(f"{said}: two themes have this name")
        names.add(name)
        card = card_of(name, menu, where)
        if not isinstance(t.get("fields"), dict):
            stop(f'{said}: it needs "fields"')
        fields = {}
        for field in FIELDS:
            fields[field] = {}
            for room in ROOMS:
                both = t["fields"].get(field)
                e = read_entry(both.get(room) if isinstance(both, dict) else None, J["sets"],
                               f"{said}, {field} field, {room} room")
                fields[field][room] = e
                for s in (e["set"], e["long_set"]):
                    if s is not None and s not in order:
                        order.append(s)
        themes.append({"name": name, "card": card, "fields": fields})

    must = J.get("must_stay")
    if not isinstance(must, str) or not must:
        stop(f'{where}: "must_stay" must name the theme that may not be taken out')
    if must not in names:
        stop(f'{where}: the theme "{must}" must stay in the list ("must_stay"); the list has: {", ".join(t["name"] for t in themes)}')

    sets = [read_set(name, J["sets"][name], where) for name in order]
    for i, s in enumerate(sets):
        for other in sets[:i]:
            if other["c"].lower() == s["c"].lower():
                stop(f'{where}: the sets "{other["name"]}" and "{s["name"]}" would get the same name in the C file or '
                     "the same sheet; rename one of them")
    return themes, sets, must, looks, metal


def check_cat_art(out, looks, where):
    """the looks are counted a second time in cat_art.h, which make.sh writes just before from its --cute lines"""
    path = os.path.join(out, "cat_art.h")
    if os.path.isfile(path):
        with open(path, encoding="utf-8") as f:
            m = re.search(r"^#define CAT_ART_COUNT (\d+)$", f.read(), flags=re.M)
        if not m or int(m.group(1)) != looks:
            stop(f'{where}: "looks" and "rooms" know {looks} looks, but cat_art.h says CAT_ART_COUNT '
                 f'{m.group(1) if m else "(nothing)"}: a look that is added or removed in make.sh must be added to or '
                 'removed from "looks" and "rooms" too')


# ---------------------------------------------------------------- the three texts

HEAD = ("/*\n * Generated by nv_gen_letters.py from art-src/letters/letters.json. Do not edit by hand.\n"
        " * SPDX-License-Identifier: MIT\n *\n")

THEMES_H = HEAD + r''' * nvc_letters_themes.h - THE LIST OF THE THEMES of the left screen's letters: how many, their order,
 * their names. One line per theme. Both halves include it: the left half draws the themes
 * (nvc_letters.h), the right half writes a theme's name on the card of the chooser (FONT). Plain C11.
 *
 * To take a theme out: remove its entry from art-src/letters/letters.json and run art-src/make.sh.
 * The numbers close up by themselves. Then raise NVC_MENU_VERSION (nvc_menu_def.h): both halves must
 * carry the same list.
 */

#ifndef NVC_LETTERS_THEMES_H
#define NVC_LETTERS_THEMES_H

#define NVC_THEME_COUNT @COUNT@

/*
 * ROW(number, name, card1, card2):
 *   number  0 .. NVC_THEME_COUNT - 1: the order in the chooser, and the number in the message
 *   name    the name for the owner: in corne.conf (CONFIG_NICE_VIEW_CAT_FONT), in the storage and
 *           in the simulator page; at most NVC_THEME_NAME_MAX letters
 *   card1   the same name as the right screen writes it, in capitals: the part before the first
 *           hyphen; at most @CARD_SIGNS@ signs of the menu's letter set
 *   card2   the part after that hyphen, on a second line; NULL for a name without a hyphen
 */
@TABLE@

/* The theme that shows when corne.conf names none of the list (the build stops then, so this is for
 * the tests on the Mac only): the entry that letters.json marks as the owner's choice, "@MUST@". */
#define NVC_THEME_FALLBACK @FALLBACK@

#define NVC_THEME_NAME_MAX @NAME_MAX@

/* The looks of the left screen (cat_arts[] of cat_art.h, CAT_ART_COUNT) and which of them stand in
 * the metal room ("rooms" of letters.json): bit i is set when look i (0 = the first) is a metal look. */
#define NVC_LT_LOOKS @LOOKS@
#define NVC_LT_METAL_LOOKS 0x@METAL@u

#endif /* NVC_LETTERS_THEMES_H */
'''


def themes_h(themes, must, looks, metal):
    lines = ["#define NVC_THEMES(ROW)"]
    for number, t in enumerate(themes):
        card = t["card"]
        lines.append(f'    ROW({number}, {cstr(t["name"])}, {cstr(card[0])}, {cstr(card[1]) if len(card) > 1 else "NULL"})')
    column = max(len(line) for line in lines[:-1]) + 1          # where the line ends of the table stand
    table = [line.ljust(column) + "\\" for line in lines[:-1]] + lines[-1:]
    values = {"COUNT": len(themes), "CARD_SIGNS": CARD_SIGNS, "TABLE": "\n".join(table), "MUST": must,
              "FALLBACK": [t["name"] for t in themes].index(must), "NAME_MAX": NAME_MAX, "LOOKS": looks,
              "METAL": "%02X" % metal}
    return re.sub(r"@([A-Z_]+)@", lambda m: str(values[m.group(1)]), THEMES_H)


def themes_cmake(themes):
    for t in themes:                     # (the menu's letters have none of these signs: card_of() has refused them)
        if set(t["name"]) & set('"\\$;@'):
            stop(f'theme "{t["name"]}": the name holds a sign that the build file cannot take')
    return "set(NVC_LETTERS_THEME_NAMES " + " ".join('"' + t["name"] + '"' for t in themes) + ")\n"


def said_sign(c):
    return f"'{c}'" if c.isalnum() or c in " !%+-.:?" else f"sign {ord(c)}"


def data_c(themes, sets):
    body = [HEAD + " * nvc_letters_data.c - THE SIGNS AND THE THEMES of the left screen's letters: the sets of signs, the\n"
            " * paint, and nvc_themes[], the table of the themes in the order of NVC_THEMES\n"
            " * (nvc_letters_themes.h). nvc_letters.h describes the format. Plain C, no LVGL. Left half only.\n"
            " * Beside the rows of a sign: '#' = a pixel in the ink colour of the field, '.' = a pixel that is left\n"
            " * as it is.\n */\n\n"
            '#include <stddef.h>\n\n#include "nvc_letters.h"\n\n'
            f"#if NVC_THEME_COUNT != {len(themes)}\n"
            '#error "nvc_letters_data.c and nvc_letters_themes.h are not from the same run of nv_gen_letters.py"\n'
            "#endif\n"]

    # the sets
    for s in sets:
        widths = [w for _, w, _ in s["signs"]]
        width_lines = ["    " + " ".join("%d," % w for w in widths[i:i + PER_LINE]) for i in range(0, len(widths), PER_LINE)]
        row_lines = []
        for c, w, rows in s["signs"]:
            row_lines.append(f"    /* {said_sign(c)}: {w} wide */")
            for row in rows:
                bits = sum(1 << (15 - x) for x, v in enumerate(row) if v == "#")
                row_lines.append(f"    0x{bits:04x}, /* {row} */")
        gap = "no free column" if s["gap"] == 0 else "1 free column" if s["gap"] == 1 else f'{s["gap"]} free columns'
        body.append(f'/* the set {s["name"]}: {len(s["signs"])} signs, {s["rows"]} rows tall, {gap} between two signs of a text.\n'
                    " * The width of each sign; then the rows of each sign from the top, one word a row, the leftmost\n"
                    " * column in bit 15. */\n"
                    f'static const uint8_t {s["c"]}_widths[] = {{\n' + "\n".join(width_lines) + "\n};\n\n"
                    f'static const uint16_t {s["c"]}_bits[] = {{\n' + "\n".join(row_lines) + "\n};\n\n"
                    f'static const struct nvc_glyph_set {s["c"]} = {{\n    .rows = {s["rows"]},\n'
                    f'    .count = {len(s["signs"])},\n    .gap = {s["gap"]},\n'
                    f'    .chars = {cstr("".join(c for c, _, _ in s["signs"]))},\n'
                    f'    .widths = {s["c"]}_widths,\n    .bits = {s["c"]}_bits,\n}};\n')

    # the paint: every different list once, in the order of its first use
    c_of = {s["name"]: s["c"] for s in sets}
    paints, users = {}, {}
    for t in themes:
        for field in FIELDS:
            for room in ROOMS:
                key = tuple(t["fields"][field][room]["paint"])
                if key:
                    paints.setdefault(key, f"nvc_paint_{len(paints)}")
                    users.setdefault(key, []).append(f'{t["name"]} ({field}, {room})')
    for key, name in paints.items():
        lines = ["/* the paint of:"]
        for i, user in enumerate(users[key]):
            user += ";" if i + 1 < len(users[key]) else " */"
            if len(lines[-1]) + 1 + len(user) > LINE:
                lines.append(" *")
            lines[-1] += " " + user
        body.append("\n".join(lines) + "\n"
                    f"static const struct nvc_paint {name}[] = {{\n" + "\n".join(
                        "    {.dx = %d, .dy = %d, .w = %d, .h = %d, .dark = %d}," % p for p in key) + "\n};\n")

    # the themes
    rows = []
    for t in themes:
        rows.append(f'    {{\n        .name = {cstr(t["name"])},\n        .field = {{')
        for field in FIELDS:
            rows.append("            {")
            for room in ROOMS:
                e = t["fields"][field][room]
                key = tuple(e["paint"])
                rows.append(f"                {{ /* {field}, {room} */\n"
                            f'                    .set = &{c_of[e["set"]]},\n'
                            f'                    .long_set = {"&" + c_of[e["long_set"]] if e["long_set"] else "NULL"},\n'
                            f'                    .paint = {paints[key] if key else "NULL"},\n'
                            f"                    .paint_count = {len(key)},\n"
                            f'                    .long_from = {e["long_from"]},\n'
                            f'                    .top = {e["top"]},\n'
                            f'                    .long_top = {e["long_top"]},\n'
                            f'                    .flags = {e["flags"]},\n'
                            "                },")
            rows.append("            },")
        rows.append("        },\n    },")
    body.append("/* The themes in the order of NVC_THEMES. Of each: the three fields in the order of enum nvc_lfield\n"
                " * (layer, sign, computer), and of each field the plain room, then the metal room. */\n"
                "const struct nvc_theme nvc_themes[NVC_THEME_COUNT] = {\n" + "\n".join(rows) + "\n};\n")
    return "\n".join(body)


# ---------------------------------------------------------------- the sheets

def sheet_of(s):
    """-> (width, height, pixels) of the picture of one set: its signs side by side, one free column between two"""
    width = sum(w for _, w, _ in s["signs"]) + len(s["signs"]) - 1
    data = bytearray([CLEAR]) * (width * s["rows"])
    x = 0
    for _, w, rows in s["signs"]:
        for y, row in enumerate(rows):
            for i, v in enumerate(row):
                if v == "#":
                    data[y * width + x + i] = INK
        x += w + 1
    return width, s["rows"], bytes(data)


def sheet_is(path, width, height, data):
    """is this file a plain 8-bit grey PNG with exactly these pixels and nothing but pixels in it?"""
    try:
        with open(path, "rb") as f:
            raw = f.read()
        kinds, i = [], 8
        while i + 12 <= len(raw):
            kinds.append(raw[i + 4:i + 8])
            i += 12 + int.from_bytes(raw[i:i + 4], "big")
        if raw[:8] != b"\x89PNG\r\n\x1a\n" or i != len(raw) or set(kinds) != {b"IHDR", b"IDAT", b"IEND"}:
            return False
        with Image.open(path) as im:
            return im.mode == "L" and im.size == (width, height) and im.tobytes() == data
    except (OSError, ValueError, SyntaxError):
        return False


def put(path, data):
    """write a file, unless it is already what would be written"""
    try:
        with open(path, "rb") as f:
            if f.read() == data:
                return
    except OSError:
        pass
    with open(path, "wb") as f:
        f.write(data)


def main():
    ap = argparse.ArgumentParser(description="Writes the generated files of the left screen's letters; see the top of this file.")
    ap.add_argument("--letters", default=os.path.join(HERE, "letters"))
    ap.add_argument("--menu", default=os.path.join(HERE, "menu"))
    ap.add_argument("--out", required=True)
    A = ap.parse_args()
    source = os.path.join(A.letters, "letters.json")
    if not os.path.isdir(A.out):
        stop(f"{A.out}: there is no such folder (--out is the folder widgets of the shield)")

    menu = read_menu_letters(os.path.join(A.menu, "menu_art.json"))
    themes, sets, must, looks, metal = read_letters(source, menu)
    check_cat_art(A.out, looks, source)
    texts = {"nvc_letters_data.c": data_c(themes, sets), "nvc_letters_themes.h": themes_h(themes, must, looks, metal),
             "nvc_letters_themes.cmake": themes_cmake(themes)}
    files = {name: text.encode("ascii") for name, text in texts.items()}     # everything is checked: now write

    for name, data in files.items():
        put(os.path.join(A.out, name), data)
    sheets = os.path.join(A.letters, "sheets")
    os.makedirs(sheets, exist_ok=True)
    for s in sets:
        width, height, data = sheet_of(s)
        path = os.path.join(sheets, s["name"] + ".png")
        if not sheet_is(path, width, height, data):
            Image.frombytes("L", (width, height), data).save(path, format="PNG", optimize=True)
    mine = {s["name"] + ".png" for s in sets}
    for name in sorted(os.listdir(sheets)):
        if name.endswith(".png") and name not in mine:
            os.remove(os.path.join(sheets, name))
            print(f"letters: removed sheets/{name}: no theme uses a set of this name")

    signs = sum(len(s["signs"]) for s in sets)
    print("letters:", len(themes), "themes" if len(themes) != 1 else "theme", "(" + ", ".join(t["name"] for t in themes) + "),",
          len(sets), "sets with", signs, "signs,", 2 * sum(len(s["signs"]) * s["rows"] for s in sets),
          "bytes of rows (left half);", looks, "looks, metal bits 0x%02X;" % metal, len(sets), "sheets")


if __name__ == "__main__":
    try:
        main()
    except Stop as e:
        sys.exit(f"{ME}: {e}")
