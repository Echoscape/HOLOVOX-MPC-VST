#!/usr/bin/env python3
"""build_skins.py - builds HoloVox's hyperpop touch UI into ../skins/.

  F1 PERFORM  hand-written: the lyric being sung, Mode and Voice buttons, a big XY pad
              (X = Formant, Y = Breath) and the four macro readouts (Q-Links 1-4 = macros).
  F2 VOICE    voice shaping   F3 CHOP  chop sequencer   F4 FX  effects   F5 MACRO  macros + output

Usage (after a native build so build/params.json exists):
    python3 skin/build_skins.py --sdk /path/to/mpc-plugin-builder-sdk
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)

DYNAMIC = {"Phrase", "Lyric"}
FN = {"PERFORM": (0, 0), "VOICE": (1, 0), "CHOP": (2, 0), "FX": (3, 0), "MACRO": (4, 0)}
PINK, CYAN, PURPLE, LIME, WHITE, INK = (255, 60, 200), (60, 240, 255), (140, 70, 255), (190, 255, 70), (255, 255, 255), (30, 8, 50)
MODES = ["SING", "POLY", "CHOIR", "CHOP"]
VOICES = ["ANGEL", "POP", "KID", "BOY", "DEEP", "ROBO"]
MACROS = [("Breath Macro", "BREATH", CYAN), ("Robot Macro", "ROBOT", LIME), ("Space Macro", "SPACE", PURPLE), ("Glitter Macro", "GLITTER", PINK)]

# ---------------------------------------------------------------- order-preserving JSON
# The MPC's skin parser reads keys in order and relies on duplicate "version" keys, so the
# files are handled as lists of (key, value) pairs, never as dicts.

class Obj(list):
    pass


def load_pairs(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f, object_pairs_hook=lambda pairs: Obj(pairs))


def dump_pairs(value, indent=0):
    pad = "  " * indent
    if isinstance(value, Obj):
        if not value:
            return "{}"
        items = ["%s  %s: %s" % (pad, json.dumps(k), dump_pairs(v, indent + 1)) for k, v in value]
        return "{\n" + ",\n".join(items) + "\n" + pad + "}"
    if isinstance(value, list):
        if not value:
            return "[]"
        items = ["%s  %s" % (pad, dump_pairs(v, indent + 1)) for v in value]
        return "[\n" + ",\n".join(items) + "\n" + pad + "]"
    return json.dumps(value)


def get(obj, key):
    for k, v in obj:
        if k == key:
            return v
    raise KeyError(key)


def setk(obj, key, value):
    for i, (k, v) in enumerate(obj):
        if k == key:
            obj[i] = (k, value)
            return
    obj.append((key, value))


def O(*pairs):
    return Obj(list(pairs))

# ---------------------------------------------------------------- component helpers

def bounds(x, y, w, h, focus="No", hide=False):
    return O(("version", 1), ("acceptsHWFocus", focus), ("showWhenDataModelInvalid", "Hide" if hide else "Show"),
             ("whenVisible", "Always"), ("boundsType", "Absolute"), ("bounds", "%d %d %d %d" % (x, y, w, h)))


def entry(name, wtype, data, b, remap=None):
    return O(("version", 2),
             ("componentData", O(("version", 1), ("name", name), ("type", wtype), ("data", data))),
             ("handle remapping", O(("version", 1), ("map", [O(("key", k), ("value", v)) for k, v in (remap or [])]))),
             ("bounds", b))


def text_style(height, colour, just="horizontallyCentred verticallyCentred", style="SemiBold", case="Original"):
    return O(("version", 1), ("font", O(("version", 1), ("name", "Titillium Web"), ("style", style), ("height", float(height)))),
             ("colour", colour), ("justification", just), ("case", case))


def label_value(name, handle, x, y, w, h, height=22, colour="fff6eeff", just="horizontallyCentred verticallyCentred"):
    return entry(name, "Label", O(("version", 1), ("textStyle", text_style(height, colour, just)), ("type", "Value"), ("handleName", handle)),
                 bounds(x, y, w, h, hide=True))


def label_text(name, text, x, y, w, h, height=20, colour="ff8f7cab", just="left verticallyCentred"):
    return entry(name, "Label", O(("version", 1), ("textStyle", text_style(height, colour, just, "Regular", "Upper Case")),
                                  ("type", "Text"), ("handleName", "Invalid"), ("text", text)), bounds(x, y, w, h))


def image(name, path, x, y, w, h):
    return entry(name, "Image", O(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", path)), bounds(x, y, w, h))

# ---------------------------------------------------------------- images

def make_images(out):
    from PIL import Image, ImageDraw, ImageFont, ImageFilter
    import math, random

    def font(size):
        try:
            return ImageFont.load_default(size=size)
        except TypeError:
            return ImageFont.load_default()

    W, H = 1280, 628
    bg = Image.new("RGBA", (W, H))
    px = bg.load()
    for y in range(H):
        for x in range(W):
            t = x / W
            u = y / H
            r = int(40 + 120 * (1 - t) * (1 - u) + 30 * u)
            g = int(8 + 20 * t)
            b = int(70 + 120 * t + 40 * u)
            px[x, y] = (min(255, r), g, min(255, b), 255)
    d = ImageDraw.Draw(bg)
    for i in range(0, 13):                                   # perspective grid floor
        y = 470 + i * i * 1.3
        if y < H:
            d.line((0, y, W, y), fill=(255, 80, 220, 70), width=1)
    for i in range(-20, 21):
        d.line((640 + i * 30, 470, 640 + i * 140, H), fill=(80, 230, 255, 50), width=1)
    random.seed(7)
    sparkle = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    s = ImageDraw.Draw(sparkle)
    for _ in range(90):                                       # glitter
        x, y, r = random.randint(0, W), random.randint(0, 460), random.choice([1, 1, 2, 3])
        c = random.choice([WHITE, PINK, CYAN, LIME])
        s.ellipse((x - r, y - r, x + r, y + r), fill=c + (200,))
        if r == 3:
            s.line((x - 9, y, x + 9, y), fill=c + (160,), width=1); s.line((x, y - 9, x, y + 9), fill=c + (160,), width=1)
    bg.alpha_composite(sparkle)
    # chrome logo
    logo = Image.new("RGBA", (420, 70), (0, 0, 0, 0))
    ld = ImageDraw.Draw(logo)
    for o, c in [(4, PINK), (2, CYAN), (0, WHITE)]:
        ld.text((8 + o, 4 + o), "HOLOVOX", fill=c + (255,), font=font(56))
    bg.alpha_composite(logo, (16, 2))
    d = ImageDraw.Draw(bg)
    d.text((440, 40), "by ECHOSCAPE", fill=(255, 220, 250, 220), font=font(18))
    bg.save(os.path.join(out, "perform_bg.png"))

    def bubble(w, h, colour, text, on, size):
        im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        glow = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        ImageDraw.Draw(glow).rounded_rectangle((6, 6, w - 7, h - 7), h // 2, fill=colour + (200 if on else 60,))
        im.alpha_composite(glow.filter(ImageFilter.GaussianBlur(5)))
        d = ImageDraw.Draw(im)
        top = tuple(min(255, c + 90) for c in colour) if on else (70, 30, 100)
        bot = colour if on else (40, 14, 70)
        body = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        bd = ImageDraw.Draw(body)
        for y in range(8, h - 8):
            t = (y - 8) / max(1, h - 16)
            c = tuple(int(top[i] + (bot[i] - top[i]) * t) for i in range(3))
            bd.line((8, y, w - 9, y), fill=c + (255,))
        mask = Image.new("L", (w, h), 0)
        ImageDraw.Draw(mask).rounded_rectangle((8, 8, w - 9, h - 9), (h - 16) // 2, fill=255)
        im.paste(body, (0, 0), mask)
        d = ImageDraw.Draw(im)
        d.rounded_rectangle((8, 8, w - 9, h - 9), (h - 16) // 2, outline=(255, 255, 255, 255 if on else 140), width=3)
        shine = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        ImageDraw.Draw(shine).rounded_rectangle((18, 12, w - 19, h // 2 - 2), (h - 24) // 3, fill=(255, 255, 255, 90 if on else 30))
        im.alpha_composite(shine)
        d = ImageDraw.Draw(im)
        d.text((w // 2, h // 2 + 1), text, fill=(INK + (255,)) if on else (255, 255, 255, 230), font=font(size), anchor="mm")
        return im

    cols = [PINK, CYAN, PURPLE, LIME]
    for i, m in enumerate(MODES):
        bubble(170, 76, cols[i], m, True, 26).save(os.path.join(out, "mode%d_on.png" % i))
        bubble(170, 76, cols[i], m, False, 26).save(os.path.join(out, "mode%d_off.png" % i))
    vcols = [WHITE, PINK, LIME, CYAN, PURPLE, (255, 180, 60)]
    for i, v in enumerate(VOICES):
        bubble(226, 68, vcols[i], v, True, 24).save(os.path.join(out, "voice%d_on.png" % i))
        bubble(226, 68, vcols[i], v, False, 24).save(os.path.join(out, "voice%d_off.png" % i))
    for name, cap, c in MACROS:
        im = bubble(170, 120, c, "", False, 10)
        ImageDraw.Draw(im).text((85, 34), cap, fill=c + (255,), font=font(20), anchor="mm")
        im.save(os.path.join(out, "macro_%s.png" % cap.lower()))

    # XY pad: neon disc field
    S = 500
    xy = Image.new("RGBA", (S, S), (20, 6, 40, 235))
    xd = ImageDraw.Draw(xy)
    for r in range(S // 2, 0, -6):
        t = r / (S / 2)
        xd.ellipse((S / 2 - r, S / 2 - r, S / 2 + r, S / 2 + r), outline=(int(255 * t), int(60 + 180 * (1 - t)), 255, int(40 + 60 * (1 - t))), width=2)
    for i in range(1, 8):
        xd.line((i * S / 8, 0, i * S / 8, S), fill=(255, 255, 255, 25))
        xd.line((0, i * S / 8, S, i * S / 8), fill=(255, 255, 255, 25))
    xd.rounded_rectangle((1, 1, S - 2, S - 2), 24, outline=PINK + (255,), width=4)
    f = font(20)
    xd.text((14, S - 14), "DEEP", fill=CYAN, font=f, anchor="ls")
    xd.text((S - 14, S - 14), "TINY", fill=PINK, font=f, anchor="rs")
    xd.text((S // 2, 14), "BREATHY", fill=WHITE, font=f, anchor="mt")
    xd.text((S // 2, S - 14), "PURE", fill=WHITE, font=f, anchor="mb")
    xy.save(os.path.join(out, "xy_field.png"))
    star = Image.new("RGBA", (56, 56), (0, 0, 0, 0))
    sd = ImageDraw.Draw(star)
    pts = []
    for k in range(10):
        a = math.pi / 2 + k * math.pi / 5
        r = 26 if k % 2 == 0 else 11
        pts.append((28 + r * math.cos(a), 28 - r * math.sin(a)))
    sd.polygon(pts, fill=(255, 255, 255, 255), outline=PINK + (255,))
    star.save(os.path.join(out, "star.png"))

# ---------------------------------------------------------------- PERFORM page

def perform_tab(params):
    by_name = {p["name"]: p["index"] for p in params}
    P = lambda name: "Parameter %d" % by_name[name]
    comps = [image("bg", "perform_bg.png", 0, 0, 1280, 628),
             label_value("lyric", P("Lyric"), 24, 78, 690, 50, 36, "ffffffff", "left verticallyCentred"),
             label_value("phrase", P("Phrase"), 24, 128, 690, 34, 20, "ff3cf0ff", "left verticallyCentred")]
    for i in range(4):
        data = O(("version", 2), ("onImage", "mode%d_on.png" % i), ("offImage", "mode%d_off.png" % i), ("buttonId", i), ("numButtonsInGroup", 4),
                 ("handleName", P("Mode")), ("gestureBehaviour", "Instant"))
        comps.append(entry("mode %d" % i, "Button", data, bounds(16 + i * 176, 170, 170, 76)))
    for i in range(6):
        data = O(("version", 2), ("onImage", "voice%d_on.png" % i), ("offImage", "voice%d_off.png" % i), ("buttonId", i), ("numButtonsInGroup", 6),
                 ("handleName", P("Voice")), ("gestureBehaviour", "Instant"))
        comps.append(entry("voice %d" % i, "Button", data, bounds(16 + (i % 3) * 234, 256 + (i // 3) * 72, 226, 68)))
    for i, (name, cap, c) in enumerate(MACROS):
        x = 16 + i * 176
        comps.append(image("macro bg %d" % i, "macro_%s.png" % cap.lower(), x, 412, 170, 120))
        comps.append(label_value("macro %d" % i, P(name), x, 452, 170, 50, 30, "ffffffff"))
    comps.append(label_text("hint", "Q-Links 1-4 = macros", 20, 540, 690, 30, 18, "ffffc8f5"))
    comps.append(image("xy field", "xy_field.png", 748, 74, 500, 500))
    comps.append(entry("xy", "XYPad", O(("version", 1), ("xPositionHandle", P("Formant")), ("yPositionHandle", P("Breath")), ("image", "star.png")),
                       bounds(748, 74, 500, 500)))
    comps.append(label_text("xy caption", "X  Formant     Y  Breath", 748, 580, 500, 30, 18, "ffffc8f5", "horizontallyCentred verticallyCentred"))
    root = O(("version", 2), ("actions", []),
             ("backgroundData", O(("version", 1), ("focussed", O(("version", 1), ("colour", "ff1e0832"), ("image", ""))),
                                  ("unfocussed", O(("version", 1), ("colour", "ff1e0832"), ("image", ""))))),
             ("ignoreMousePresses", False), ("disableCoarseDataWheel", False), ("componentsData", comps))
    return O(("version", 1), ("tabName", "PERFORM"), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
             ("componentDefinition", root), ("qlinkBoundsData", []))

# ---------------------------------------------------------------- ui.json for gen_ui

def control(p):
    if p["kind"] == "bool":
        return {"param": p["name"], "widget": "switch"}
    c = {"param": p["name"], "widget": "knob"}
    if p["kind"] == "choice":
        c["overlay"] = "menu"
    if p["name"] == "Formant":
        c["polarity"] = "bipolar"
    return c


def make_ui(params):
    by = {p["name"]: p for p in params}
    pages = [
        ("VOICE", ["Mode", "Phrase", "Voice", "Formant", "Breath", "Vibrato", "Vib Rate", "Glide", "Attack", "Release", "Consonants", "Unison", "Detune", "Choir Vowel", "Output"]),
        ("CHOP", ["Chop Pattern", "Chop Rate", "Chop Gate", "Chop Pitch", "Mode", "Phrase", "Voice", "Glide"]),
        ("FX", ["Drive", "Crush", "Filter", "Cutoff", "Reso", "Chorus", "Delay", "Delay Time", "Delay Fdbk", "Reverb", "Reverb Size", "Output"]),
        ("MACRO", ["Breath Macro", "Robot Macro", "Space Macro", "Glitter Macro", "Formant", "Breath", "Vibrato", "Output"]),
    ]
    return {"kit": {"theme": "mpc-red", "accent": "ffff3cc8"}, "qlinkGroups": "rows",
            "pages": [{"name": n, "controls": [control(by[c]) for c in cs]} for n, cs in pages],
            "style": {"background": "ff1e0832", "text": "fffff0fb", "muted": "ffc89be6"}}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sdk", required=True, help="path to the MPC plugin builder SDK")
    ap.add_argument("--basic", action="store_true", help="skip the PERFORM page (fallback if the MPC rejects it)")
    ap.add_argument("--out", default=os.path.join(PROJECT, "skins"), help="destination folder (default: skins/)")
    args = ap.parse_args()
    params_path = os.path.join(PROJECT, "build", "params.json")
    if not os.path.exists(params_path):
        sys.exit("build/params.json not found: run  python tools/build.py <project> --target native  first")
    data = json.load(open(params_path))
    for p in data["params"]:
        if p["name"] in DYNAMIC:
            p["kind"], p["choices"] = "int", []
    params = data["params"]
    tmp = tempfile.mkdtemp()
    patched = os.path.join(tmp, "params.json"); json.dump(data, open(patched, "w"))
    ui_path = os.path.join(tmp, "ui.json"); json.dump(make_ui(params), open(ui_path, "w"), indent=1)
    shutil.copy(ui_path, os.path.join(PROJECT, "ui.json"))
    out = os.path.join(tmp, "skins")
    subprocess.check_call([sys.executable, os.path.join(args.sdk, "tools", "gen_ui.py"), "--params", patched,
                           "--ui", ui_path, "--out", out, "--kit-cache", os.path.join(tmp, "kit")])
    tui_path, ql_path = os.path.join(out, "TUI.json"), os.path.join(out, "Q-Links.json")
    tui = load_pairs(tui_path)
    tabs = get(get(tui, "pageData"), "tabs")
    names = [get(t, "tabName") for t in tabs]
    if not args.basic:
        tabs.insert(0, perform_tab(params))
    for t in tabs:
        key, sub = FN[get(t, "tabName")]
        setk(t, "fnKeyIndex", key - (1 if args.basic else 0))
        setk(t, "fnKeySubIndex", sub)
    open(tui_path, "w").write(dump_pairs(tui) + "\n")
    by_name = {p["name"]: p["index"] for p in params}
    ql = load_pairs(ql_path)
    mapping = get(get(ql, "Screen Mode Q-Links"), "map")
    for m in mapping:
        key, sub = FN[names[get(m, "Tab") - 1]]
        setk(m, "Tab", key + 1 - (1 if args.basic else 0))
        setk(m, "SubTab", sub + 1)
    if not args.basic:
        order = ["Breath Macro", "Robot Macro", "Space Macro", "Glitter Macro", "Phrase", "Mode", "Voice", "Formant",
                 "Breath", "Vibrato", "Glide", "Unison", "Chop Pattern", "Chop Rate", "Reverb", "Output"]
        qlinks = O(*[("Q-Link %d" % (i + 1), by_name[order[i]]) for i in range(16)])
        mapping.insert(0, O(("Tab", 1), ("SubTab", 1), ("Bank Direction", "RowTopDown"), ("Q-Links", qlinks)))
    open(ql_path, "w").write(dump_pairs(ql) + "\n")
    if not args.basic:
        make_images(out)
    dest = os.path.abspath(args.out)
    if os.path.exists(dest):
        shutil.rmtree(dest)
    shutil.copytree(out, dest)
    shutil.rmtree(tmp)
    print("skins written to", dest)


if __name__ == "__main__":
    main()
