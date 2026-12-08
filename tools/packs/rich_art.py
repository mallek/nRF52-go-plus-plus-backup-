#!/usr/bin/env python3
"""Build rich art files for the SD card: one per creature, one more for its shiny.

python tools/packs/rich_art.py --out <card folder> --sprites <folder> --all
python tools/packs/rich_art.py --out <card folder> [--sprites <folder>] [--cache tools/packs/cache] <pack folder>

A rich art file holds a creature's animations as they were drawn, by name, in every
facing the sheet has. What each animation is for and how it is timed is decided in the
firmware (pp_gachi_roles.cpp), not here, so a card stays good while the game is tuned.
The device copies the active pet's file to its flash chip and plays from there. The pack
itself still goes into the firmware (build_packs.py): it carries the creature table, the
plain five animations every screen can fall back on, and for each creature the number of
its art in the set.

--sprites names a local copy of the sprite folder (laid out as <number>/AnimData.xml,
<number>/<Name>-Anim.png, and the shiny under <number>/0000/0001/). With a pack folder
and no --sprites the files are fetched through the cache, as build_packs.py does.
--all builds every number found in --sprites. --only 4,25 builds just those.

Output: <out>/PGACHI/<SET>/<number, four digits>.PGA, with S before the dot for the
shiny (0025.PGA, 0025S.PGA). Copy the PGACHI folder to the root of the card.

The art may have its own licence. A card made from art that may not be shared must not be
shared either.
"""

import argparse
import io
import multiprocessing
import os
import struct
import sys
import zlib

from PIL import Image

try:
    from art import ALPHA_CUTOFF, MAX_COLORS, _cached, _fetch, parse_anim_data, rgb565, ticks_to_ms
    from table import PackError, load_pack
except ImportError:
    from .art import ALPHA_CUTOFF, MAX_COLORS, _cached, _fetch, parse_anim_data, rgb565, ticks_to_ms
    from .table import PackError, load_pack

# Limits of the file format and of the firmware's buffers (pp_gachi_art.h, pp_gachi_rich.h).
MAGIC = b"PGAR"
MAJOR, MINOR = 2, 0
HEADER_SIZE = 64
ANIM_REC = 32
MAX_ANIMS = 48
MAX_FRAMES = 32
MAX_FACING_BYTES = 16384
MAX_FILE = 1024 * 1024
NAME_MAX = 16
SET_MAX = 8
DEFAULT_SET = "pmd"

# When a creature has more animations than a file holds, these go in first: the ones the
# firmware has a use for today (the names in pp_gachi_roles.cpp).
FIRST = ["Idle", "Walk", "Hop", "Sleep", "EventSleep", "Eat", "LookUp", "Nod", "DeepBreath", "Pose",
         "Rotate", "Charge", "Withdraw", "Sit", "Laying", "Tumble", "TumbleBack", "Dance", "Float",
         "LeapForth", "Cringe", "Trip", "LostBalance", "Pain", "Hurt", "Faint", "HitGround", "Shake", "Wake"]


# ------------------------------------------------------------------ reading

class Sheets:
    """The files of one creature and variant, from a local folder or through the cache."""

    def __init__(self, number, shiny, sprites, base_url="", cache_dir=None, fetch=_fetch):
        self.num4 = "%04d" % number
        self.shiny = shiny
        self.sprites = sprites
        self.base_url = base_url
        self.cache_dir = cache_dir
        self.fetch = fetch

    def read(self, filename):
        if self.sprites:
            parts = [self.sprites, self.num4] + (["0000", "0001"] if self.shiny else []) + [filename]
            with open(os.path.join(*parts), "rb") as f:
                return f.read()
        sub = self.num4 + ("/shiny" if self.shiny else "")
        url = self.base_url + self.num4 + ("/0000/0001/" if self.shiny else "/") + filename
        return _cached(self.cache_dir, sub, filename, url, self.fetch)


def _mask(img):
    return img.getchannel("A").point(lambda v: 255 if v >= ALPHA_CUTOFF else 0)


def _fit(mask, w, h, frames, rows):
    """The crop for `rows` facings of a sheet's mask: (box, gaps) or None when nothing is
    drawn. box is the union of the drawn pixels of every cell, in cell coordinates; gaps
    is, per facing and frame, the empty rows between the frame's lowest pixel and the
    crop's bottom."""
    boxes = [[mask.crop((f * w, r * h, (f + 1) * w, (r + 1) * h)).getbbox() for f in range(frames)]
             for r in range(rows)]
    drawn = [b for row in boxes for b in row if b is not None]
    if not drawn:
        return None
    box = (min(b[0] for b in drawn), min(b[1] for b in drawn), max(b[2] for b in drawn), max(b[3] for b in drawn))
    gaps = [[0 if b is None else box[3] - b[3] for b in row] for row in boxes]
    return box, gaps


def load_animations(sheets):
    """(kept, dropped). kept: a list of {"name", "sheet", "ms", "facings", "frames", "box",
    "gaps", "w", "h", "origin_x", "cell": (w, h)} for the animations that fit the format;
    an animation that is a copy of another keeps its own name and points at the same
    sheet. dropped: [(name, why)]. The sheets themselves come back in a dict by name."""
    info = parse_anim_data(sheets.read("AnimData.xml").decode("utf-8"))
    order = [n for n in FIRST if n in info] + [n for n in info if n not in FIRST]
    opened = {}
    fits = {}
    kept = []
    dropped = []
    for name in order:
        meta = info[name]
        sheet_name = meta["sheet"]
        if len(name) > NAME_MAX:
            dropped.append((name, "name too long"))
            continue
        if sheet_name != name and name not in FIRST:
            continue    # a copy the firmware has no use for: its sheet is in under its own name
        if sheet_name not in opened:
            try:
                with Image.open(io.BytesIO(sheets.read("%s-Anim.png" % sheet_name))) as im:
                    opened[sheet_name] = im.convert("RGBA")
            except Exception as e:
                opened[sheet_name] = None
                dropped.append((name, "no sheet (%s)" % e))
                continue
        sheet = opened[sheet_name]
        if sheet is None:
            continue
        w, h = meta["w"], meta["h"]
        frames = sheet.width // w
        rows = sheet.height // h
        if frames == 0 or rows == 0:
            dropped.append((name, "empty sheet"))
            continue
        if frames > MAX_FRAMES:
            dropped.append((name, "%d frames (limit %d)" % (frames, MAX_FRAMES)))
            continue
        if sheet_name not in fits:
            fits[sheet_name] = _choose(_mask(sheet), w, h, frames, rows)
        fit = fits[sheet_name]
        if isinstance(fit, str):
            dropped.append((name, fit))
            continue
        facings, box, gaps = fit
        ms = [ticks_to_ms(t) for t in meta["ticks"]][:frames] or [100]
        while len(ms) < frames:
            ms.append(ms[-1])
        kept.append({"name": name, "sheet": sheet_name, "ms": ms, "facings": facings, "frames": frames,
                     "box": box, "gaps": gaps, "w": box[2] - box[0], "h": box[3] - box[1],
                     "origin_x": w // 2 - box[0], "cell": (w, h)})
    if len(kept) > MAX_ANIMS:
        for k in kept[MAX_ANIMS:]:
            dropped.append((k["name"], "more than %d animations" % MAX_ANIMS))
        kept = kept[:MAX_ANIMS]
    return kept, dropped, opened


def _choose(mask, w, h, frames, rows):
    """All eight facings when they fit the firmware's buffer, else the first alone, else
    the reason it is left out."""
    why = "nothing drawn"
    for facings in ([8, 1] if rows >= 8 else [1]):
        fit = _fit(mask, w, h, frames, facings)
        if fit is None:
            continue
        box, gaps = fit
        cw, ch = box[2] - box[0], box[3] - box[1]
        origin_x = w // 2 - box[0]
        size = ch * ((cw + 1) // 2) * frames
        if cw > 255 or ch > 255 or not -128 <= origin_x <= 127:
            why = "too large for the format"
        elif size > MAX_FACING_BYTES:
            why = "%d bytes a facing (limit %d)" % (size, MAX_FACING_BYTES)
        else:
            return facings, box, gaps
    return why


# ------------------------------------------------------------------ packing

def palette_for(sheets):
    """([None] + at most 15 RGB colors, lookup from every opaque color to its index)."""
    seen = {}
    for img in sheets:
        for _n, c in img.getcolors(maxcolors=img.width * img.height + 1) or []:
            if c[3] >= ALPHA_CUTOFF and c[:3] not in seen:
                seen[c[:3]] = len(seen)
    distinct = list(seen)
    if len(distinct) <= MAX_COLORS:
        return [None] + distinct, {c: i + 1 for i, c in enumerate(distinct)}
    strip = Image.new("RGB", (len(distinct), 1))
    strip.putdata(distinct)
    q = strip.quantize(colors=MAX_COLORS, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    qpal = q.getpalette()
    qdata = q.tobytes()
    used = sorted(set(qdata))
    remap = {p: i + 1 for i, p in enumerate(used)}
    colors = [tuple(qpal[p * 3:p * 3 + 3]) for p in used]
    return [None] + colors, {c: remap[qdata[i]] for i, c in enumerate(distinct)}


def index_sheet(sheet, lookup):
    """The sheet as an L image of palette indices; 0 where it is transparent."""
    table = {}
    for _n, c in sheet.getcolors(maxcolors=sheet.width * sheet.height + 1) or []:
        key = c[0] | (c[1] << 8) | (c[2] << 16) | (c[3] << 24)
        table[key] = lookup[c[:3]] if c[3] >= ALPHA_CUTOFF else 0
    words = memoryview(sheet.tobytes()).cast("I")
    if sys.byteorder != "little":
        words = [int.from_bytes(struct.pack("=I", v), "little") for v in words]
    return Image.frombytes("L", sheet.size, bytes(map(table.__getitem__, words)))


def pack_cell(indexed, box):
    """One frame of an indexed sheet (box in sheet coordinates) as rows of 4 bits a pixel,
    high nibble first, rows padded to a byte."""
    w = box[2] - box[0]
    if w % 2:
        box = (box[0], box[1], box[2] + 1, box[3])
        cell = indexed.crop(box)
        cell.paste(0, (w, 0, w + 1, cell.height))    # the pad column may hold a neighbour's pixel
    else:
        cell = indexed.crop(box)
    raw = cell.tobytes()
    n = len(raw) // 2
    hi = int.from_bytes(raw[0::2], "big")
    lo = int.from_bytes(raw[1::2], "big")
    return ((hi << 4) | lo).to_bytes(n, "big")


def write_file(art_set, number, shiny, kept, sheets):
    """The bytes of one .pga file."""
    if not kept:
        raise PackError("number %d has no usable animation" % number)
    used = []
    for k in kept:
        if k["sheet"] not in used:
            used.append(k["sheet"])
    palette, lookup = palette_for([sheets[n] for n in used])
    indexed = {n: index_sheet(sheets[n], lookup) for n in used}

    head = bytearray(HEADER_SIZE + ANIM_REC * len(kept))
    head[0:4] = MAGIC
    struct.pack_into("<HH", head, 4, MAJOR, MINOR)
    sid = art_set.encode("ascii")[:SET_MAX]
    head[16:16 + len(sid)] = sid
    struct.pack_into("<HBB", head, 24, number, 1 if shiny else 0, len(kept))
    for i in range(16):
        c = palette[i] if i < len(palette) else None
        struct.pack_into("<H", head, 32 + 2 * i, 0 if c is None else rgb565(*c))
    body = bytearray()
    base = len(head)
    pixels_at = {}
    for n, k in enumerate(kept):
        rec = HEADER_SIZE + ANIM_REC * n
        name = k["name"].encode("ascii")
        head[rec:rec + len(name)] = name
        struct.pack_into("<BBBBbBH", head, rec + 16, k["facings"], k["frames"], k["w"], k["h"],
                         k["origin_x"], min(255, k["h"]), 0)
        struct.pack_into("<I", head, rec + 24, base + len(body))
        for ms in k["ms"]:
            body += struct.pack("<H", max(1, min(65535, ms)))
        for row in k["gaps"][:k["facings"]]:
            body += bytes(min(255, g) for g in row)
        # A copy shares its sheet's pixels.
        if k["sheet"] not in pixels_at:
            pixels_at[k["sheet"]] = base + len(body)
            cw, ch = k["cell"]
            x0, y0, x1, y1 = k["box"]
            for r in range(k["facings"]):
                for f in range(k["frames"]):
                    body += pack_cell(indexed[k["sheet"]], (f * cw + x0, r * ch + y0, f * cw + x1, r * ch + y1))
        struct.pack_into("<I", head, rec + 28, pixels_at[k["sheet"]])
    data = head + body
    if len(data) > MAX_FILE:
        raise PackError("number %d: the file is %d bytes (limit %d)" % (number, len(data), MAX_FILE))
    struct.pack_into("<I", data, 8, len(data))
    struct.pack_into("<I", data, 12, zlib.crc32(bytes(data)))
    return bytes(data)


def read_file(data):
    """Parses a .pga file for tests and reports. Raises ValueError on a bad file."""
    if len(data) < HEADER_SIZE or data[:4] != MAGIC:
        raise ValueError("not a rich art file")
    major, _minor, length, crc = struct.unpack_from("<HHII", data, 4)
    if major != MAJOR or length != len(data):
        raise ValueError("wrong version or length")
    if zlib.crc32(data[:12] + b"\0\0\0\0" + data[16:]) != crc:
        raise ValueError("checksum mismatch")
    number, shiny, count = struct.unpack_from("<HBB", data, 24)
    out = {"set": data[16:24].split(b"\0")[0].decode("ascii"), "number": number, "shiny": bool(shiny),
           "palette": list(struct.unpack_from("<16H", data, 32)), "anims": []}
    for n in range(count):
        rec = HEADER_SIZE + ANIM_REC * n
        facings, frames, w, h, origin_x, baseline, _z = struct.unpack_from("<BBBBbBH", data, rec + 16)
        ms_at, pix_at = struct.unpack_from("<II", data, rec + 24)
        size = h * ((w + 1) // 2)
        gaps_at = ms_at + 2 * frames
        out["anims"].append({
            "name": data[rec:rec + NAME_MAX].split(b"\0")[0].decode("ascii"),
            "facings": facings, "frames": frames, "w": w, "h": h, "origin_x": origin_x, "baseline": baseline,
            "ms": list(struct.unpack_from("<%dH" % frames, data, ms_at)),
            "gaps": [list(data[gaps_at + f * frames:gaps_at + (f + 1) * frames]) for f in range(facings)],
            "pixels": [[data[pix_at + (f * frames + i) * size:pix_at + (f * frames + i + 1) * size]
                        for i in range(frames)] for f in range(facings)],
        })
    return out


def file_name(number, shiny):
    return "%04d%s.PGA" % (number, "S" if shiny else "")


# --------------------------------------------------------------------- main

def build_one(art_set, number, shiny, sprites, base_url="", cache_dir=None, fetch=_fetch):
    """(file bytes, kept names, dropped) for one number and variant, or (None, why)."""
    sheets = Sheets(number, shiny, sprites, base_url, cache_dir, fetch)
    try:
        kept, dropped, opened = load_animations(sheets)
    except Exception as e:
        return None, "no art (%s)" % e
    if not any(k["name"] == "Idle" for k in kept):
        return None, "no Idle that fits"
    return write_file(art_set, number, shiny, kept, opened), [k["name"] for k in kept], dropped


def _job(args):
    art_set, number, shiny, sprites, base_url, cache_dir, folder = args
    got = build_one(art_set, number, shiny, sprites, base_url, cache_dir)
    name = file_name(number, shiny)
    if got[0] is None:
        return name, 0, got[1], []
    data, kept, dropped = got
    with open(os.path.join(folder, name), "wb") as f:
        f.write(data)
    return name, len(data), "%d animations" % len(kept), dropped


def _has_shiny(sprites, number):
    return os.path.exists(os.path.join(sprites, "%04d" % number, "0000", "0001", "AnimData.xml"))


def main(argv=None):
    p = argparse.ArgumentParser(description="Build rich art files for the SD card.")
    p.add_argument("pack", nargs="?")
    p.add_argument("--out", required=True)
    p.add_argument("--sprites", default=None)
    p.add_argument("--cache", default=None)
    p.add_argument("--set", default=DEFAULT_SET)
    p.add_argument("--all", action="store_true", help="every number found in --sprites")
    p.add_argument("--only", default=None, help="numbers, comma separated")
    p.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 2))
    p.add_argument("--quiet", action="store_true", help="print only what was left out and the total")
    args = p.parse_args(argv)
    try:
        base_url = ""
        if args.all:
            if not args.sprites:
                raise PackError("--all needs --sprites")
            numbers = sorted(int(d) for d in os.listdir(args.sprites)
                             if d.isdigit() and os.path.exists(os.path.join(args.sprites, d, "AnimData.xml")))
            variants = [(n, s) for n in numbers for s in ([False, True] if _has_shiny(args.sprites, n) else [False])]
        elif args.pack:
            pack = load_pack(args.pack)
            if pack.source != "pmd":
                raise PackError("pack %s: only packs with the pmd art source have rich art" % pack.id)
            base_url = pack.art.get("base_url", "")
            numbers = sorted({c.art["pmd"] for c in pack.creatures if c.art.get("pmd") is not None})
            variants = [(n, s) for n in numbers for s in ([False, True] if pack.art.get("shiny") else [False])]
        else:
            raise PackError("give a pack folder, or --all with --sprites")
        if args.only:
            only = {int(x) for x in args.only.split(",")}
            variants = [v for v in variants if v[0] in only]
        folder = os.path.join(args.out, "PGACHI", args.set.upper())
        os.makedirs(folder, exist_ok=True)
        jobs = [(args.set, n, s, args.sprites, base_url, args.cache, folder) for n, s in variants]
        if args.jobs > 1 and len(jobs) > 4:
            with multiprocessing.Pool(args.jobs) as pool:
                results = pool.imap(_job, jobs, chunksize=4)
                total, made, skipped = _report(results, args.quiet)
        else:
            total, made, skipped = _report(map(_job, jobs), args.quiet)
        print("total: %d files, %d bytes in %s (%d without rich art)" % (made, total, folder, skipped))
    except PackError as e:
        print("error: %s" % e, file=sys.stderr)
        return 1
    return 0


def _report(results, quiet):
    total = made = skipped = 0
    for name, size, note, dropped in results:
        if size == 0:
            skipped += 1
            print("%s  none: %s" % (name, note))
            continue
        made += 1
        total += size
        if not quiet:
            print("%s %7d bytes  %s" % (name, size, note))
            for anim, why in dropped:
                print("  left out %s: %s" % (anim, why))
    return total, made, skipped


if __name__ == "__main__":
    sys.exit(main())
