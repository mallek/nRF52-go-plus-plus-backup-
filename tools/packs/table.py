"""Read a pack table (pack.toml), enforce its rules, derive lines and stages."""
import os
import re
import sys
import tomllib
from dataclasses import dataclass, field

PACK_KEYS = {"format", "id", "name", "scale", "art", "creature"}
CREATURE_KEYS = {"id", "name", "care", "evolves_to", "starter"}
ART_KEYS = {"anims", "shiny", "px", "sheets", "shiny_sheets", "pmd", "art"}
MAX_ID = 1279          # the firmware's highest creature id

ID_RE = re.compile(r"[a-z0-9]{1,8}")
PACK_NAME_RE = re.compile(r"[A-Z0-9 ]{1,10}")
CREATURE_NAME_RE = re.compile(r"[A-Z0-9 .'\-]{1,10}")
SOURCES = ("shapes", "sheets", "pmd", "roster")
# A roster pack has no pictures of its own: its creatures are drawn only from rich art
# on a card, found by the pack's rich_set and each creature's art number.
ROSTER = "roster"


class PackError(Exception):
    """The text is the message shown to the pack maker."""


@dataclass
class Creature:
    id: int
    name: str
    care: int
    evolves_to: int        # the first of `branches`, 0 for a final form
    starter: bool
    art: dict = field(default_factory=dict)
    branches: tuple = ()   # every creature it can evolve into, in table order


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
        raise _pack_error(folder, "art source must be shapes, sheets, pmd or roster")
    if source == ROSTER:
        rich_set = art.get("rich_set")
        if not isinstance(rich_set, str) or not ID_RE.fullmatch(rich_set):
            raise _pack_error(folder, "a roster needs rich_set, 1 to 8 characters of a-z and 0-9")
    rows = raw.get("creature")
    if not isinstance(rows, list) or not 1 <= len(rows) <= MAX_ID:
        raise _pack_error(folder, "a pack needs 1 to %d creatures" % MAX_ID)

    for key in raw:
        if key not in PACK_KEYS:
            print("warning: pack %s: unknown key %s" % (pack_id, key))

    creatures = []
    seen = set()
    for row in rows:
        c_id = row.get("id")
        c_name = row.get("name")
        if not _is_int(c_id) or not 1 <= c_id <= MAX_ID:
            raise _creature_error(pack_id, c_id, c_name, "id must be 1 to %d" % MAX_ID)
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
        if isinstance(evo, list):
            branches = tuple(evo)
            if not branches or not all(_is_int(b) and b != 0 for b in branches):
                raise _creature_error(pack_id, c_id, c_name, "evolves_to must be creature ids")
            for b in branches:
                if branches.count(b) > 1:
                    raise _creature_error(pack_id, c_id, c_name, "evolves_to names %d twice" % b)
            evo = branches[0]
        elif not _is_int(evo):
            raise _creature_error(pack_id, c_id, c_name, "evolves_to must be a creature id")
        else:
            branches = (evo,) if evo != 0 else ()
        creature_art = {}
        for key, value in row.items():
            if key in CREATURE_KEYS:
                continue
            if key in ART_KEYS:
                creature_art[key] = value
            else:
                print("warning: pack %s: unknown key %s" % (pack_id, key))
        if source == ROSTER:
            number = creature_art.get("art")
            if not _is_int(number) or not 0 <= number <= 0xFFFF:
                raise _creature_error(pack_id, c_id, c_name,
                                      "a roster creature needs art, a number from 0 to 65535")
        creatures.append(Creature(c_id, c_name, care, evo, bool(row.get("starter", False)),
                                  creature_art, branches))

    by_id = {c.id: c for c in creatures}
    targets = set()
    for c in creatures:
        for target in c.branches:
            if target not in by_id:
                raise _creature_error(pack_id, c.id, c.name,
                                      "evolves into %d, which is not in the pack" % target)
            if target in targets:
                raise _creature_error(pack_id, c.id, c.name,
                                      "two creatures evolve into %d" % target)
            targets.add(target)
    # Every creature has at most one creature that evolves into it, so a loop is a ring
    # with no way in: walking up from any creature of it comes back to that creature.
    parent = {t: c.id for c in creatures for t in c.branches}
    for c in creatures:
        cur = c.id
        for _ in range(len(creatures)):
            cur = parent.get(cur)
            if cur is None:
                break
            if cur == c.id:
                raise _creature_error(pack_id, c.id, c.name, "evolution chain loops")

    return Pack(folder, pack_id, name, source, dict(art), creatures, scale)


def _chain(pack, base):
    by_id = {c.id: c for c in pack.creatures}
    out = [by_id[base]]
    while out[-1].evolves_to != 0:
        out.append(by_id[out[-1].evolves_to])
    return out


def _bases(pack):
    targets = {t for c in pack.creatures for t in c.branches}
    return [c for c in pack.creatures if c.id not in targets]


def _depth_below(by_id, creature):
    """Creatures on the longest way down from this one, itself included."""
    return 1 + max((_depth_below(by_id, by_id[t]) for t in creature.branches), default=0)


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
    by_id = {c.id: c for c in pack.creatures}
    out = {}

    def walk(base_id, creature, stage):
        # stages: how many forms the longest way through this creature has.
        out[creature.id] = (base_id, stage, stage - 1 + _depth_below(by_id, creature))
        for target in creature.branches:
            walk(base_id, by_id[target], stage + 1)

    for base in _bases(pack):
        walk(base.id, base, 1)
    return out
