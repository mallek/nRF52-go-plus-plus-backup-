import io
import os
import sys
import tempfile
import zlib
from contextlib import redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tools", "packs"))

from PIL import Image  # noqa: E402

import rich_art  # noqa: E402
from rich_art import (  # noqa: E402
    ROLES, Sheets, assign_roles, build_creature, file_name, load_animations, read_file,
    wanted_names, write_file,
)

RED = (200, 30, 30, 255)
BLUE = (30, 30, 200, 255)


def _anim_xml(name, w, h, ticks):
    d = "".join("<Duration>%d</Duration>" % t for t in ticks)
    return ("<Anim><Name>%s</Name><FrameWidth>%d</FrameWidth><FrameHeight>%d</FrameHeight>"
            "<Durations>%s</Durations></Anim>" % (name, w, h, d))


def _sheet(w, h, frames, rows, color, body_w=10, body_h=12):
    """Each cell holds a body_w x body_h block standing at the cell's centre; frame n of row r
    carries one marker pixel of another color at (n, r) inside the block."""
    im = Image.new("RGBA", (w * frames, h * rows), (0, 0, 0, 0))
    for r in range(rows):
        for f in range(frames):
            x0 = f * w + w // 2 - body_w // 2
            y0 = r * h + h // 2 - body_h // 2
            for y in range(body_h):
                for x in range(body_w):
                    im.putpixel((x0 + x, y0 + y), color)
            im.putpixel((x0 + f, y0 + r), BLUE)
    return im


def _make_sprites(folder, number=25, wide=False):
    d = os.path.join(folder, "%04d" % number)
    os.makedirs(d)
    anims = [("Idle", 32, 40, [10, 20], 8), ("Walk", 32, 40, [6, 6, 6], 8), ("Hop", 32, 64, [3, 3], 8),
             ("Sleep", 32, 32, [30, 30], 1), ("Pose", 32, 40, [6, 6], 8), ("Hurt", 48, 48, [2, 8], 8)]
    xml = "<AnimData><Anims>" + "".join(_anim_xml(n, w, h, t) for n, w, h, t, _r in anims)
    xml += "<Anim><Name>Nod</Name><CopyOf>Pose</CopyOf></Anim>"
    if wide:
        xml += _anim_xml("Dance", 96, 40, [5, 5])
    xml += "</Anims></AnimData>"
    with open(os.path.join(d, "AnimData.xml"), "w") as f:
        f.write(xml)
    for n, w, h, t, rows in anims:
        _sheet(w, h, len(t), rows, RED).save(os.path.join(d, "%s-Anim.png" % n))
    if wide:
        _sheet(96, 40, 2, 1, RED, body_w=80).save(os.path.join(d, "Dance-Anim.png"))
    return d


def _load(folder, number=25):
    return load_animations(Sheets(number, False, folder, "", None, None), wanted_names())


def test_roles_are_in_firmware_order():
    assert ROLES[0] == "IDLE" and ROLES[1] == "WALK" and ROLES[8] == "FAINT" and ROLES[14] == "EVOLVE"
    assert len(ROLES) == 15
    assert set(rich_art.POOLS) == set(ROLES)


def test_load_takes_eight_facings_only_for_idle_and_walk():
    with tempfile.TemporaryDirectory() as tmp:
        _make_sprites(tmp)
        anims = _load(tmp)
    assert len(anims["Idle"]["facings"]) == 8
    assert len(anims["Walk"]["facings"]) == 8
    assert len(anims["Hop"]["facings"]) == 1
    assert len(anims["Sleep"]["facings"]) == 1
    assert anims["Idle"]["ms"] == [167, 333]
    # The copy has its own name and its own hold: Pose ends in a held pose, Nod does not.
    assert anims["Nod"]["ms"] == [100, 100] and anims["Pose"]["ms"] == [100, 1000]
    assert "Eat" not in anims


def test_file_round_trip():
    with tempfile.TemporaryDirectory() as tmp:
        _make_sprites(tmp)
        kept, dropped, palette, lookup = build_creature(_load(tmp), 3)
    assert dropped == []
    masks, pools = assign_roles(kept)
    assert pools["IDLE"] == ["Idle"] and pools["JUMP"] == ["Hop"]
    assert pools["HAPPY"] == ["Pose", "Nod", "Hop"]
    assert pools["SAD"] == ["Hurt"]          # the fallback, as nothing in the pool is there
    assert pools["EAT"] == ["Nod"]
    assert pools["FAINT"] == [] and pools["WAKE"] == []
    data = write_file("pokemon", 25, True, kept, palette, lookup, masks)
    got = read_file(data)
    assert got["pack"] == "pokemon" and got["creature"] == 25 and got["shiny"] is True
    assert got["palette"][0] == 0 and got["palette"][1] != 0 and got["palette"][2] != 0
    names = [a["name"] for a in got["anims"]]
    assert names == ["Idle", "Walk", "Hop", "Nod", "Pose", "Hurt", "Sleep"] or sorted(names) == sorted(
        ["Idle", "Walk", "Hop", "Nod", "Pose", "Hurt", "Sleep"])
    idle = next(a for a in got["anims"] if a["name"] == "Idle")
    assert idle["facings"] == 8 and idle["frames"] == 2 and idle["ms"] == [167, 333]
    assert idle["w"] == 10 and idle["h"] == 12 and idle["origin_x"] == 5 and idle["baseline"] == 12
    assert idle["roles"] == ["IDLE"]
    # Facing 3, frame 1: the marker is at column 1, row 3 of the crop, in the second color.
    px = idle["pixels"][3][1]
    row = px[3 * 5:4 * 5]
    assert row[0] == 0x12 and row[1] == 0x11
    assert px[0] == 0x11
    hop = next(a for a in got["anims"] if a["name"] == "Hop")
    assert hop["facings"] == 1 and set(hop["roles"]) == {"JUMP", "PLAY", "HAPPY"}
    # The checksum is the plain CRC-32 of the file with its own field zeroed.
    assert zlib.crc32(data[:12] + b"\0\0\0\0" + data[16:]) == int.from_bytes(data[12:16], "little")


def test_bad_files_are_refused():
    with tempfile.TemporaryDirectory() as tmp:
        _make_sprites(tmp)
        kept, _d, palette, lookup = build_creature(_load(tmp), 3)
    data = bytearray(write_file("pokemon", 25, False, kept, palette, lookup, assign_roles(kept)[0]))
    data[-1] ^= 1
    for bad in (bytes(data), bytes(data[:-1]), b"XXXX" + bytes(data[4:])):
        try:
            read_file(bad)
            assert False, "accepted a bad file"
        except ValueError:
            pass


def test_too_wide_for_the_stage_is_left_out():
    with tempfile.TemporaryDirectory() as tmp:
        _make_sprites(tmp, wide=True)
        kept, dropped, _p, _l = build_creature(_load(tmp), 3)
        assert [n for n, _why in dropped] == ["Dance"]
        assert "Dance" not in [k["name"] for k in kept]
        # At a smaller scale it fits.
        kept, dropped, _p, _l = build_creature(_load(tmp), 1)
        assert dropped == [] and "Dance" in [k["name"] for k in kept]


def test_stage_times():
    from rich_art import stage_times
    assert stage_times("Idle", [33, 200]) == [33, 200]              # kept as drawn
    assert stage_times("Rotate", [33, 33, 100]) == [80, 80, 100]    # no frame is skipped
    assert stage_times("LookUp", [100, 100, 100]) == [100, 100, 1300]   # the pose is held


def test_grounded_frames_stand_on_one_line():
    from rich_art import ground_frames
    cell = lambda top: _sheet(20, 30, 1, 1, RED, body_w=6, body_h=8).crop((0, 0, 20, 30)).transform(
        (20, 30), Image.Transform.AFFINE, (1, 0, 0, 0, 1, -top))
    low, high = cell(5), cell(-4)
    got = ground_frames([[low, high]])
    boxes = [g.getchannel("A").getbbox() for g in got[0]]
    assert boxes[0][3] == boxes[1][3]                    # same ground
    assert boxes[0][3] - boxes[0][1] == boxes[1][3] - boxes[1][1] == 8     # nothing cut off
    assert got[0][0] is low                               # the lowest one is untouched


def test_names():
    assert file_name(25, False) == "025.PGA"
    assert file_name(7, True) == "007S.PGA"


def test_main_writes_the_card_folder():
    with tempfile.TemporaryDirectory() as tmp:
        sprites = os.path.join(tmp, "sprite")
        _make_sprites(sprites, number=25)
        pack = os.path.join(tmp, "mypack")
        os.makedirs(pack)
        with open(os.path.join(pack, "pack.toml"), "w") as f:
            f.write('format = 1\nid = "mypack"\nname = "MY PACK"\n\n[art]\nsource = "pmd"\n'
                    'base_url = "http://example.invalid/"\nshiny = false\n\n'
                    '[[creature]]\nid = 1\nname = "ONE"\ncare = 5\nstarter = true\npmd = 25\n')
        out = os.path.join(tmp, "card")
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = rich_art.main(["--out", out, "--sprites", sprites, pack])
        assert rc == 0, buf.getvalue()
        path = os.path.join(out, "PGACHI", "MYPACK", "001.PGA")
        with open(path, "rb") as f:
            got = read_file(f.read())
        assert got["pack"] == "mypack" and got["creature"] == 1
        assert "001.PGA" in buf.getvalue()


if __name__ == "__main__":
    for name, fn in list(globals().items()):
        if name.startswith("test_") and callable(fn):
            fn()
    print("rich_art: all passed")
