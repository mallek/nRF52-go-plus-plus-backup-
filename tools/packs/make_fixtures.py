#!/usr/bin/env python3
"""Regenerate tests/packs/*.pgpk. Run: python tools/packs/make_fixtures.py"""

import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)

from packfile import build_pack, rart_blob, write_pack  # noqa: E402
from art import load_art  # noqa: E402
from table import load_pack  # noqa: E402

OUT_DIR = os.path.join(ROOT, "tests", "packs")
SRC = os.path.join(OUT_DIR, "src")
CACHE = os.path.join(HERE, "cache")


def _limit_table():
    lines = ['format = 1', 'id = "limit"', 'name = "LIMIT"', '', '[art]', 'source = "shapes"', '']
    for i in range(1, 256):
        lines += ['[[creature]]', 'id = %d' % i, 'name = "C%03d"' % i, 'care = 1', 'px = 4',
                  'anims = ["idle"]', 'shiny = false', '']
    return "\n".join(lines)


def fixtures():
    """Returns {name: pack file bytes} without writing anything into the repo."""
    out = {}
    out["standin"] = build_pack(os.path.join(ROOT, "packs", "standin"), CACHE)[1]
    out["trio"] = build_pack(os.path.join(SRC, "trio"), CACHE)[1]
    pack = load_pack(os.path.join(SRC, "odd"))
    out["odd"] = write_pack(pack, load_art(pack, CACHE), extra_sections=((b"XTRA", b"\x01\x02\x03\x04\x05"),))
    # The trio with rich art named for two of its three creatures.
    pack = load_pack(os.path.join(SRC, "trio"))
    out["rich"] = write_pack(pack, load_art(pack, CACHE),
                             extra_sections=((b"RART", rart_blob("pmd", [(1, 25), (3, 1007)])),))
    out["solo"] = build_pack(os.path.join(SRC, "solo"), CACHE)[1]
    out["roster"] = build_pack(os.path.join(SRC, "roster"), CACHE)[1]
    with tempfile.TemporaryDirectory() as tmp:
        with open(os.path.join(tmp, "pack.toml"), "w", newline="\n") as f:
            f.write(_limit_table())
        out["limit"] = build_pack(tmp, CACHE)[1]
    return out


def main():
    for name, data in fixtures().items():
        with open(os.path.join(OUT_DIR, name + ".pgpk"), "wb") as f:
            f.write(data)
        print("%s.pgpk: %d bytes" % (name, len(data)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
