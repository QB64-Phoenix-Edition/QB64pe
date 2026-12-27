#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.10"
# dependencies = ["fonttools==4.69.1"]
# ///
"""Regenerates the emoji constants, the emoji tables of the runtime, and the fonts. See docs/emoji.md for how to use this.

This is a maintenance tool. It is not needed for building or using QB64-PE.

    uv run internal/support/emoji/generate_emoji.py

It downloads pinned versions of the Unicode data and the Noto fonts, and writes:

    internal/support/emoji/emoji.bi                    the EMOJI_* constants
    internal/support/emoji/NotoColorEmoji-COLRv1.ttf   color font (unmodified)
    internal/support/emoji/NotoEmoji-Mono.ttf          monochrome font (static instance of the variable font)
    internal/c/parts/video/font/emoji/emoji_data.h     codepoint tables for the runtime
"""

import hashlib
import io
import pathlib
import re
import unicodedata
import urllib.request

from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

EMOJI_VERSION = "18.0"
NOTO_COLOR_COMMIT = "3f09871afd5de7289104b2feb6192f5c196af32a"
NOTO_MONO_COMMIT = "8b0a1d0f5983c89bc2b93f1b5fb55f9e252744b5"
MONO_WEIGHT = 500

# (url, sha256). Update the hashes when moving to newer versions
SOURCES = {
    "test": (f"https://www.unicode.org/Public/{EMOJI_VERSION}.0/emoji/emoji-test.txt", "8f3735cda1f92a779d78af67cf86066bb1f07143dc22f2ac29394d9bc57ab21a"),
    "data": (f"https://www.unicode.org/Public/{EMOJI_VERSION}.0/ucd/emoji/emoji-data.txt", "80d00f8e616a0ef27fd6b8de3b758c06383b5d917e2977709578e68baf733bf1"),
    "color": (f"https://raw.githubusercontent.com/googlefonts/noto-emoji/{NOTO_COLOR_COMMIT}/2D/fonts/Noto-COLRv1.ttf", "b8e25ea68db82f9e4d0aee921f4420be2be39887bd5c893a2ad98710531f9d0c"),
    "mono": (f"https://raw.githubusercontent.com/google/fonts/{NOTO_MONO_COMMIT}/ofl/notoemoji/NotoEmoji%5Bwght%5D.ttf", "de6c18832938afc99caf132b39d6a30a19bac7f2e812e28db2535b4608d27551"),
}

ROOT = pathlib.Path(__file__).resolve().parents[3]
SUPPORT = ROOT / "internal/support/emoji"
RUNTIME = ROOT / "internal/c/parts/video/font/emoji"

MAX_NAME_LENGTH = 40  # the longest identifier that QB64-PE accepts

# Names that would be too long or ambiguous when derived from the Unicode name
SPECIAL_NAMES = {
    "keycap: #": "KEYCAP_HASH",
    "keycap: *": "KEYCAP_ASTERISK",
    "Japanese “not free of charge” button": "JAPANESE_NOT_FREE_BUTTON",
    "face with open eyes and hand over mouth": "FACE_OPEN_EYES_HAND_OVER_MOUTH",
    "hand with index finger and thumb crossed": "HAND_INDEX_FINGER_THUMB_CROSSED",
    "person with white cane facing right": "PERSON_WHITE_CANE_FACING_RIGHT",
    "man with white cane facing right": "MAN_WHITE_CANE_FACING_RIGHT",
    "woman with white cane facing right": "WOMAN_WHITE_CANE_FACING_RIGHT",
    "person in motorized wheelchair facing right": "PERSON_MOTOR_WHEELCHAIR_RIGHT",
    "man in motorized wheelchair facing right": "MAN_MOTOR_WHEELCHAIR_RIGHT",
    "woman in motorized wheelchair facing right": "WOMAN_MOTOR_WHEELCHAIR_RIGHT",
    "person in manual wheelchair facing right": "PERSON_MANUAL_WHEELCHAIR_RIGHT",
    "man in manual wheelchair facing right": "MAN_MANUAL_WHEELCHAIR_RIGHT",
    "woman in manual wheelchair facing right": "WOMAN_MANUAL_WHEELCHAIR_RIGHT",
    "flag: South Georgia & South Sandwich Islands": "FLAG_SOUTH_GEORGIA",
    "flag: Heard Island & McDonald Islands": "FLAG_HEARD_MCDONALD_ISLANDS",
    "flag: British Indian Ocean Territory": "FLAG_BRITISH_INDIAN_OCEAN",
    "flag: St. Helena, Ascension & Tristan da Cunha": "FLAG_ST_HELENA",
    "flag: French Southern and Antarctic Lands": "FLAG_FRENCH_SOUTHERN_LANDS",
}

# Short names for popular emoji, as they are known in chat programs
ALIASES = {
    "SMILEY": "grinning face with big eyes",
    "SMILE": "grinning face with smiling eyes",
    "GRIN": "beaming face with smiling eyes",
    "HAPPY": "slightly smiling face",
    "LAUGHING": "grinning squinting face",
    "JOY": "face with tears of joy",
    "ROFL": "rolling on the floor laughing",
    "BLUSH": "smiling face with smiling eyes",
    "INNOCENT": "smiling face with halo",
    "WINK": "winking face",
    "HEART_EYES": "smiling face with heart-eyes",
    "STAR_EYES": "star-struck",
    "COOL": "smiling face with sunglasses",
    "NERD": "nerd face",
    "THINKING": "thinking face",
    "NEUTRAL": "neutral face",
    "SMIRK": "smirking face",
    "EYE_ROLL": "face with rolling eyes",
    "SLEEPING": "sleeping face",
    "SICK": "nauseated face",
    "PARTY": "partying face",
    "SHOCKED": "astonished face",
    "SAD": "frowning face",
    "CRY": "crying face",
    "SOB": "loudly crying face",
    "SCREAM": "face screaming in fear",
    "ANGRY": "angry face",
    "RAGE": "enraged face",
    "DEVIL": "smiling face with horns",
    "POOP": "pile of poo",
    "CLOWN": "clown face",
    "HEART": "red heart",
    "THUMBSUP": "thumbs up",
    "THUMBSDOWN": "thumbs down",
    "OK": "OK hand",
    "PEACE": "victory hand",
    "WAVE": "waving hand",
    "CLAP": "clapping hands",
    "PRAY": "folded hands",
    "MUSCLE": "flexed biceps",
    "FACEPALM": "person facepalming",
    "SHRUG": "person shrugging",
    "BUG": "bug",
    "SUN": "sun",
    "MOON": "crescent moon",
    "LIGHTNING": "high voltage",
    "RAINBOW": "rainbow",
    "BEER": "beer mug",
    "COFFEE": "hot beverage",
    "PIZZA": "pizza",
    "CAKE": "birthday cake",
    "GIFT": "wrapped gift",
    "TADA": "party popper",
    "TROPHY": "trophy",
    "GAMEPAD": "video game",
    "JOYSTICK": "joystick",
    "FLOPPY": "floppy disk",
    "DISK": "computer disk",
    "COMPUTER": "desktop computer",
    "FOLDER": "file folder",
    "LOCK": "locked",
    "UNLOCK": "unlocked",
    "BULB": "light bulb",
    "MONEY": "money bag",
    "GEM": "gem stone",
    "SWORD": "dagger",
    "SHIELD": "shield",
    "POTION": "alembic",
    "SKULL": "skull",
    "GHOST": "ghost",
    "ALIEN": "alien",
    "INVADER": "alien monster",
    "ROBOT": "robot",
    "ROCKET": "rocket",
    "CAR": "automobile",
    "HOUSE": "house",
    "CHECK": "check mark button",
    "CROSS": "cross mark",
    "YES": "check mark button",
    "NO": "cross mark",
    "EXCLAMATION": "red exclamation mark",
    "QUESTION": "red question mark",
    "INFO": "information",
    "WARN": "warning",
    "CENTURY": "hundred points",
}

HEADER = "'This file is generated by generate_emoji.py. Changes made by hand will be lost."


def download():
    files = {}
    for name, (url, expected) in SOURCES.items():
        with urllib.request.urlopen(url) as response:
            files[name] = response.read()
        actual = hashlib.sha256(files[name]).hexdigest()
        if actual != expected:
            raise SystemExit(f"{url} has changed: expected {expected}, got {actual}")
    return files


def constant_name(name):
    if name in SPECIAL_NAMES:
        result = SPECIAL_NAMES[name]
    else:
        text = re.sub("[’!]", "", name).replace("&", " and ")
        text = unicodedata.normalize("NFKD", text).encode("ascii", "ignore").decode().upper()
        result = re.sub("[^A-Z0-9]+", "_", text).strip("_")
    return "_EMOJI_" + result


def read_emoji(text):
    """Returns (group, subgroup, name, characters) for every emoji without a skin tone"""
    version = re.search(r"^# Version: (\S+)", text, re.M).group(1)
    if version != EMOJI_VERSION:
        raise SystemExit(f"Expected Emoji {EMOJI_VERSION}, got {version}")

    group = subgroup = ""
    for line in text.splitlines():
        if match := re.match(r"# (group|subgroup): (.*)", line):
            if match[1] == "group":
                group = match[2]
            else:
                subgroup = match[2]
        elif match := re.match(r"([0-9A-F ]+?)\s*; fully-qualified\s+# \S+ E\S+ (.*)", line):
            if "skin tone" not in match[2]:
                yield group, subgroup, match[2], "".join(chr(int(x, 16)) for x in match[1].split())


def write_constants(emoji):
    out = [
        "'Emoji constants. This file is included automatically if a program uses any of these.",
        f"'String constants for the emoji of Unicode {EMOJI_VERSION}, encoded as UTF-8.",
        HEADER,
        "'",
        "'Names are derived from the Unicode CLDR short names, except for the aliases below.",
        "'Emoji data copyright (c) Unicode, Inc. See licenses/license_unicode.txt",
        "",
        "$INCLUDEONCE",
        "",
        "'--- Style: add one of these after an emoji to override the default style",
    ]
    names = set()

    def add(name, value):
        if len(name) > MAX_NAME_LENGTH:
            raise SystemExit(f"{name} is longer than {MAX_NAME_LENGTH} characters, please add it to SPECIAL_NAMES")
        if name in names:
            raise SystemExit(f"{name} is not unique, please add it to SPECIAL_NAMES")
        names.add(name)
        out.append(f'CONST {name} = "{value}"')

    add("_EMOJI_STYLE_MONO", "\ufe0e")
    add("_EMOJI_STYLE_COLOR", "\ufe0f")

    out.extend(["", "'--- Skin tones: add one of these after an emoji of a person or a body part"])
    for i, tone in enumerate(("LIGHT", "MEDIUM_LIGHT", "MEDIUM", "MEDIUM_DARK", "DARK")):
        add(f"_EMOJI_SKIN_TONE_{tone}", chr(0x1F3FB + i))

    out.extend(["", "'--- Joiner: goes in between emoji that form a combined one, e.g. a family"])
    add("_EMOJI_JOINER", "\u200d")

    by_name = {name: value for _, _, name, value in emoji}
    official = {constant_name(name) for name in by_name}
    out.extend(["", "'--- Aliases"])
    for alias, name in ALIASES.items():
        if f"_EMOJI_{alias}" not in official:
            add(f"_EMOJI_{alias}", by_name[name])
        elif constant_name(name) != f"_EMOJI_{alias}":
            raise SystemExit(f"The alias {alias} is the official name of another emoji")

    last_group = last_subgroup = None
    for group, subgroup, name, value in emoji:
        if group != last_group:
            out.extend(["", f"'--- {group}"])
        if subgroup != last_subgroup:
            out.append(f"'{subgroup}")
        last_group, last_subgroup = group, subgroup
        add(constant_name(name), value)

    (SUPPORT / "emoji.bi").write_bytes(("\n".join(out) + "\n").encode("utf-8"))
    print(f"emoji.bi: {len(names)} constants")


def read_ranges(text, wanted):
    ranges = []
    for line in text.splitlines():
        match = re.match(r"([0-9A-F]+)(?:\.\.([0-9A-F]+))?\s*;\s*(\w+)", line)
        if not match or match[3] != wanted:
            continue
        first, last = int(match[1], 16), int(match[2] or match[1], 16)
        if first < 0x80:
            continue  # digits, # and * are only emoji when they are a part of a keycap
        if ranges and ranges[-1][1] + 1 == first:
            ranges[-1][1] = last
        else:
            ranges.append([first, last])
    return ranges


def write_tables(text):
    out = [
        "//" + "-" * 118,
        "// Codepoint tables for finding emoji in text",
        "//",
        "// This file is generated by internal/support/emoji/generate_emoji.py. Changes made by hand will be lost.",
        f"// Emoji data (Unicode {EMOJI_VERSION}) copyright (c) Unicode, Inc. See licenses/license_unicode.txt",
        "//" + "-" * 118,
        "",
        "#pragma once",
        "",
        "namespace Emoji {",
        "    struct CodepointRange {",
        "        char32_t first, last;",
        "    };",
    ]
    for prop, name, comment in (
        ("Emoji", "EmojiRanges", "Codepoints that can be shown as an emoji"),
        ("Emoji_Presentation", "ColorByDefaultRanges", "Codepoints that are an emoji without asking for it using a variation selector"),
    ):
        ranges = read_ranges(text, prop)
        out.extend(["", f"    // {comment}", f"    inline constexpr CodepointRange {name}[] = {{"])
        for i in range(0, len(ranges), 5):
            out.append("        " + " ".join(f"{{0x{a:05X}, 0x{b:05X}}}," for a, b in ranges[i : i + 5]))
        out.append("    };")
    out.append("} // namespace Emoji")

    RUNTIME.mkdir(parents=True, exist_ok=True)
    (RUNTIME / "emoji_data.h").write_text("\n".join(out) + "\n", newline="\n")


def write_fonts(files):
    (SUPPORT / "NotoColorEmoji-COLRv1.ttf").write_bytes(files["color"])

    font = TTFont(io.BytesIO(files["mono"]), recalcTimestamp=False)
    font = instantiateVariableFont(font, {"wght": MONO_WEIGHT})
    for table in ("vhea", "vmtx", "STAT"):  # we never do vertical text
        if table in font:
            del font[table]
    font["post"].formatType = 3.0  # drops the glyph names
    font.save(SUPPORT / "NotoEmoji-Mono.ttf")


def main():
    files = download()
    emoji = list(read_emoji(files["test"].decode("utf-8")))
    write_constants(emoji)
    write_tables(files["data"].decode("utf-8"))
    write_fonts(files)


if __name__ == "__main__":
    main()
