"""Read a pack table (pack.toml), enforce its rules, derive lines and stages."""
import os
import re
import sys
import tomllib
from dataclasses import dataclass, field

PACK_KEYS = {"format", "id", "name", "scale", "art", "creature"}
CREATURE_KEYS = {"id", "name", "care", "evolves_to", "starter"}
ART_KEYS = {"anims", "shiny", "px", "sheets", "shiny_sheets", "pmd"}

ID_RE = re.compile(r"[a-z0-9]{1,8}")
PACK_NAME_RE = re.compile(r"[A-Z0-9 ]{1,10}")
CREATURE_NAME_RE = re.compile(r"[A-Z0-9 .'\-]{1,10}")
SOURCES = ("shapes", "sheets", "pmd")


class PackError(Exception):
    """The text is the message shown to the pack maker."""


@dataclass
class Creature:
    id: int
    name: str
    care: int
    evolves_to: int
    starter: bool
    art: dict = field(default_factory=dict)


@dataclass
class Pack:
    folder: str
    id: str
    name: str
    source: str
    art: dict
    creatures: list
    scale: int = 0    # stage scale for every creature; 0 = fit each one to the stage


def _is_int(v):
    return isinstance(v, int) and not isinstance(v, bool)


def _pack_error(folder, text):
    name = os.path.basename(os.path.normpath(folder))
    return PackError("pack %s: %s" % (name, text))


def _creature_error(pack_id, c_id, name, text):
    return PackError("pack %s: creature %s (%s): %s" % (pack_id, c_id, name, text))


def load_pack(folder):
    path = os.path.join(folder, "pack.toml")
    if not os.path.isfile(path):
        raise _pack_error(folder, "pack.toml not found")
    with open(path, "rb") as f:
        try:
            raw = tomllib.load(f)
        except tomllib.TOMLDecodeError as e:
            raise _pack_error(folder, "pack.toml is not valid TOML (%s)" % e)

    if raw.get("format") != 1 or not _is_int(raw.get("format")):
        raise _pack_error(folder, "unknown table format")
    pack_id = raw.get("id")
    if not isinstance(pack_id, str) or not ID_RE.fullmatch(pack_id):
        raise _pack_error(folder, "pack id must be 1 to 8 characters of a-z and 0-9")
    name = raw.get("name")
    if not isinstance(name, str) or not PACK_NAME_RE.fullmatch(name):
        raise _pack_error(folder, "pack name must be 1 to 10 characters of A-Z, 0-9 and space")
    scale = raw.get("scale", 0)
    if "scale" in raw and (not _is_int(scale) or not 1 <= scale <= 8):
        raise _pack_error(folder, "scale must be a whole number from 1 to 8")
    art = raw.get("art")
    if not isinstance(art, dict):
        art = {}
    source = art.get("source")
    if source not in SOURCES:
        raise _pack_error(folder, "art source must be shapes, sheets or pmd")
    rows = raw.get("creature")
    if not isinstance(rows, list) or not 1 <= len(rows) <= 255:
        raise _pack_error(folder, "a pack needs 1 to 255 creatures")

    for key in raw:
        if key not in PACK_KEYS:
            print("warning: pack %s: unknown key %s" % (pack_id, key))

    creatures = []
    seen = set()
    for row in rows:
        c_id = row.get("id")
        c_name = row.get("name")
        if not _is_int(c_id) or not 1 <= c_id <= 255:
            raise _creature_error(pack_id, c_id, c_name, "id must be 1 to 255")
        if c_id in seen:
            raise _creature_error(pack_id, c_id, c_name, "id is used twice")
        seen.add(c_id)
        if not isinstance(c_name, str) or not CREATURE_NAME_RE.fullmatch(c_name):
            raise _creature_error(pack_id, c_id, c_name,
                                  "name must be 1 to 10 characters of A-Z, 0-9, space, . ' and -")
        care = row.get("care")
        if not _is_int(care) or not 1 <= care <= 99:
            raise _creature_error(pack_id, c_id, c_name, "care must be 1 to 99")
        evo = row.get("evolves_to", 0)
        if not _is_int(evo):
            raise _creature_error(pack_id, c_id, c_name, "evolves_to must be a creature id")
        creature_art = {}
        for key, value in row.items():
            if key in CREATURE_KEYS:
                continue
            if key in ART_KEYS:
                creature_art[key] = value
            else:
                print("warning: pack %s: unknown key %s" % (pack_id, key))
        creatures.append(Creature(c_id, c_name, care, evo, bool(row.get("starter", False)),
                                  creature_art))

    by_id = {c.id: c for c in creatures}
    targets = set()
    for c in creatures:
        if c.evolves_to == 0:
            continue
        if c.evolves_to not in by_id:
            raise _creature_error(pack_id, c.id, c.name,
                                  "evolves into %d, which is not in the pack" % c.evolves_to)
        if c.evolves_to in targets:
            raise _creature_error(pack_id, c.id, c.name,
                                  "two creatures evolve into %d" % c.evolves_to)
        targets.add(c.evolves_to)
    for c in creatures:
        walked = {c.id}
        cur = c
        while cur.evolves_to != 0:
            if cur.evolves_to in walked:
                raise _creature_error(pack_id, c.id, c.name, "evolution chain loops")
            walked.add(cur.evolves_to)
            cur = by_id[cur.evolves_to]

    return Pack(folder, pack_id, name, source, dict(art), creatures, scale)


def _chain(pack, base):
    by_id = {c.id: c for c in pack.creatures}
    out = [by_id[base]]
    while out[-1].evolves_to != 0:
        out.append(by_id[out[-1].evolves_to])
    return out


def _bases(pack):
    targets = {c.evolves_to for c in pack.creatures if c.evolves_to != 0}
    return [c for c in pack.creatures if c.id not in targets]


def lines(pack):
    """(base_id, final_id, starter) per line, in table order of the bases."""
    any_starter = any(c.starter for c in pack.creatures)
    out = []
    for base in _bases(pack):
        chain = _chain(pack, base.id)
        starter = True if not any_starter else any(c.starter for c in chain)
        out.append((base.id, chain[-1].id, starter))
    return out


def chain_info(pack):
    """creature id -> (line_base, stage, stages), stage 1-based."""
    out = {}
    for base in _bases(pack):
        chain = _chain(pack, base.id)
        for i, c in enumerate(chain):
            out[c.id] = (base.id, i + 1, len(chain))
    return out
