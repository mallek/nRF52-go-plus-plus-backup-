import os
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tools", "packs"))

import packfile  # noqa: E402
from art import ANIM_NAMES, _pack_bytes, load_art  # noqa: E402
from packfile import build_pack, read_pack, write_pack  # noqa: E402
from table import PackError, load_pack  # noqa: E402

STANDIN = os.path.join(ROOT, "packs", "standin")
ODD = os.path.join(HERE, "src", "odd")


def refuses(data):
    try:
        read_pack(data)
    except PackError:
        return True
    return False


def test_round_trip_standin():
    pack, data = build_pack(STANDIN, None)
    r = read_pack(data)
    assert (r["id"], r["name"], r["major"], r["minor"]) == ("standin", "SHAPES", 1, 0)
    assert [(c["id"], c["name"], c["care"], c["evolves_to"]) for c in r["creatures"]] == [
        (1, "DOT", 5, 2), (2, "BLOB", 10, 3), (3, "GLOB", 5, 0), (4, "PIP", 8, 5), (5, "POP", 5, 0), (6, "NUB", 5, 0)]
    assert [(c["line_base"], c["stage"], c["stages"]) for c in r["creatures"]] == [
        (1, 1, 3), (1, 2, 3), (1, 3, 3), (4, 1, 2), (4, 2, 2), (6, 1, 1)]
    assert [c["starter"] for c in r["creatures"]] == [True, True, True, True, True, False]
    assert [c["has_shiny"] for c in r["creatures"]] == [True] * 5 + [False]
    assert r["creatures"][5]["shiny_sprite"] == 0xFFFF
    assert r["lines"] == [{"base": 1, "final": 3, "starter": True}, {"base": 4, "final": 5, "starter": True},
                          {"base": 6, "final": 6, "starter": False}]
    art = load_art(pack, None)
    for c in r["creatures"]:
        pair = art[c["id"]]
        checks = [(c["sprite"], pair["normal"])]
        if pair["shiny"] is not None:
            checks.append((c["shiny_sprite"], pair["shiny"]))
        for idx, want in checks:
            got = r["sprites"][idx]
            assert got["palette"] == want["palette"]
            for name in ANIM_NAMES:
                a, b = got["anim"][name], want["anim"][name]
                if b is None:
                    assert a is None
                    continue
                assert (a["w"], a["h"], a["frames"], a["origin_x"], a["baseline"]) == (
                    b["w"], b["h"], len(b["frames"]), b["origin_x"], b["baseline"])
                assert a["ms"] == b["ms"]
                assert a["pixels"] == bytes(_pack_bytes(b))


def test_header_fields_and_crc():
    _, data = build_pack(STANDIN, None)
    assert data[:4] == b"PGPK" and int.from_bytes(data[8:12], "little") == len(data)
    zeroed = data[:12] + b"\0\0\0\0" + data[16:]
    assert int.from_bytes(data[12:16], "little") == zlib.crc32(zeroed)


def test_everything_is_aligned():
    r = read_pack(build_pack(STANDIN, None)[1])
    for tag, (off, _ln) in r["section_info"].items():
        assert off % 4 == 0, tag
    for s in r["sprites"]:
        assert s["palette_offset"] % 4 == 0
        for a in s["anim"].values():
            if a is not None:
                assert a["ms_offset"] % 4 == 0 and a["pixel_offset"] % 4 == 0


def test_shiny_that_shares_points_at_the_normal_blocks():
    r = read_pack(build_pack(STANDIN, None)[1])
    c = r["creatures"][0]
    n, s = r["sprites"][c["sprite"]], r["sprites"][c["shiny_sprite"]]
    assert s["anim"]["Idle"]["pixel_offset"] == n["anim"]["Idle"]["pixel_offset"] and s["palette"] != n["palette"]


def test_missing_animation_has_zero_frames():
    r = read_pack(build_pack(STANDIN, None)[1])
    nub = r["sprites"][r["creatures"][5]["sprite"]]
    assert nub["anim"]["Hop"] is None and nub["anim"]["Idle"]["frames"] == 2


def test_unknown_section_is_skipped():
    pack = load_pack(ODD)
    data = write_pack(pack, load_art(pack, None), extra_sections=[(b"XTRA", b"\x01\x02\x03\x04\x05")])
    r = read_pack(data)
    assert "XTRA" in r["sections"] and len(r["creatures"]) == 8
    assert len(data) % 4 == 0


def test_build_is_deterministic():
    assert build_pack(STANDIN, None)[1] == build_pack(STANDIN, None)[1]


def test_reader_refuses():
    data = build_pack(STANDIN, None)[1]
    assert refuses(data[:39])
    assert refuses(b"XGPK" + data[4:])
    major2 = bytearray(data)
    major2[4] = 2
    assert refuses(bytes(major2))
    assert refuses(data[:-1])
    flipped = bytearray(data)
    flipped[-8] ^= 0xFF
    assert refuses(bytes(flipped))
    assert not refuses(data)


def test_caps():
    old = packfile.MAX_SPRITE_BYTES
    packfile.MAX_SPRITE_BYTES = 64
    try:
        build_pack(STANDIN, None)
        assert False, "expected PackError"
    except PackError as e:
        msg = str(e)
        assert "art is" in msg and "the limit is 64" in msg and "creature 1 " in msg
    finally:
        packfile.MAX_SPRITE_BYTES = old
    old = packfile.MAX_IDLE_BYTES
    packfile.MAX_IDLE_BYTES = 40
    try:
        build_pack(STANDIN, None)
        assert False, "expected PackError"
    except PackError as e:
        assert "idle art is" in str(e) and "the limit is 40" in str(e)
    finally:
        packfile.MAX_IDLE_BYTES = old


if __name__ == "__main__":
    for name, fn in list(globals().items()):
        if name.startswith("test_") and callable(fn):
            fn()
    print("packfile: all passed")
