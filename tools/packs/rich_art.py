#!/usr/bin/env python3
"""Build rich art files for the SD card: one per creature, one more for its shiny.

python tools/packs/rich_art.py --out <card folder> [--sprites <folder>] [--cache tools/packs/cache]
    [--scale 3] [--only 4,25] <pack folder>

A rich art file holds every animation of a creature that the game has a use for, each
tagged with the roles it can play (the firmware's PpAnimRole) and stored in one facing or
in all eight. The device copies the active pet's file to its flash chip and plays from
there. The pack itself still goes into the firmware (build_packs.py): it carries the
creature table and the plain five animations every screen can fall back on.

Only packs whose art source is "pmd" have rich art. --sprites names a local copy of the
sprite folder (laid out as <number>/AnimData.xml, <number>/<Name>-Anim.png, and the shiny
under <number>/0000/0001/); without it the files are fetched through the cache, as
build_packs.py does.

Output: <out>/PGACHI/<PACK ID>/<creature id, three digits>.PGA, with S before the dot for
the shiny (025.PGA, 025S.PGA). Copy the PGACHI folder to the root of the card.

The art may have its own licence. A card made from art that may not be shared must not be
shared either.
"""

import argparse
import io
import os
import struct
import sys
import zlib

from PIL import Image

try:
    from art import ALPHA_CUTOFF, MAX_COLORS, _cached, _fetch, _flat, parse_anim_data, rgb565, ticks_to_ms
    from table import PackError, load_pack
except ImportError:
    from .art import ALPHA_CUTOFF, MAX_COLORS, _cached, _fetch, _flat, parse_anim_data, rgb565, ticks_to_ms
    from .table import PackError, load_pack

# In the order of PpAnimRole in the firmware.
ROLES = ["IDLE", "WALK", "JUMP", "FIDGET", "PLAY", "HAPPY", "ALERT", "SAD", "FAINT", "EAT",
         "REFUSE", "SLEEP", "WAKE", "WAIT", "EVOLVE"]

# The animations that can play each role. A creature uses the ones it has.
POOLS = {
    "IDLE": ["Idle"],
    "WALK": ["Walk"],
    "JUMP": ["Hop"],
    "FIDGET": ["LookUp", "Nod", "DeepBreath", "Pose", "Rotate", "Charge", "Withdraw", "Sit"],
    "PLAY": ["Tumble", "TumbleBack", "Dance", "Float", "LeapForth", "Rotate", "Hop"],
    "HAPPY": ["Pose", "DeepBreath", "Dance", "Nod", "Hop"],
    "ALERT": ["Cringe"],
    "SAD": ["Trip", "LostBalance", "Pain", "Cringe"],
    "FAINT": ["Faint", "HitGround"],
    "EAT": ["Eat"],
    "REFUSE": ["Shake"],
    "SLEEP": ["Sleep", "EventSleep"],
    "WAKE": ["Wake"],
    "WAIT": ["Sit", "Laying"],
    "EVOLVE": ["Charge", "Rotate"],
}
# Used only when a creature has nothing in the pool. A role with no entry here and an
# empty pool is left empty: the firmware then does what it does without rich art.
FALLBACKS = {
    "SAD": ["Hurt"],
    "EAT": ["Nod"],
}
# Stored in all eight facings (when the sheet has them); the rest face the viewer.
ALL_FACINGS = {"Idle", "Walk"}

# The sheets are drawn for a view from above, where a pose change can move the feet up or
# down in the cell. The stage is seen from the side: in these animations every frame is
# set down on the ground. The others (jumps, tumbles, falls) keep the height the sheet
# gives each frame.
GROUNDED = {"Idle", "Walk", "Sleep", "EventSleep", "Eat", "Sit", "Laying", "LookUp", "Nod", "Pose",
            "DeepBreath", "Wake", "Shake", "Withdraw", "Cringe", "Charge", "Rotate"}

# The sheets are timed for a game that runs at 60 frames a second; the stage draws about
# twelve. Every frame shows for at least this long, so none is skipped...
MIN_FRAME_MS = 80
# ...except in these, which keep the sheet's own times (they loop, or are a quick jump).
KEEP_TIMES = {"Idle", "Walk", "Hop", "Sleep", "EventSleep", "Eat"}
# Animations that end in a pose: extra time on the last frame, so the pose is seen.
HOLD_MS = {
    "LookUp": 1200, "Sit": 2000, "Laying": 2000, "Pose": 900, "Withdraw": 800,
    "Cringe": 600, "Trip": 500, "LostBalance": 400, "Hurt": 300,
}


def stage_times(name, ms):
    """The frame times the device plays: the sheet's, slowed and held as the tables above say."""
    out = list(ms)
    if name not in KEEP_TIMES:
        out = [max(MIN_FRAME_MS, t) for t in out]
    out[-1] += HOLD_MS.get(name, 0)
    return out

# Limits of the file format and of the firmware's buffers (pp_gachi_art.h, pp_gachi_rich.h).
MAGIC = b"PGAR"
MAJOR, MINOR = 1, 0
HEADER_SIZE = 64
ANIM_REC = 32
MAX_ANIMS = 48
MAX_FRAMES = 32
MAX_FACING_BYTES = 16384
MAX_FILE = 1024 * 1024
NAME_MAX = 12
# The tall screen's scene, in screen pixels: the pet's widest reach, doubled, must fit.
SCENE_W = 156


def wanted_names():
    names = []
    for role in ROLES:
        for n in POOLS[role] + FALLBACKS.get(role, []):
            if n not in names:
                names.append(n)
    return names


# ------------------------------------------------------------------ reading

class Sheets:
    """The files of one creature and variant, from a local folder or through the cache."""

    def __init__(self, number, shiny, sprites, base_url, cache_dir, fetch):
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


def ground_frames(facings):
    """Every frame moved down so its lowest drawn row is the lowest of them all."""
    boxes = [[_mask(img).getbbox() for img in row] for row in facings]
    bottoms = [b[3] for row in boxes for b in row if b is not None]
    if not bottoms:
        return facings
    ground = max(bottoms)
    out = []
    for row, row_boxes in zip(facings, boxes):
        new_row = []
        for img, b in zip(row, row_boxes):
            if b is None or b[3] == ground:
                new_row.append(img)
                continue
            moved = Image.new("RGBA", img.size, (0, 0, 0, 0))
            moved.paste(img, (0, ground - b[3]))
            new_row.append(moved)
        out.append(new_row)
    return out


def load_animations(sheets, names):
    """{name: {"ms": [...], "facings": [[frame images]]}} for the names the creature has.
    An animation that is a copy of another keeps its own name."""
    info = parse_anim_data(sheets.read("AnimData.xml").decode("utf-8"))
    out = {}
    opened = {}
    for name in names:
        meta = info.get(name)
        if meta is None:
            continue
        try:
            if meta["sheet"] not in opened:
                with Image.open(io.BytesIO(sheets.read("%s-Anim.png" % meta["sheet"]))) as im:
                    opened[meta["sheet"]] = im.convert("RGBA")
            sheet = opened[meta["sheet"]]
        except Exception as e:
            print("  failed: %s (%s)" % (name, e))
            continue
        w, h = meta["w"], meta["h"]
        frames = sheet.width // w
        rows = max(1, sheet.height // h)
        if frames == 0:
            continue
        want_rows = 8 if (name in ALL_FACINGS and rows >= 8) else 1
        facings = [[sheet.crop((f * w, r * h, (f + 1) * w, (r + 1) * h)) for f in range(frames)]
                   for r in range(want_rows)]
        if name in GROUNDED:
            facings = ground_frames(facings)
        ms = [ticks_to_ms(t) for t in meta["ticks"]][:frames] or [100]
        while len(ms) < frames:
            ms.append(ms[-1])
        out[name] = {"ms": stage_times(name, ms), "facings": facings, "cell_w": w}
    return out


# ------------------------------------------------------------------ packing

def _mask(img):
    return img.getchannel("A").point(lambda v: 255 if v >= ALPHA_CUTOFF else 0)


def crop_box(facings):
    """The union of the drawn pixels of every frame of every facing, or None."""
    box = None
    for row in facings:
        for img in row:
            b = _mask(img).getbbox()
            if b is None:
                continue
            box = b if box is None else (min(box[0], b[0]), min(box[1], b[1]), max(box[2], b[2]), max(box[3], b[3]))
    return box


def palette_for(images):
    """([None] + at most 15 RGB colors, lookup from every opaque color to its index)."""
    seen = {}
    for img in images:
        colors = img.getcolors(maxcolors=img.width * img.height + 1) or []
        for _n, c in colors:
            if c[3] >= ALPHA_CUTOFF and c[:3] not in seen:
                seen[c[:3]] = len(seen)
    distinct = list(seen)
    if len(distinct) <= MAX_COLORS:
        return [None] + distinct, {c: i + 1 for i, c in enumerate(distinct)}
    strip = Image.new("RGB", (len(distinct), 1))
    strip.putdata(distinct)
    q = strip.quantize(colors=MAX_COLORS, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    qpal = q.getpalette()
    qdata = _flat(q)
    used = sorted(set(qdata))
    remap = {p: i + 1 for i, p in enumerate(used)}
    colors = [tuple(qpal[p * 3:p * 3 + 3]) for p in used]
    return [None] + colors, {c: remap[qdata[i]] for i, c in enumerate(distinct)}


def pack_frame(img, box, lookup):
    """One frame, cropped to box, as rows of 4 bits a pixel, high nibble first."""
    crop = img.crop(box)
    w, h = crop.size
    data = _flat(crop)
    out = bytearray()
    for y in range(h):
        row = data[y * w:(y + 1) * w]
        idx = [lookup[p[:3]] if p[3] >= ALPHA_CUTOFF else 0 for p in row]
        if w % 2:
            idx.append(0)
        for i in range(0, len(idx), 2):
            out.append((idx[i] << 4) | idx[i + 1])
    return bytes(out)


def build_creature(anims, scale):
    """anims: load_animations' result. Returns (kept, dropped, palette, lookup): kept is a
    list of {"name", "ms", "facings", "box", "w", "h", "origin_x", "baseline"} that fit the
    file format and the stage; dropped is a list of (name, why)."""
    kept = []
    dropped = []
    for name, a in anims.items():
        box = crop_box(a["facings"])
        if box is None:
            dropped.append((name, "nothing drawn"))
            continue
        w, h = box[2] - box[0], box[3] - box[1]
        origin_x = a["cell_w"] // 2 - box[0]
        frames = len(a["ms"])
        reach = max(origin_x, w - origin_x)
        why = None
        if frames > MAX_FRAMES:
            why = "%d frames (limit %d)" % (frames, MAX_FRAMES)
        elif w > 255 or h > 255 or not -128 <= origin_x <= 127:
            why = "too large for the format"
        elif h * ((w + 1) // 2) * frames > MAX_FACING_BYTES:
            why = "%d bytes a facing (limit %d)" % (h * ((w + 1) // 2) * frames, MAX_FACING_BYTES)
        elif 2 * reach * scale > SCENE_W:
            why = "%d px wide at %dx (the scene is %d)" % (2 * reach * scale, scale, SCENE_W)
        if why:
            dropped.append((name, why))
            continue
        kept.append({"name": name, "ms": a["ms"], "facings": a["facings"], "box": box, "w": w, "h": h,
                     "origin_x": origin_x, "baseline": h})
    images = [img.crop(k["box"]) for k in kept for row in k["facings"] for img in row]
    palette, lookup = palette_for(images)
    return kept, dropped, palette, lookup


def assign_roles(kept):
    """{animation name: role mask}, and {role: [names]} for the report."""
    have = [k["name"] for k in kept]
    masks = {n: 0 for n in have}
    pools = {}
    for bit, role in enumerate(ROLES):
        pool = [n for n in POOLS[role] if n in have]
        if not pool:
            pool = [n for n in FALLBACKS.get(role, []) if n in have][:1]
        pools[role] = pool
        for n in pool:
            masks[n] |= 1 << bit
    return masks, pools


def write_file(pack_id, creature_id, shiny, kept, palette, lookup, masks):
    """The bytes of one .pga file. Animations with no role are left out."""
    use = [k for k in kept if masks.get(k["name"], 0)]
    if not use:
        raise PackError("creature %d has no usable animation" % creature_id)
    if len(use) > MAX_ANIMS:
        raise PackError("creature %d has %d animations (limit %d)" % (creature_id, len(use), MAX_ANIMS))
    head = bytearray(HEADER_SIZE + ANIM_REC * len(use))
    head[0:4] = MAGIC
    struct.pack_into("<HH", head, 4, MAJOR, MINOR)
    pid = pack_id.encode("ascii")[:8]
    head[16:16 + len(pid)] = pid
    head[24] = creature_id
    head[25] = 1 if shiny else 0
    head[26] = len(use)
    for i in range(16):
        c = palette[i] if i < len(palette) else None
        struct.pack_into("<H", head, 32 + 2 * i, 0 if c is None else rgb565(*c))
    body = bytearray()
    base = len(head)
    for n, k in enumerate(use):
        rec = HEADER_SIZE + ANIM_REC * n
        name = k["name"].encode("ascii")[:NAME_MAX]
        head[rec:rec + len(name)] = name
        struct.pack_into("<BBBBbBH", head, rec + 12, len(k["facings"]), len(k["ms"]), k["w"], k["h"],
                         k["origin_x"], min(255, k["baseline"]), 0)
        struct.pack_into("<I", head, rec + 20, masks[k["name"]])
        struct.pack_into("<I", head, rec + 24, base + len(body))
        for ms in k["ms"]:
            body += struct.pack("<H", max(1, min(65535, ms)))
        struct.pack_into("<I", head, rec + 28, base + len(body))
        for row in k["facings"]:
            for img in row:
                body += pack_frame(img, k["box"], lookup)
    data = head + body
    if len(data) > MAX_FILE:
        raise PackError("creature %d: the file is %d bytes (limit %d)" % (creature_id, len(data), MAX_FILE))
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
    out = {"pack": data[16:24].split(b"\0")[0].decode("ascii"), "creature": data[24], "shiny": bool(data[25]),
           "palette": list(struct.unpack_from("<16H", data, 32)), "anims": []}
    for n in range(data[26]):
        rec = HEADER_SIZE + ANIM_REC * n
        facings, frames, w, h, origin_x, baseline, _z = struct.unpack_from("<BBBBbBH", data, rec + 12)
        roles, ms_at, pix_at = struct.unpack_from("<III", data, rec + 20)
        size = h * ((w + 1) // 2)
        out["anims"].append({
            "name": data[rec:rec + NAME_MAX].split(b"\0")[0].decode("ascii"),
            "facings": facings, "frames": frames, "w": w, "h": h, "origin_x": origin_x, "baseline": baseline,
            "roles": [ROLES[b] for b in range(len(ROLES)) if roles >> b & 1],
            "ms": list(struct.unpack_from("<%dH" % frames, data, ms_at)),
            "pixels": [[data[pix_at + (f * frames + i) * size:pix_at + (f * frames + i + 1) * size]
                        for i in range(frames)] for f in range(facings)],
        })
    return out


def file_name(creature_id, shiny):
    return "%03d%s.PGA" % (creature_id, "S" if shiny else "")


# --------------------------------------------------------------------- main

def build_one(pack, creature, shiny, sprites, cache_dir, scale, fetch=_fetch):
    """(file bytes, pools, dropped) for one creature and variant, or None when it has no art."""
    number = creature.art.get("pmd")
    if number is None:
        return None
    sheets = Sheets(number, shiny, sprites, pack.art.get("base_url", ""), cache_dir, fetch)
    try:
        anims = load_animations(sheets, wanted_names())
    except Exception as e:
        print("  failed: creature %d%s (%s)" % (creature.id, " shiny" if shiny else "", e))
        return None
    kept, dropped, palette, lookup = build_creature(anims, scale)
    masks, pools = assign_roles(kept)
    if not pools["IDLE"]:
        print("  skipped: creature %d%s has no Idle that fits" % (creature.id, " shiny" if shiny else ""))
        return None
    return write_file(pack.id, creature.id, shiny, kept, palette, lookup, masks), pools, dropped


def main(argv=None):
    p = argparse.ArgumentParser(description="Build rich art files for the SD card.")
    p.add_argument("pack")
    p.add_argument("--out", required=True)
    p.add_argument("--sprites", default=None)
    p.add_argument("--cache", default=None)
    p.add_argument("--scale", type=int, default=3)
    p.add_argument("--only", default=None, help="creature ids, comma separated")
    args = p.parse_args(argv)
    try:
        pack = load_pack(args.pack)
        if pack.source != "pmd":
            raise PackError("pack %s: only packs with the pmd art source have rich art" % pack.id)
        only = {int(x) for x in args.only.split(",")} if args.only else None
        folder = os.path.join(args.out, "PGACHI", pack.id.upper())
        os.makedirs(folder, exist_ok=True)
        total = 0
        for c in pack.creatures:
            if only is not None and c.id not in only:
                continue
            for shiny in ([False, True] if pack.art.get("shiny") else [False]):
                got = build_one(pack, c, shiny, args.sprites, args.cache, args.scale)
                if got is None:
                    continue
                data, pools, dropped = got
                with open(os.path.join(folder, file_name(c.id, shiny)), "wb") as f:
                    f.write(data)
                total += len(data)
                sizes = " ".join("%s:%d" % (r, len(pools[r])) for r in ROLES if pools[r])
                print("%s %-10s %7d bytes  %s" % (file_name(c.id, shiny), c.name, len(data), sizes))
                for name, why in dropped:
                    print("  left out %s: %s" % (name, why))
        print("total: %d bytes in %s" % (total, folder))
    except PackError as e:
        print("error: %s" % e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
