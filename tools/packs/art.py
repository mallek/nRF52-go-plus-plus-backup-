#!/usr/bin/env python3
"""Art for a pack: placeholder shapes, sprite sheets, or the pmd source.

load_art(pack, cache_dir) returns the packed sprites of every creature. The pmd source
reads the folder layout of a sprite server (AnimData.xml plus sheets per creature). That
art is never committed: the cache is gitignored.
"""

import io
import os
import urllib.request
import xml.etree.ElementTree as ET

from PIL import Image

try:
    from table import _creature_error
except ImportError:
    from .table import _creature_error

TICK_MS = 1000 / 60            # one tick of the sheets' durations
ALPHA_CUTOFF = 128
MAX_COLORS = 15

# In the order of PpStageAnim in the firmware, and the sheet row each one uses.
ANIM_NAMES = ["Idle", "Hop", "Sleep", "Eat", "Walk"]
ANIM_ROW = {"Idle": 0, "Hop": 0, "Sleep": 0, "Eat": 0, "Walk": 2}


def rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def ticks_to_ms(ticks):
    return int(round(ticks * TICK_MS))


def _flat(im):
    getter = getattr(im, "get_flattened_data", None)
    return list(getter() if getter else im.getdata())


# ---------------------------------------------------------------- AnimData

def parse_anim_data(xml_text):
    """Returns {name: {"w", "h", "ticks", "sheet"}}. CopyOf is resolved: size and
    ticks come from the animation it names, and "sheet" is that animation's name."""
    root = ET.fromstring(xml_text)
    raw = {}
    for anim in root.iter("Anim"):
        name = (anim.findtext("Name") or "").strip()
        if not name:
            continue
        copy = (anim.findtext("CopyOf") or "").strip()
        if copy:
            raw[name] = {"copy": copy}
        else:
            ticks = [int(d.text) for d in anim.iter("Duration")]
            raw[name] = {
                "w": int(anim.findtext("FrameWidth")),
                "h": int(anim.findtext("FrameHeight")),
                "ticks": ticks,
                "sheet": name,
            }
    out = {}
    for name in raw:
        cur = name
        for _ in range(8):
            if "copy" not in raw.get(cur, {}):
                break
            cur = raw[cur]["copy"]
        entry = raw.get(cur)
        if entry is None or "copy" in entry:
            continue
        out[name] = {"w": entry["w"], "h": entry["h"], "ticks": list(entry["ticks"]), "sheet": cur}
    return out


def slice_frames(sheet, frame_w, frame_h, row):
    """The frames of one row of a sheet, left to right. A sheet without that row uses row 0."""
    sheet = sheet.convert("RGBA")
    rows = max(1, sheet.height // frame_h)
    if row >= rows:
        row = 0
    count = sheet.width // frame_w
    return [sheet.crop((i * frame_w, row * frame_h, (i + 1) * frame_w, (row + 1) * frame_h))
            for i in range(count)]


# ----------------------------------------------------------------- palette

def _opaque(img):
    """Yields (x, y, rgb) of the opaque pixels."""
    img = img.convert("RGBA")
    pix = _flat(img)
    w = img.width
    for i, p in enumerate(pix):
        if p[3] >= ALPHA_CUTOFF:
            yield i % w, i // w, p[:3]


def _palette_map(images):
    """Returns (palette, lookup): palette[0] is None (transparent), then at most 15 colors
    in first-seen order; lookup maps every opaque color to its index."""
    distinct = []
    seen = set()
    for img in images:
        for _x, _y, c in _opaque(img):
            if c not in seen:
                seen.add(c)
                distinct.append(c)
    if len(distinct) <= MAX_COLORS:
        return [None] + distinct, {c: i + 1 for i, c in enumerate(distinct)}
    print("  reducing %d colors to %d" % (len(distinct), MAX_COLORS))
    strip = Image.new("RGB", (len(distinct), 1))
    for i, c in enumerate(distinct):
        strip.putpixel((i, 0), c)
    q = strip.quantize(colors=MAX_COLORS, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    qpal = q.getpalette()
    used = sorted(set(_flat(q)))
    remap = {p: i + 1 for i, p in enumerate(used)}
    colors = [tuple(qpal[p * 3:p * 3 + 3]) for p in used]
    lookup = {c: remap[q.getpixel((i, 0))] for i, c in enumerate(distinct)}
    return [None] + colors, lookup


def build_palette(images):
    """One shared palette for a set of images: [None] plus at most 15 RGB tuples."""
    return _palette_map(images)[0]


def _lookup_for(palette, images):
    """Index lookup for pack_animation when only a palette was given: exact match, else nearest."""
    exact = {c: i for i, c in enumerate(palette) if c is not None}
    lookup = dict(exact)
    for img in images:
        for _x, _y, c in _opaque(img):
            if c not in lookup:
                best = min(exact, key=lambda k: sum((k[j] - c[j]) ** 2 for j in range(3)))
                lookup[c] = exact[best]
    return lookup


# --------------------------------------------------------------- animation

def pack_animation(frames, palette=None):
    """Crops all frames to the union of their drawn pixels and indexes them.
    Returns {"w", "h", "origin_x", "baseline", "frames": [rows of palette indices]}.
    origin_x: columns from the crop's left edge to the frame's centre.
    baseline: rows from the crop's top to the lowest drawn row plus one."""
    frames = [f.convert("RGBA") for f in frames]
    if palette is None:
        palette, lookup = _palette_map(frames)
    else:
        lookup = _lookup_for(palette, frames)
    left = top = None
    right = bottom = None
    for f in frames:
        for x, y, _c in _opaque(f):
            left = x if left is None else min(left, x)
            right = x if right is None else max(right, x)
            top = y if top is None else min(top, y)
            bottom = y if bottom is None else max(bottom, y)
    if left is None:
        return {"w": 1, "h": 1, "origin_x": 0, "baseline": 1, "frames": [[[0]] for _ in frames]}
    w = right - left + 1
    h = bottom - top + 1
    out = []
    for f in frames:
        grid = [[0] * w for _ in range(h)]
        for x, y, c in _opaque(f):
            grid[y - top][x - left] = lookup[c]
        out.append(grid)
    return {
        "w": w,
        "h": h,
        "origin_x": frames[0].width // 2 - left,
        "baseline": bottom + 1 - top,
        "frames": out,
    }


def same_indices(a, b):
    """True when two {name: pack or None} maps have identical pixel indices everywhere."""
    for name in set(a) | set(b):
        pa, pb = a.get(name), b.get(name)
        if (pa is None) != (pb is None):
            return False
        if pa is None:
            continue
        if (pa["w"], pa["h"], pa["origin_x"], pa["baseline"]) != (pb["w"], pb["h"], pb["origin_x"], pb["baseline"]):
            return False
        if pa["frames"] != pb["frames"]:
            return False
    return True


def build_sprite(raw):
    """raw: {"dex", "shiny", "frames": {name: [images] or None}, "ms": {name: [ms] or None}}.
    Returns {"dex", "shiny", "palette": 16 RGB565, "anim": {name: pack with "ms", or None},
    "shares": False}."""
    all_images = []
    for name in ANIM_NAMES:
        if raw["frames"].get(name):
            all_images.extend(raw["frames"][name])
    palette, lookup = _palette_map(all_images)
    anims = {}
    for name in ANIM_NAMES:
        imgs = raw["frames"].get(name)
        if not imgs:
            anims[name] = None
            continue
        pack = pack_animation(imgs, palette=palette)
        ms = list(raw["ms"][name])
        while len(ms) < len(imgs):
            ms.append(ms[-1] if ms else 100)
        pack["ms"] = ms[:len(imgs)]
        anims[name] = pack
    pal565 = [0] + [rgb565(*c) for c in palette[1:]]
    pal565 += [0] * (16 - len(pal565))
    return {"dex": raw["dex"], "shiny": raw["shiny"], "palette": pal565, "anim": anims, "shares": False}


def link_shiny(normal, shiny):
    """Marks the shiny as sharing the normal's pixel arrays when every index matches."""
    shiny["shares"] = same_indices(normal["anim"], shiny["anim"])
    return shiny["shares"]


# ------------------------------------------------------------------ shapes

def _shape_color(cid, shiny):
    hue = (cid * 47) % 256
    base = ((hue * 3) % 200 + 40, (hue * 5) % 200 + 40, (hue * 7) % 200 + 40)
    if shiny:
        base = (255 - base[0] // 2, 255 - base[1] // 2, 80 + base[2] // 4)
    return base + (255,)


def _ellipse(color, w, h, cx, cy, rx, ry):
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    for y in range(h):
        for x in range(w):
            ex = (x + 0.5 - cx) / rx
            ey = (y + 0.5 - cy) / ry
            if ex * ex + ey * ey <= 1.0:
                img.putpixel((x, y), color)
    return img


def shape_sprite(creature_id, shiny, anims, px):
    """A packed placeholder sprite: a circle that squashes, hops, lies flat, bobs and leans.
    The canvas is px wide and px * 5 // 4 high; px = 32 is the original 32 x 40 art.
    Only the animations named in anims (ANIM_NAMES spelling) are made."""
    w = px
    h = px * 5 // 4
    k = px / 32.0
    c = _shape_color(creature_id, shiny)
    ground = 36.0 * k

    def ell(cx, cy, rx, ry):
        return _ellipse(c, w, h, cx * k, cy, rx * k, ry * k)

    def at(v):
        return ground - v * k

    all_frames = {
        "Idle": [ell(16, at(11), 11, 11), ell(16, at(9), 12, 9)],
        "Hop": [ell(16, at(11 + lift), 11, 11) for lift in (0, 8, 14, 6)],
        "Sleep": [ell(16, at(6), 13, 6), ell(16, at(7), 13, 7)],
        "Eat": [ell(16, at(11), 11, 11), ell(16, at(8), 11, 8)],
        "Walk": [ell(14, at(11), 11, 11), ell(18, at(11), 11, 11)],
    }
    all_ms = {"Idle": [500, 500], "Hop": [120, 120, 120, 120], "Sleep": [900, 900],
              "Eat": [250, 250], "Walk": [200, 200]}
    frames = {n: (all_frames[n] if n in anims else None) for n in ANIM_NAMES}
    ms = {n: (all_ms[n] if n in anims else None) for n in ANIM_NAMES}
    return build_sprite({"dex": creature_id, "shiny": shiny, "frames": frames, "ms": ms})


# ------------------------------------------------------------------ sizes

def _pack_bytes(anim):
    stride = (anim["w"] + 1) // 2
    out = bytearray()
    for grid in anim["frames"]:
        for row in grid:
            line = bytearray(stride)
            for x, idx in enumerate(row):
                line[x // 2] |= (idx << 4) if x % 2 == 0 else idx
            out.extend(line)
    return list(out)


def _anim_bytes(anim):
    return 2 * len(anim["frames"]) + len(_pack_bytes(anim))


def sprite_bytes(sprite):
    """Palette plus every animation the sprite stores itself (a sharing shiny: palette only)."""
    total = 32
    if sprite.get("shares"):
        return total
    for anim in sprite["anim"].values():
        if anim is not None:
            total += _anim_bytes(anim)
    return total


def idle_bytes(sprite):
    """The palette plus the Idle animation alone."""
    total = 32
    anim = sprite["anim"].get("Idle")
    if anim is not None and not sprite.get("shares"):
        total += _anim_bytes(anim)
    return total


# ---------------------------------------------------------------- download

def _fetch(url):
    with urllib.request.urlopen(url, timeout=20) as r:
        return r.read()


def _cached(cache_dir, sub, filename, url, fetch):
    """Bytes of a file from the cache, downloading it into the cache first when missing.
    With no cache folder the file is fetched every time."""
    if cache_dir is None:
        return fetch(url)
    path = os.path.join(cache_dir, "pmd", sub, filename)
    if os.path.exists(path):
        with open(path, "rb") as f:
            return f.read()
    data = fetch(url)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)
    return data


def load_raw_sprite(creature_id, number, shiny, base_url, cache_dir, fetch=_fetch):
    """Frames and times of every animation of one creature and variant, or None when its
    AnimData cannot be had. An animation that is absent or fails leaves None and prints a line.
    number is the creature's folder number under base_url."""
    num4 = "%04d" % number
    sub = num4 + ("/shiny" if shiny else "")
    url_dir = base_url + num4 + ("/0000/0001/" if shiny else "/")
    label = "creature %d%s" % (creature_id, " shiny" if shiny else "")
    try:
        data = _cached(cache_dir, sub, "AnimData.xml", url_dir + "AnimData.xml", fetch)
        info = parse_anim_data(data.decode("utf-8"))
    except Exception as e:
        print("failed: %s AnimData (%s)" % (label, e))
        return None
    frames = {}
    ms = {}
    for name in ANIM_NAMES:
        frames[name] = None
        ms[name] = None
        meta = info.get(name)
        if meta is None:
            print("missing: %s has no %s" % (label, name))
            continue
        fname = "%s-Anim.png" % meta["sheet"]
        try:
            png = _cached(cache_dir, sub, fname, url_dir + fname, fetch)
            with Image.open(io.BytesIO(png)) as im:
                im.load()
                got = slice_frames(im, meta["w"], meta["h"], ANIM_ROW[name])
        except Exception as e:
            print("failed: %s %s (%s)" % (label, fname, e))
            continue
        if not got:
            print("failed: %s %s (no frames)" % (label, fname))
            continue
        times = [ticks_to_ms(t) for t in meta["ticks"]] or [100]
        frames[name] = got
        ms[name] = times
    return {"dex": creature_id, "shiny": shiny, "frames": frames, "ms": ms}


# ------------------------------------------------------------------ sheets

def _anim_name(lower, pack, creature):
    for n in ANIM_NAMES:
        if n.lower() == lower:
            return n
    raise _creature_error(pack.id, creature.id, creature.name, "unknown animation %s" % lower)


def _raw_from_sheets(pack, creature, entries, shiny):
    frames = {n: None for n in ANIM_NAMES}
    ms = {n: None for n in ANIM_NAMES}
    for key, entry in entries.items():
        name = _anim_name(key, pack, creature)
        rel = entry["file"]
        path = os.path.join(pack.folder, rel)
        if not os.path.isfile(path):
            raise _creature_error(pack.id, creature.id, creature.name, "sheet not found: %s" % rel)
        fw = entry["frame_w"]
        fh = entry["frame_h"]
        if fw > 255 or fh > 255:
            raise _creature_error(pack.id, creature.id, creature.name,
                                  "frame is larger than 255 pixels")
        with Image.open(path) as im:
            im.load()
            got = slice_frames(im, fw, fh, entry.get("row", 0))
        if len(got) > 255:
            raise _creature_error(pack.id, creature.id, creature.name, "more than 255 frames")
        if not got:
            continue
        frames[name] = got
        ms[name] = list(entry.get("ms") or [100])
    return {"dex": creature.id, "shiny": shiny, "frames": frames, "ms": ms}


# -------------------------------------------------------------------- load

def _check_frames(pack, creature, raw):
    for name in ANIM_NAMES:
        got = raw["frames"].get(name)
        if not got:
            continue
        if got[0].width > 255 or got[0].height > 255:
            raise _creature_error(pack.id, creature.id, creature.name,
                                  "frame is larger than 255 pixels")
        if len(got) > 255:
            raise _creature_error(pack.id, creature.id, creature.name, "more than 255 frames")


def _build(pack, creature, raw):
    if raw is None or not raw["frames"].get("Idle"):
        raise _creature_error(pack.id, creature.id, creature.name, "has no idle art")
    _check_frames(pack, creature, raw)
    return build_sprite(raw)


def _shapes_pair(pack, creature):
    art = creature.art
    names = [_anim_name(a, pack, creature) for a in art.get("anims", [a.lower() for a in ANIM_NAMES])]
    if "Idle" not in names:
        raise _creature_error(pack.id, creature.id, creature.name, "has no idle art")
    px = art.get("px", 32)
    normal = shape_sprite(creature.id, False, names, px)
    shiny = None
    if art.get("shiny", True):
        shiny = shape_sprite(creature.id, True, names, px)
    return normal, shiny


def _sheets_pair(pack, creature):
    art = creature.art
    sheets = art.get("sheets") or {}
    for key in list(sheets) + list(art.get("shiny_sheets") or {}):
        _anim_name(key, pack, creature)
    if "idle" not in sheets:
        raise _creature_error(pack.id, creature.id, creature.name, "has no idle art")
    normal = _build(pack, creature, _raw_from_sheets(pack, creature, sheets, False))
    shiny = None
    shiny_sheets = art.get("shiny_sheets")
    if shiny_sheets:
        shiny = _build(pack, creature, _raw_from_sheets(pack, creature, shiny_sheets, True))
    return normal, shiny


def _pmd_pair(pack, creature, cache_dir, fetch):
    number = creature.art.get("pmd")
    base_url = pack.art.get("base_url", "")
    raw = load_raw_sprite(creature.id, number, False, base_url, cache_dir, fetch)
    normal = _build(pack, creature, raw)
    shiny = None
    if pack.art.get("shiny", False):
        raw = load_raw_sprite(creature.id, number, True, base_url, cache_dir, fetch)
        if raw is not None and raw["frames"].get("Idle"):
            shiny = _build(pack, creature, raw)
        else:
            print("left out: creature %d shiny has no Idle" % creature.id)
    return normal, shiny


def load_art(pack, cache_dir, fetch=_fetch):
    """creature id -> {"normal": sprite, "shiny": sprite or None}, shiny linked to normal."""
    out = {}
    if pack.source == "roster":
        return out          # a roster has no pictures of its own
    for creature in pack.creatures:
        if pack.source == "shapes":
            normal, shiny = _shapes_pair(pack, creature)
        elif pack.source == "sheets":
            normal, shiny = _sheets_pair(pack, creature)
        else:
            normal, shiny = _pmd_pair(pack, creature, cache_dir, fetch)
        if shiny is not None:
            link_shiny(normal, shiny)
        out[creature.id] = {"normal": normal, "shiny": shiny}
    return out
