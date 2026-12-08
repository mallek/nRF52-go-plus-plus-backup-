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
from rich_art import Sheets, build_one, file_name, load_animations, read_file  # noqa: E402

RED = (200, 30, 30, 255)
BLUE = (30, 30, 200, 255)


def _anim_xml(name, w, h, ticks):
    d = "".join("<Duration>%d</Duration>" % t for t in ticks)
    return ("<Anim><Name>%s</Name><FrameWidth>%d</FrameWidth><FrameHeight>%d</FrameHeight>"
            "<Durations>%s</Durations></Anim>" % (name, w, h, d))


def _sheet(w, h, frames, rows, color, body_w=10, body_h=12, rise=0):
    """Each cell holds a body_w x body_h block at the cell's centre; frame n of row r carries
    one marker pixel of another color at (n, r) inside the block. With rise, frame n stands
    n * rise rows higher than frame 0."""
    im = Image.new("RGBA", (w * frames, h * rows), (0, 0, 0, 0))
    for r in range(rows):
        for f in range(frames):
            x0 = f * w + w // 2 - body_w // 2
            y0 = r * h + h // 2 - body_h // 2 - f * rise
            for y in range(body_h):
                for x in range(body_w):
                    im.putpixel((x0 + x, y0 + y), color)
            im.putpixel((x0 + f, y0 + r), BLUE)
    return im


def _make_sprites(folder, number=25, shiny=False, huge=False):
    d = os.path.join(folder, "%04d" % number)
    if shiny:
        d = os.path.join(d, "0000", "0001")
    os.makedirs(d)
    anims = [("Idle", 32, 40, [10, 20], 8, 0), ("Walk", 32, 40, [6, 6, 6], 8, 0), ("Hop", 32, 64, [3, 3], 8, 5),
             ("Sleep", 32, 32, [30, 30], 1, 0), ("Pose", 32, 40, [6, 6], 8, 0), ("Zap", 48, 48, [2, 8], 8, 0)]
    xml = "<AnimData><Anims>" + "".join(_anim_xml(n, w, h, t) for n, w, h, t, _r, _u in anims)
    xml += "<Anim><Name>Nod</Name><CopyOf>Pose</CopyOf></Anim>"
    xml += "<Anim><Name>ZapTwo</Name><CopyOf>Zap</CopyOf></Anim>"
    if huge:
        xml += _anim_xml("Lunge", 250, 200, [5, 5, 5])
        xml += _anim_xml("Wide", 250, 200, [5])
    xml += "</Anims></AnimData>"
    with open(os.path.join(d, "AnimData.xml"), "w") as f:
        f.write(xml)
    for n, w, h, t, rows, rise in anims:
        _sheet(w, h, len(t), rows, RED, rise=rise).save(os.path.join(d, "%s-Anim.png" % n))
    if huge:
        _sheet(250, 200, 3, 8, RED, body_w=240, body_h=190).save(os.path.join(d, "Lunge-Anim.png"))
        # Small when it faces the viewer, huge in the other seven facings.
        wide = _sheet(250, 200, 1, 8, RED, body_w=240, body_h=190)
        wide.paste(_sheet(250, 200, 1, 1, RED), (0, 0))
        wide.save(os.path.join(d, "Wide-Anim.png"))
    return d


def _build(tmp, **kw):
    _make_sprites(tmp, **kw)
    data, names, dropped = build_one("pmd", 25, False, tmp)
    return read_file(data), names, dropped, data


def test_file_round_trip():
    with tempfile.TemporaryDirectory() as tmp:
        got, names, dropped, data = _build(tmp)
    assert dropped == []
    assert got["set"] == "pmd" and got["number"] == 25 and got["shiny"] is False
    assert got["palette"][0] == 0 and got["palette"][1] != 0 and got["palette"][2] != 0
    # The ones the firmware uses first, then the rest; a copy it has no use for is left out.
    assert names == ["Idle", "Walk", "Hop", "Sleep", "Nod", "Pose", "Zap"]
    idle = got["anims"][0]
    assert idle["facings"] == 8 and idle["frames"] == 2
    assert idle["ms"] == [167, 333]            # the sheet's own times: the firmware does the pacing
    assert idle["w"] == 10 and idle["h"] == 12 and idle["origin_x"] == 5 and idle["baseline"] == 12
    assert idle["gaps"] == [[0, 0]] * 8
    # Facing 3, frame 1: the marker is at column 1, row 3 of the crop, in the second color.
    px = idle["pixels"][3][1]
    assert px[3 * 5:4 * 5][:2] == bytes([0x12, 0x11])
    assert px[0] == 0x11
    # A copy with a use keeps its own name and shares the pixels.
    nod = got["anims"][4]
    pose = got["anims"][5]
    assert nod["name"] == "Nod" and nod["pixels"] == pose["pixels"] and nod["ms"] == pose["ms"]
    # The checksum is the plain CRC-32 of the file with its own field zeroed.
    assert zlib.crc32(data[:12] + b"\0\0\0\0" + data[16:]) == int.from_bytes(data[12:16], "little")


def test_gaps_say_how_far_a_frame_is_from_the_ground():
    with tempfile.TemporaryDirectory() as tmp:
        got, _n, _d, _data = _build(tmp)
    hop = got["anims"][2]
    assert hop["name"] == "Hop" and hop["h"] == 17      # 12 rows of body, the second frame 5 higher
    assert hop["gaps"][0] == [0, 5]
    # The pixels are as drawn: frame 1 sits at the top of the crop, frame 0 at the bottom.
    row_bytes = 5
    assert hop["pixels"][0][0][:row_bytes] == bytes(row_bytes)
    assert hop["pixels"][0][1][-row_bytes:] == bytes(row_bytes)


def test_odd_width_has_a_clean_pad_column():
    with tempfile.TemporaryDirectory() as tmp:
        d = _make_sprites(tmp)
        _sheet(32, 40, 2, 8, RED, body_w=9).save(os.path.join(d, "Idle-Anim.png"))
        data, _n, _dr = build_one("pmd", 25, False, tmp)
    idle = read_file(data)["anims"][0]
    assert idle["w"] == 9
    for facing in idle["pixels"]:
        for frame in facing:
            for y in range(idle["h"]):
                assert frame[y * 5 + 4] & 0x0F == 0


def test_too_big_falls_back_to_one_facing_then_out():
    with tempfile.TemporaryDirectory() as tmp:
        got, names, dropped, _data = _build(tmp, huge=True)
    assert "Wide" in names
    wide = next(a for a in got["anims"] if a["name"] == "Wide")
    assert wide["facings"] == 1 and wide["w"] == 10     # eight facings would not fit the buffer
    assert [n for n, _why in dropped] == ["Lunge"]


def test_bad_files_are_refused():
    with tempfile.TemporaryDirectory() as tmp:
        _g, _n, _d, data = _build(tmp)
    bad = bytearray(data)
    bad[-1] ^= 1
    for b in (bytes(bad), data[:-1], b"XXXX" + data[4:]):
        try:
            read_file(b)
            assert False, "accepted a bad file"
        except ValueError:
            pass


def test_no_idle_no_file():
    with tempfile.TemporaryDirectory() as tmp:
        d = _make_sprites(tmp)
        os.remove(os.path.join(d, "Idle-Anim.png"))
        got = build_one("pmd", 25, False, tmp)
    assert got[0] is None and "Idle" in got[1]


def test_names():
    assert file_name(25, False) == "0025.PGA"
    assert file_name(1007, True) == "1007S.PGA"


def test_main_all_writes_the_card_folder():
    with tempfile.TemporaryDirectory() as tmp:
        sprites = os.path.join(tmp, "sprite")
        _make_sprites(sprites, number=25)
        _make_sprites(sprites, number=25, shiny=True)
        _make_sprites(sprites, number=7)
        out = os.path.join(tmp, "card")
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = rich_art.main(["--out", out, "--sprites", sprites, "--all", "--jobs", "1"])
        assert rc == 0, buf.getvalue()
        folder = os.path.join(out, "PGACHI", "PMD")
        assert sorted(os.listdir(folder)) == ["0007.PGA", "0025.PGA", "0025S.PGA"]
        with open(os.path.join(folder, "0025S.PGA"), "rb") as f:
            got = read_file(f.read())
        assert got["number"] == 25 and got["shiny"] is True


def test_main_pack_builds_its_roster():
    with tempfile.TemporaryDirectory() as tmp:
        sprites = os.path.join(tmp, "sprite")
        _make_sprites(sprites, number=25)
        _make_sprites(sprites, number=7)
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
        assert os.listdir(os.path.join(out, "PGACHI", "PMD")) == ["0025.PGA"]


if __name__ == "__main__":
    for name, fn in list(globals().items()):
        if name.startswith("test_") and callable(fn):
            fn()
    print("rich_art: all passed")
