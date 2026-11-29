import io
import os
import sys
import tempfile
from contextlib import redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tools", "packs"))

from PIL import Image  # noqa: E402

import art as gen_sprites  # noqa: E402
from art import (  # noqa: E402
    ANIM_NAMES, _pack_bytes, build_palette, idle_bytes, load_art, pack_animation,
    parse_anim_data, rgb565, same_indices, slice_frames, sprite_bytes,
)
from table import PackError, load_pack  # noqa: E402

STANDIN = os.path.join(ROOT, "packs", "standin")
TRIO = os.path.join(HERE, "src", "trio")

XML = """<?xml version="1.0"?>
<AnimData><ShadowSize>1</ShadowSize><Anims>
<Anim><Name>Idle</Name><Index>0</Index><FrameWidth>32</FrameWidth><FrameHeight>40</FrameHeight>
<Durations><Duration>12</Duration><Duration>8</Duration><Duration>8</Duration><Duration>8</Duration></Durations></Anim>
<Anim><Name>Hop</Name><Index>1</Index><FrameWidth>32</FrameWidth><FrameHeight>88</FrameHeight>
<Durations><Duration>4</Duration><Duration>4</Duration></Durations></Anim>
<Anim><Name>Sleep</Name><CopyOf>Idle</CopyOf></Anim>
</Anims></AnimData>
"""

RED = (255, 0, 0, 255)
GREEN = (0, 255, 0, 255)
BLUE = (0, 0, 255, 255)
CLEAR = (0, 0, 0, 0)


def blank(w=32, h=40):
    return Image.new("RGBA", (w, h), CLEAR)


def fill(img, x0, x1, y0, y1, color):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            img.putpixel((x, y), color)


def test_rgb565():
    assert rgb565(255, 255, 255) == 0xFFFF
    assert rgb565(0, 0, 0) == 0
    assert rgb565(255, 0, 0) == 0xF800
    assert rgb565(0, 255, 0) == 0x07E0
    assert rgb565(0, 0, 255) == 0x001F


def test_parse_anim_data():
    d = parse_anim_data(XML)
    assert d["Idle"]["w"] == 32 and d["Idle"]["h"] == 40
    assert d["Idle"]["ticks"] == [12, 8, 8, 8]
    assert d["Hop"]["w"] == 32 and d["Hop"]["h"] == 88
    assert d["Hop"]["ticks"] == [4, 4]


def test_parse_copy_of():
    d = parse_anim_data(XML)
    assert d["Sleep"]["w"] == 32 and d["Sleep"]["h"] == 40
    assert d["Sleep"]["ticks"] == [12, 8, 8, 8]
    assert d["Sleep"]["sheet"] == "Idle"
    assert d["Idle"]["sheet"] == "Idle"


def test_ticks_to_ms():
    assert gen_sprites.ticks_to_ms(12) == 200
    assert gen_sprites.ticks_to_ms(8) == 133
    assert abs(gen_sprites.TICK_MS - 1000 / 60) < 1e-9


def test_slice_rows():
    sheet = Image.new("RGBA", (64, 8 * 10), CLEAR)
    for row in range(8):
        fill(sheet, 0, 3, row * 10, row * 10 + 3, (row * 30, 10, 10, 255))
        fill(sheet, 32, 35, row * 10, row * 10 + 3, (row * 30, 99, 10, 255))
    f0 = slice_frames(sheet, 32, 10, 0)
    f2 = slice_frames(sheet, 32, 10, 2)
    assert len(f0) == 2 and len(f2) == 2
    assert f0[0].size == (32, 10)
    assert f0[0].getpixel((1, 1)) == (0, 10, 10, 255)
    assert f2[0].getpixel((1, 1)) == (60, 10, 10, 255)
    assert f2[1].getpixel((1, 1)) == (60, 99, 10, 255)
    one = Image.new("RGBA", (96, 10), CLEAR)
    fill(one, 64, 67, 0, 3, RED)
    f = slice_frames(one, 32, 10, 2)   # one row: row 2 does not exist, row 0 is used
    assert len(f) == 3
    assert f[2].getpixel((1, 1)) == RED
    assert len(slice_frames(one, 32, 10, 0)) == 3


def test_pack_crops_union():
    a = blank()
    b = blank()
    fill(a, 5, 8, 10, 12, RED)
    fill(b, 20, 25, 20, 30, RED)
    p = pack_animation([a, b])
    assert p["w"] == 25 - 5 + 1
    assert p["h"] == 30 - 10 + 1
    assert len(p["frames"]) == 2
    assert len(p["frames"][0]) == p["h"] and len(p["frames"][0][0]) == p["w"]
    assert p["frames"][0][0][0] == 1
    assert p["frames"][1][0][0] == 0


def test_origin_and_baseline():
    a = blank()
    b = blank()
    fill(a, 10, 21, 20, 30, RED)
    fill(b, 10, 21, 22, 35, RED)
    p = pack_animation([a, b])
    assert p["origin_x"] == 16 - 10
    assert p["baseline"] == 36 - 20
    assert p["h"] == 36 - 20


def test_palette_shared():
    a = blank()
    b = blank()
    fill(a, 0, 1, 0, 0, RED)
    fill(a, 2, 3, 0, 0, GREEN)
    fill(a, 4, 5, 0, 0, BLUE)
    fill(b, 0, 1, 0, 0, RED)
    fill(b, 2, 3, 0, 0, GREEN)
    fill(b, 4, 5, 0, 0, (9, 9, 9, 255))
    fill(b, 6, 7, 0, 0, (200, 200, 0, 255))
    pal = build_palette([a, b])
    assert pal[0] is None
    assert len(pal) - 1 == 5
    assert pal[1] == (255, 0, 0)


def test_palette_reduced():
    img = blank(64, 40)
    for x in range(40):
        img.putpixel((x, 0), (x * 6, 255 - x * 6, (x * 37) % 256, 255))
    pal = quiet(build_palette, [img])
    assert len(pal) - 1 <= 15
    p = pack_animation([img], palette=pal)
    for row in p["frames"][0]:
        for v in row:
            assert 0 <= v <= 15


def test_alpha_cutoff():
    a = blank()
    a.putpixel((3, 3), (255, 0, 0, 127))
    a.putpixel((4, 3), (255, 0, 0, 128))
    p = pack_animation([a])
    assert p["w"] == 1


def _pair(recolor, move=False):
    a = blank()
    fill(a, 4, 9, 4, 9, RED)
    fill(a, 6, 7, 6, 7, GREEN)
    b = blank()
    c1, c2 = ((0, 0, 255, 255), (255, 255, 0, 255)) if recolor else (RED, GREEN)
    fill(b, 4, 9, 4, 9, c1)
    fill(b, 6, 7, 6, 7, c2)
    if move:
        b.putpixel((9, 9), CLEAR)
        b.putpixel((10, 9), c1)
    return a, b


def _anims(img):
    pal = build_palette([img])
    return {"Idle": pack_animation([img], palette=pal)}


def test_shiny_palette_only():
    a, b = _pair(True)
    assert same_indices(_anims(a), _anims(b)) is True
    a, b = _pair(True, move=True)
    assert same_indices(_anims(a), _anims(b)) is False


def raw_sprite(dex, shiny, skip=()):
    frames = {}
    ms = {}
    for name in gen_sprites.ANIM_NAMES:
        if name in skip:
            frames[name] = None
            ms[name] = None
            continue
        img = blank()
        fill(img, 8, 20, 10, 30, (dex, 100 + (50 if shiny else 0), 5, 255))
        frames[name] = [img]
        ms[name] = [200]
    return {"dex": dex, "shiny": shiny, "frames": frames, "ms": ms}


def png_bytes(img):
    import io
    buf = io.BytesIO()
    img.save(buf, "PNG")
    return buf.getvalue()


def fake_fetch_factory(missing=()):
    calls = []

    def fetch(url):
        calls.append(url)
        for m in missing:
            if m in url:
                raise OSError("404")
        if url.endswith("AnimData.xml"):
            return XML_FULL.encode()
        sheet = Image.new("RGBA", (64, 8 * 40), CLEAR)
        for row in range(8):
            fill(sheet, 10, 20, row * 40 + 10, row * 40 + 30, RED)
            fill(sheet, 42, 52, row * 40 + 10, row * 40 + 30, RED)
        return png_bytes(sheet)

    return fetch, calls


XML_FULL = """<AnimData><Anims>
<Anim><Name>Idle</Name><FrameWidth>32</FrameWidth><FrameHeight>40</FrameHeight><Durations><Duration>12</Duration><Duration>12</Duration></Durations></Anim>
<Anim><Name>Hop</Name><FrameWidth>32</FrameWidth><FrameHeight>40</FrameHeight><Durations><Duration>6</Duration><Duration>6</Duration></Durations></Anim>
<Anim><Name>Sleep</Name><FrameWidth>32</FrameWidth><FrameHeight>40</FrameHeight><Durations><Duration>6</Duration><Duration>6</Duration></Durations></Anim>
<Anim><Name>Walk</Name><FrameWidth>32</FrameWidth><FrameHeight>40</FrameHeight><Durations><Duration>6</Duration><Duration>6</Duration></Durations></Anim>
</Anims></AnimData>"""


URL = "http://x/sprite/"


def quiet(fn, *a, **kw):
    with redirect_stdout(io.StringIO()):
        return fn(*a, **kw)


def test_collect_missing_sheet_and_eat():
    fetch, calls = fake_fetch_factory(missing=("Hop-Anim",))
    with tempfile.TemporaryDirectory() as d:
        raw = quiet(gen_sprites.load_raw_sprite, 4, 4, False, URL, d, fetch)
        assert raw is not None
        assert raw["frames"]["Hop"] is None      # download failed
        assert raw["frames"]["Eat"] is None      # not in AnimData
        assert len(raw["frames"]["Idle"]) == 2
        assert raw["ms"]["Idle"] == [200, 200]
        assert any("/0004/Idle-Anim.png" in u for u in calls)
        n = len(calls)
        quiet(gen_sprites.load_raw_sprite, 4, 4, False, URL, d, fetch)   # second run: cache hit for what exists
        assert len(calls) < 2 * n
        assert os.path.exists(os.path.join(d, "pmd", "0004", "AnimData.xml"))
        sraw = quiet(gen_sprites.load_raw_sprite, 4, 4, True, URL, d, fetch)
        assert any("/0004/0000/0001/Idle-Anim.png" in u for u in calls)
        assert os.path.exists(os.path.join(d, "pmd", "0004", "shiny", "Idle-Anim.png"))
        assert sraw is not None


SHEET_TOML = """format = 1
id = "sh"
name = "SH"

[art]
source = "sheets"

[[creature]]
id = 1
name = "A"
care = 1
%s
"""


def sheet_pack(creature_extra, strips=None):
    d = tempfile.mkdtemp()
    os.makedirs(os.path.join(d, "art"))
    for fname, img in (strips or {}).items():
        img.save(os.path.join(d, "art", fname))
    with open(os.path.join(d, "pack.toml"), "w") as f:
        f.write(SHEET_TOML % creature_extra)
    return load_pack(d)


def strip(c1, c2):
    img = Image.new("RGBA", (8, 4), CLEAR)
    fill(img, 0, 3, 0, 3, c1)
    fill(img, 4, 7, 0, 3, c2)
    return img


IDLE_TOML = """[creature.sheets]
idle = { file = "art/a.png", frame_w = 4, frame_h = 4, ms = [100, 300] }
"""


def test_shapes_default_matches_old_dummy():
    art = load_art(load_pack(STANDIN), cache_dir=None)
    s = art[1]["normal"]
    assert [n for n in ANIM_NAMES if s["anim"][n]] == ANIM_NAMES
    assert (s["anim"]["Idle"]["w"], len(s["anim"]["Idle"]["frames"])) == (24, 2)
    assert art[1]["shiny"]["shares"] is True
    assert art[6]["shiny"] is None and [n for n in ANIM_NAMES if art[6]["normal"]["anim"][n]] == ["Idle"]
    assert s["dex"] == 1


def test_shapes_px_scales():
    a = load_art(load_pack(TRIO), cache_dir=None)[1]["normal"]["anim"]["Idle"]
    assert a["w"] <= 8 and a["h"] <= 10


def test_sheets_source_reads_strips_from_the_folder():
    pack = sheet_pack(IDLE_TOML, {"a.png": strip(RED, GREEN)})
    s = load_art(pack, None)[1]["normal"]
    idle = s["anim"]["Idle"]
    assert len(idle["frames"]) == 2
    assert idle["ms"] == [100, 300]
    assert idle["frames"][0] != idle["frames"][1]
    assert load_art(pack, None)[1]["shiny"] is None


def test_sheets_shiny_that_differs_only_in_color_shares_pixels():
    extra = IDLE_TOML + """[creature.shiny_sheets]
idle = { file = "art/b.png", frame_w = 4, frame_h = 4, ms = [100, 300] }
"""
    pack = sheet_pack(extra, {"a.png": strip(RED, GREEN), "b.png": strip(BLUE, (9, 9, 9, 255))})
    art = load_art(pack, None)
    assert art[1]["shiny"]["shares"] is True


def expect_error(pack, text):
    try:
        load_art(pack, None)
    except PackError as e:
        assert text in str(e), str(e)
        assert str(e).startswith("pack sh: creature 1 (A): ")
        return
    raise AssertionError("no PackError for " + text)


def one_sheet(anim, fname, fw, fh):
    return '[creature.sheets]\n%s = { file = "%s", frame_w = %d, frame_h = %d, ms = [1] }\n' % (
        anim, fname, fw, fh)


def test_sheets_errors():
    png = {"a.png": strip(RED, GREEN)}
    expect_error(sheet_pack(one_sheet("hop", "art/a.png", 4, 4), png), "has no idle art")
    expect_error(sheet_pack(one_sheet("idle", "art/x.png", 4, 4)), "sheet not found: art/x.png")
    expect_error(sheet_pack(one_sheet("idle", "art/a.png", 300, 4), png),
                 "frame is larger than 255 pixels")
    expect_error(sheet_pack(one_sheet("fly", "art/a.png", 4, 4), png), "unknown animation fly")
    wide = {"a.png": Image.new("RGBA", (256, 1), RED)}
    expect_error(sheet_pack(one_sheet("idle", "art/a.png", 1, 1), wide), "more than 255 frames")


PMD_TOML = """format = 1
id = "pm"
name = "PM"

[art]
source = "pmd"
base_url = "http://x/sprite/"
shiny = true

[[creature]]
id = 9
name = "A"
care = 1
pmd = 4
"""


def test_pmd_source_uses_the_tables_address_and_number():
    d = tempfile.mkdtemp()
    with open(os.path.join(d, "pack.toml"), "w") as f:
        f.write(PMD_TOML)
    fetch, calls = fake_fetch_factory()
    with tempfile.TemporaryDirectory() as cache:
        art = quiet(load_art, load_pack(d), cache, fetch)
    assert "http://x/sprite/0004/AnimData.xml" in calls
    assert "http://x/sprite/0004/0000/0001/AnimData.xml" in calls
    assert art[9]["normal"]["dex"] == 9 and art[9]["shiny"]["shares"] is True
    assert all(u.startswith("http://x/sprite/") for u in calls)


def test_sizes():
    s = load_art(load_pack(TRIO), cache_dir=None)[1]["normal"]
    assert idle_bytes(s) == sprite_bytes(s)
    assert sprite_bytes(s) == 32 + 2 * len(s["anim"]["Idle"]["frames"]) + len(_pack_bytes(s["anim"]["Idle"]))
    full = load_art(load_pack(STANDIN), cache_dir=None)[1]
    assert sprite_bytes(full["shiny"]) == 32
    assert idle_bytes(full["normal"]) < sprite_bytes(full["normal"])


if __name__ == "__main__":
    for name, fn in list(globals().items()):
        if name.startswith("test_") and callable(fn):
            fn()
    print("art: all passed")
