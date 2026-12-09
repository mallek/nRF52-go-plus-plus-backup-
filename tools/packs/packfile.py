#!/usr/bin/env python3
"""The .pgpk pack file: writer and reference reader (format 1.0).

The byte layout is the one in the plan header. All integers are little-endian and every
section, palette, frame-time array and pixel block starts on a 4-byte boundary.
"""

import struct
import zlib

try:
    from table import PackError, _creature_error, chain_info, lines, load_pack
    from art import ANIM_NAMES, _pack_bytes, idle_bytes, load_art, sprite_bytes
except ImportError:
    from .table import PackError, _creature_error, chain_info, lines, load_pack
    from .art import ANIM_NAMES, _pack_bytes, idle_bytes, load_art, sprite_bytes

MAGIC = b"PGPK"
FORMAT_MAJOR = 1
FORMAT_MINOR = 0
# 1.1: a roster pack (no sprite records, every creature's sprite index is NO_SPRITE, flag 4
# says its art has a shiny file) and the BRCH section. Written only for a pack that needs it.
FORMAT_MINOR_ROSTER = 1
MAX_ID = 1279
FLAG_STARTER = 1
FLAG_SHINY_SPRITE = 2
FLAG_SHINY_ART = 4

# Provisional; the board budgets task sets the final values.
MAX_SPRITE_BYTES = 20480
MAX_IDLE_BYTES = 4096

HEADER_SIZE = 40
DIR_ENTRY = 12
CREATURE_REC = 28
LINE_REC = 6
SPRITE_REC = 84
ANIM_REC = 16
NO_SPRITE = 0xFFFF


def _align(n):
    return (n + 3) & ~3


def _pad(buf):
    while len(buf) % 4:
        buf.append(0)


def _ascii(text, size):
    raw = text.encode("ascii")
    return raw + b"\0" * (size - len(raw))


# ------------------------------------------------------------------- writer

def _write_data(sprites):
    """sprites: list of (sprite, normal_index_or_None). Returns (data bytes, per-sprite
    {"pal": off, "anim": {name: (ms_off, pix_off)}}) with offsets relative to DATA."""
    data = bytearray()
    placed = []
    for sprite, share_of in sprites:
        entry = {"pal": len(data), "anim": {}}
        for v in sprite["palette"]:
            data += struct.pack("<H", v)
        _pad(data)
        if share_of is not None:
            entry["anim"] = placed[share_of]["anim"]
        else:
            for name in ANIM_NAMES:
                anim = sprite["anim"].get(name)
                if anim is None:
                    continue
                ms_off = len(data)
                for t in anim["ms"]:
                    data += struct.pack("<H", t)
                _pad(data)
                pix_off = len(data)
                data += bytes(_pack_bytes(anim))
                _pad(data)
                entry["anim"][name] = (ms_off, pix_off)
        placed.append(entry)
    return bytes(data), placed


def _sprite_record(sprite, placed, data_base):
    rec = struct.pack("<I", data_base + placed["pal"])
    for name in ANIM_NAMES:
        anim = sprite["anim"].get(name)
        if anim is None:
            rec += b"\0" * ANIM_REC
            continue
        ms_off, pix_off = placed["anim"][name]
        rec += struct.pack("<BBBbB3xII", anim["w"], anim["h"], len(anim["frames"]),
                           anim["origin_x"], anim["baseline"],
                           data_base + ms_off, data_base + pix_off)
    return rec


def _check_ranges(pack, creature, sprite):
    for name in ANIM_NAMES:
        anim = sprite["anim"].get(name)
        if anim is None:
            continue
        if not -128 <= anim["origin_x"] <= 127:
            raise _creature_error(pack.id, creature.id, creature.name,
                                  "%s origin is out of range" % name)
        if not (1 <= anim["w"] <= 255 and 1 <= anim["h"] <= 255 and 1 <= len(anim["frames"]) <= 255
                and 0 <= anim["baseline"] <= 255):
            raise _creature_error(pack.id, creature.id, creature.name,
                                  "%s size is out of range" % name)


def write_pack(pack, art, extra_sections=()):
    chains = chain_info(pack)
    line_list = lines(pack)
    line_starter = {}
    for base, _final, starter in line_list:
        line_starter[base] = starter

    roster = pack.source == "roster"
    sprites = []          # (sprite, share_of)
    creature_rows = []
    for c in pack.creatures:
        if roster:
            base, stage, stages = chains[c.id]
            flags = ((FLAG_STARTER if line_starter[base] else 0)
                     | (FLAG_SHINY_ART if c.art.get("shiny") is True else 0))
            creature_rows.append(struct.pack("<HHHBBBB12sHHH", c.id, c.evolves_to, base, c.care,
                                             flags, stage, stages, _ascii(c.name, 12),
                                             NO_SPRITE, NO_SPRITE, 0))
            continue
        pair = art[c.id]
        normal = pair["normal"]
        _check_ranges(pack, c, normal)
        n_idx = len(sprites)
        sprites.append((normal, None))
        s_idx = NO_SPRITE
        if pair["shiny"] is not None:
            shiny = pair["shiny"]
            _check_ranges(pack, c, shiny)
            s_idx = len(sprites)
            sprites.append((shiny, n_idx if shiny.get("shares") else None))
        base, stage, stages = chains[c.id]
        flags = (1 if line_starter[base] else 0) | (2 if s_idx != NO_SPRITE else 0)
        creature_rows.append(struct.pack("<HHHBBBB12sHHH", c.id, c.evolves_to, base, c.care,
                                         flags, stage, stages, _ascii(c.name, 12),
                                         n_idx, s_idx, 0))

    crtr = bytearray(struct.pack("<HHHH", len(pack.creatures), CREATURE_REC, len(line_list), LINE_REC))
    for row in creature_rows:
        crtr += row
    for base, final, starter in line_list:
        crtr += struct.pack("<HHBB", base, final, 1 if starter else 0, 0)

    extra_sections = list(extra_sections)
    branch_rows = sorted((c.id, t) for c in pack.creatures if len(c.branches) > 1 for t in c.branches)
    if branch_rows:
        blob = bytearray(struct.pack("<HH", len(branch_rows), 0))
        for src, dst in branch_rows:
            blob += struct.pack("<HH", src, dst)
        extra_sections.append((b"BRCH", bytes(blob)))
    minor = FORMAT_MINOR_ROSTER if (roster or branch_rows) else FORMAT_MINOR
    count = 3 + len(extra_sections)
    dir_end = HEADER_SIZE + DIR_ENTRY * count
    crtr_off = _align(dir_end)
    sprt_len = 4 + SPRITE_REC * len(sprites)
    sprt_off = _align(crtr_off + len(crtr))
    data_off = _align(sprt_off + sprt_len)

    data, placed = _write_data(sprites)
    sprt = bytearray(struct.pack("<HH", len(sprites), SPRITE_REC))
    for (sprite, _share), pl in zip(sprites, placed):
        sprt += _sprite_record(sprite, pl, data_off)

    sections = [(b"CRTR", bytes(crtr)), (b"SPRT", bytes(sprt)), (b"DATA", data)]
    for tag, blob in extra_sections:
        if len(tag) != 4:
            raise PackError("section tag must be 4 bytes")
        sections.append((tag, bytes(blob)))

    body = bytearray()
    directory = bytearray()
    cursor = crtr_off
    for tag, blob in sections:
        directory += struct.pack("<4sII", tag, cursor, len(blob))
        body += b"\0" * (cursor - (crtr_off + len(body)))
        body += blob
        cursor = _align(crtr_off + len(body))
    total = _align(crtr_off + len(body))
    body += b"\0" * (total - (crtr_off + len(body)))

    header = bytearray(MAGIC)
    header += struct.pack("<HHII", FORMAT_MAJOR, minor, total, 0)
    header += _ascii(pack.id, 8) + _ascii(pack.name, 12)
    header += struct.pack("<HBB", len(sections), pack.scale, 0)
    out = bytearray(header) + directory
    out += b"\0" * (crtr_off - len(out))
    out += body
    crc = zlib.crc32(bytes(out))
    out[12:16] = struct.pack("<I", crc)
    return bytes(out)


# ------------------------------------------------------------------- reader

def _refuse(text):
    return PackError("pack file: %s" % text)


def _text(raw):
    return raw.split(b"\0", 1)[0].decode("ascii")


def read_pack(data):
    n = len(data)
    if n < HEADER_SIZE:
        raise _refuse("shorter than the header")
    if data[:4] != MAGIC:
        raise _refuse("wrong magic")
    major, minor, length, crc = struct.unpack_from("<HHII", data, 4)
    if major != FORMAT_MAJOR:
        raise _refuse("format major %d is not supported" % major)
    if length != n:
        raise _refuse("length field does not match the file")
    if zlib.crc32(data[:12] + b"\0\0\0\0" + data[16:]) != crc:
        raise _refuse("CRC mismatch")
    pack_id = _text(data[16:24])
    name = _text(data[24:36])
    count, scale = struct.unpack_from("<HB", data, 36)
    if HEADER_SIZE + DIR_ENTRY * count > n:
        raise _refuse("section directory is outside the file")

    secs = {}
    tags = []
    info = {}
    for i in range(count):
        tag, off, ln = struct.unpack_from("<4sII", data, HEADER_SIZE + DIR_ENTRY * i)
        if off + ln > n:
            raise _refuse("section %r is outside the file" % tag)
        t = tag.decode("latin-1")
        tags.append(t)
        secs[t] = (off, ln)
        info[t] = (off, ln)
    if "CRTR" not in secs or "SPRT" not in secs:
        raise _refuse("missing CRTR or SPRT")

    # sprites first, so creature indices can be checked
    s_off, s_len = secs["SPRT"]
    if s_len < 4:
        raise _refuse("SPRT is too short")
    s_count, s_size = struct.unpack_from("<HH", data, s_off)
    if s_size < SPRITE_REC and s_count:
        raise _refuse("sprite record size is too small")
    if 4 + s_count * s_size > s_len:
        raise _refuse("sprite records are outside SPRT")
    sprites = []
    for i in range(s_count):
        base = s_off + 4 + i * s_size
        pal_off = struct.unpack_from("<I", data, base)[0]
        if pal_off + 32 > n:
            raise _refuse("palette is outside the file")
        palette = list(struct.unpack_from("<16H", data, pal_off))
        anims = {}
        for k, aname in enumerate(ANIM_NAMES):
            w, h, frames, ox, baseline, ms_off, pix_off = struct.unpack_from(
                "<BBBbB3xII", data, base + 4 + ANIM_REC * k)
            if frames == 0:
                anims[aname] = None
                continue
            size = frames * h * ((w + 1) // 2)
            if ms_off + 2 * frames > n or pix_off + size > n:
                raise _refuse("animation data is outside the file")
            anims[aname] = {
                "w": w, "h": h, "frames": frames, "origin_x": ox, "baseline": baseline,
                "ms": list(struct.unpack_from("<%dH" % frames, data, ms_off)),
                "pixels": bytes(data[pix_off:pix_off + size]),
                "ms_offset": ms_off, "pixel_offset": pix_off,
            }
        sprites.append({"palette": palette, "palette_offset": pal_off, "anim": anims})

    c_off, c_len = secs["CRTR"]
    if c_len < 8:
        raise _refuse("CRTR is too short")
    c_count, c_size, l_count, l_size = struct.unpack_from("<HHHH", data, c_off)
    if c_count == 0:
        raise _refuse("no creatures")
    if c_count > MAX_ID:
        raise _refuse("more than %d creatures" % MAX_ID)
    if c_size < CREATURE_REC or (l_count and l_size < LINE_REC):
        raise _refuse("record size is too small")
    if 8 + c_count * c_size + l_count * l_size > c_len:
        raise _refuse("records are outside CRTR")
    creatures = []
    for i in range(c_count):
        base = c_off + 8 + i * c_size
        (cid, evo, line_base, care, flags, stage, stages, raw_name,
         ns, ss, _r) = struct.unpack_from("<HHHBBBB12sHHH", data, base)
        if not 1 <= cid <= MAX_ID:
            raise _refuse("creature id %d is out of range" % cid)
        if not 1 <= line_base <= MAX_ID:
            raise _refuse("creature %d line base %d is out of range" % (cid, line_base))
        if evo > MAX_ID:
            raise _refuse("creature %d evolves_to %d is out of range" % (cid, evo))
        if s_count == 0:
            if ns != NO_SPRITE or ss != NO_SPRITE:
                raise _refuse("creature %d points at a missing sprite" % cid)
        elif ns >= s_count or (ss != NO_SPRITE and ss >= s_count):
            raise _refuse("creature %d points at a missing sprite" % cid)
        creatures.append({
            "id": cid, "name": _text(raw_name), "care": care, "evolves_to": evo,
            "line_base": line_base, "stage": stage, "stages": stages,
            "starter": bool(flags & FLAG_STARTER),
            "has_shiny": bool(flags & (FLAG_SHINY_SPRITE | FLAG_SHINY_ART)),
            "sprite": ns, "shiny_sprite": ss,
        })
    line_list = []
    for i in range(l_count):
        base = c_off + 8 + c_count * c_size + i * l_size
        b, f, st, _r = struct.unpack_from("<HHBB", data, base)
        if not (1 <= b <= MAX_ID and 1 <= f <= MAX_ID):
            raise _refuse("line id is out of range")
        line_list.append({"base": b, "final": f, "starter": bool(st)})

    branches = []
    if "BRCH" in secs:
        b_off, b_len = secs["BRCH"]
        if b_len < 4:
            raise _refuse("BRCH is too short")
        b_count = struct.unpack_from("<H", data, b_off)[0]
        if 4 + 4 * b_count > b_len:
            raise _refuse("branch rows are outside BRCH")
        known = {c["id"] for c in creatures}
        for i in range(b_count):
            src, dst = struct.unpack_from("<HH", data, b_off + 4 + 4 * i)
            if src not in known or dst not in known:
                raise _refuse("branch %d to %d names a creature the pack lacks" % (src, dst))
            branches.append((src, dst))

    return {"id": pack_id, "name": name, "major": major, "minor": minor, "scale": scale,
            "creatures": creatures, "lines": line_list, "sprites": sprites, "branches": branches,
            "sections": tags, "section_info": info}


# -------------------------------------------------------------------- build

def _check_caps(pack, art):
    if pack.source == "roster":
        return
    for c in pack.creatures:
        pair = art[c.id]
        for sprite in (pair["normal"], pair["shiny"]):
            if sprite is None or sprite.get("shares"):
                continue
            total = sprite_bytes(sprite)
            if total > MAX_SPRITE_BYTES:
                raise _creature_error(pack.id, c.id, c.name, "art is %d bytes, the limit is %d"
                                      % (total, MAX_SPRITE_BYTES))
            idle = idle_bytes(sprite)
            if idle > MAX_IDLE_BYTES:
                raise _creature_error(pack.id, c.id, c.name, "idle art is %d bytes, the limit is %d"
                                      % (idle, MAX_IDLE_BYTES))


def build_pack(folder, cache_dir, fetch=None):
    pack = load_pack(folder)
    art = load_art(pack, cache_dir) if fetch is None else load_art(pack, cache_dir, fetch)
    _check_caps(pack, art)
    return pack, write_pack(pack, art, extra_sections=rich_art_sections(pack))


RICH_SETS = {"pmd": "pmd"}    # art source -> the name of its rich art set on a card


def rich_art_sections(pack):
    """The RART section of a pack whose art source has rich art on a card: the set's name
    and each creature's number in it (tools/packs/rich_art.py makes the card files).
    char set[8], u16 count, u16 zero, then count x (u16 creature id, u16 number)."""
    if pack.source == "roster":
        art_set, key = pack.art["rich_set"], "art"
    else:
        art_set, key = RICH_SETS.get(pack.source), pack.source
    if art_set is None:
        return []
    rows = [(c.id, c.art[key]) for c in pack.creatures
            if isinstance(c.art.get(key), int) and 0 <= c.art[key] <= 0xFFFF]
    if not rows:
        return []
    return [(b"RART", rart_blob(art_set, rows))]


def rart_blob(art_set, rows):
    blob = _ascii(art_set, 8) + struct.pack("<HH", len(rows), 0)
    for cid, number in rows:
        blob += struct.pack("<HH", cid, number)
    return blob
