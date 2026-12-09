import os
import struct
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


def reseal(data):
    out = bytearray(data)
    out[12:16] = bytes(4)
    out[12:16] = zlib.crc32(bytes(out)).to_bytes(4, "little")
    return bytes(out)


def mutate(data, off, raw):
    out = bytearray(data)
    out[off:off + len(raw)] = raw
    return reseal(out)


def u16(v):
    return v.to_bytes(2, "little")


def u32(v):
    return v.to_bytes(4, "little")


def refuses_with(data, text):
    try:
        read_pack(data)
    except PackError as e:
        assert text in str(e), "wanted %r, got %r" % (text, str(e))
        return
    assert False, "expected PackError containing %r" % text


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
    zeroed = data[:12] + bytes(4) + data[16:]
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
    data = write_pack(pack, load_art(pack, None), extra_sections=[(b"XTRA", bytes([1, 2, 3, 4, 5]))])
    r = read_pack(data)
    assert "XTRA" in r["sections"] and len(r["creatures"]) == 8
    assert len(data) % 4 == 0


def test_rich_art_section():
    from packfile import rart_blob, rich_art_sections
    from table import Creature, Pack
    assert rich_art_sections(load_pack(STANDIN)) == []          # shapes have no rich art
    pack = Pack("x", "poke", "POKE", "pmd", {}, [Creature(1, "A", 5, 0, True, {"pmd": 25}),
                                                 Creature(2, "B", 5, 0, False, {"pmd": 1007})])
    (tag, blob), = rich_art_sections(pack)
    assert tag == b"RART"
    assert blob == b"pmd" + bytes(5) + bytes([2, 0, 0, 0, 1, 0, 25, 0, 2, 0, 0xEF, 0x03])
    assert rart_blob("pmd", [(1, 25)])[8:10] == bytes([1, 0])


def test_build_is_deterministic():
    assert build_pack(STANDIN, None)[1] == build_pack(STANDIN, None)[1]


def test_reader_refuses():
    data = build_pack(STANDIN, None)[1]
    r = read_pack(data)
    info = r["section_info"]
    c_off = info["CRTR"][0]
    s_off = info["SPRT"][0]
    rec0 = c_off + 8
    spr0 = s_off + 4
    refuses_with(data[:39], "shorter")
    refuses_with(mutate(data, 0, b"XGPK"), "magic")
    refuses_with(mutate(data, 4, u16(2)), "major")
    refuses_with(mutate(data, 8, u32(len(data) + 4)), "length")
    refuses_with(data[:-1], "length")
    flipped = bytearray(data)
    flipped[-8] ^= 0xFF
    refuses_with(bytes(flipped), "CRC")
    refuses_with(mutate(data, 40, b"XRTR"), "missing CRTR")
    refuses_with(mutate(data, 40 + 12, b"XPRT"), "missing CRTR or SPRT")
    refuses_with(mutate(data, 40 + 8, u32(len(data))), "outside the file")
    refuses_with(mutate(data, c_off, u16(0)), "no creatures")
    refuses_with(mutate(data, c_off, u16(1280)), "more than 1279")
    refuses_with(mutate(data, rec0, u16(0)), "creature id")
    refuses_with(mutate(data, rec0, u16(1280)), "creature id")
    refuses_with(mutate(data, rec0 + 2, u16(1280)), "evolves_to")
    refuses_with(mutate(data, rec0 + 4, u16(0)), "line base")
    refuses_with(mutate(data, rec0 + 22, u16(len(r["sprites"]))), "missing sprite")
    refuses_with(mutate(data, c_off + 8 + 6 * 28, u16(0)), "line id")
    refuses_with(mutate(data, spr0, u32(len(data) - 8)), "palette")
    refuses_with(mutate(data, spr0 + 4 + 12, u32(len(data) - 4)), "animation data")
    refuses_with(mutate(data, spr0 + 4 + 8, u32(len(data) - 2)), "animation data")
    refuses_with(mutate(data, s_off + 2, u16(16)), "record size")
    assert read_pack(data)["id"] == "standin"


def test_golden_bytes():
    # Reads the file with struct at the offsets the layout gives, without read_pack.
    data = build_pack(STANDIN, None)[1]
    assert data[16:24] == b"standin" + bytes(1) and data[24:36] == b"SHAPES" + bytes(6)
    assert struct.unpack_from("<HH", data, 36) == (3, 0)
    tag, c_off, _c_len = struct.unpack_from("<4sII", data, 40)
    assert tag == b"CRTR"
    assert struct.unpack_from("<HHHH", data, c_off) == (6, 28, 3, 6)
    rec = c_off + 8
    assert struct.unpack_from("<HHH", data, rec) == (1, 2, 1)
    assert struct.unpack_from("<BBBB", data, rec + 6) == (5, 3, 1, 3)
    assert data[rec + 10:rec + 22] == b"DOT" + bytes(9)
    assert struct.unpack_from("<HHH", data, rec + 22) == (0, 1, 0)
    assert struct.unpack_from("<HHBB", data, c_off + 8 + 6 * 28) == (1, 3, 1, 0)
    tag, s_off, _s_len = struct.unpack_from("<4sII", data, 52)
    assert tag == b"SPRT"
    assert struct.unpack_from("<HH", data, s_off) == (11, 84)
    sp = s_off + 4
    pal = struct.unpack_from("<I", data, sp)[0]
    assert pal % 4 == 0 and struct.unpack_from("<H", data, pal)[0] == 0
    w, h, frames, _ox, _base = struct.unpack_from("<BBBbB", data, sp + 4)
    assert 1 <= w <= 32 and 1 <= h <= 40 and frames == 2
    assert data[sp + 9:sp + 12] == bytes(3)
    ms_off, pix_off = struct.unpack_from("<II", data, sp + 12)
    assert ms_off % 4 == 0 and struct.unpack_from("<HH", data, ms_off) == (500, 500)
    assert pix_off % 4 == 0 and pix_off > ms_off
    # the sixth creature's sprite is index 10; its Hop record is all zero
    nub = s_off + 4 + 10 * 84
    assert data[nub + 4 + 16:nub + 4 + 32] == bytes(16)


def test_stage_scale_rides_in_the_header():
    # Bytes 38 and 39 were reserved zero; byte 38 is the stage scale, 0 = fit the stage.
    standin = build_pack(STANDIN, None)[1]
    assert read_pack(standin)["scale"] == 0 and standin[38:40] == bytes(2)
    trio = build_pack(os.path.join(HERE, "src", "trio"), None)[1]
    assert read_pack(trio)["scale"] == 2 and trio[38:40] == bytes([2, 0])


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


ROSTER = os.path.join(HERE, "src", "roster")


def test_roster_pack_file():
    pack, data = build_pack(ROSTER, None)
    got = read_pack(data)
    assert (got["major"], got["minor"]) == (1, 1)
    assert got["sprites"] == []
    assert [c["id"] for c in got["creatures"]] == [300, 301, 302, 310, 311, 312, 320]
    by_id = {c["id"]: c for c in got["creatures"]}
    assert by_id[310]["evolves_to"] == 311
    assert all(c["sprite"] == 0xFFFF and c["shiny_sprite"] == 0xFFFF for c in got["creatures"])
    assert [c["id"] for c in got["creatures"] if c["has_shiny"]] == [300, 320]
    assert got["branches"] == [(310, 311), (310, 312)]
    assert got["lines"] == [{"base": 300, "final": 302, "starter": True},
                            {"base": 310, "final": 311, "starter": True},
                            {"base": 320, "final": 320, "starter": True}]
    assert "RART" in got["sections"] and "BRCH" in got["sections"]
    # The committed fixture is this file.
    with open(os.path.join(HERE, "roster.pgpk"), "rb") as f:
        assert f.read() == data


def test_art_pack_file_is_still_format_1_0():
    for name in ("trio", "solo"):
        _pack, data = build_pack(os.path.join(HERE, "src", name), None)
        got = read_pack(data)
        assert (got["major"], got["minor"]) == (1, 0) and got["branches"] == []
        with open(os.path.join(HERE, name + ".pgpk"), "rb") as f:
            assert f.read() == data


def test_branch_rows_must_name_creatures():
    _pack, data = build_pack(ROSTER, None)
    got = read_pack(data)
    off, _ln = got["section_info"]["BRCH"]
    bad = bytearray(data)
    struct.pack_into("<H", bad, off + 4 + 2, 999)      # first row's target
    bad[12:16] = struct.pack("<I", zlib.crc32(bytes(bad[:12]) + b"\0\0\0\0" + bytes(bad[16:])))
    try:
        read_pack(bytes(bad))
    except PackError as e:
        assert "branch" in str(e)
        return
    raise AssertionError("no PackError for a bad branch row")


if __name__ == "__main__":
    for name, fn in list(globals().items()):
        if name.startswith("test_") and callable(fn):
            fn()
    print("packfile: all passed")
