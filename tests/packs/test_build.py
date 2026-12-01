import contextlib
import io
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tools", "packs"))

import build_packs  # noqa: E402
import make_fixtures  # noqa: E402
from build_packs import check_size, render_header  # noqa: E402
from packfile import read_pack  # noqa: E402

STANDIN = os.path.join(ROOT, "packs", "standin")
TRIO = os.path.join(HERE, "src", "trio")


def run_main(args):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = build_packs.main(args)
    return rc, buf.getvalue()


def test_check_size_levels():
    build_packs.BOARD_PACK_BUDGET["t"] = 1000
    assert check_size("t", [("a", 400), ("b", 500)])[0] == "ok"            # exactly 90 percent is ok
    level, msg = check_size("t", [("a", 401), ("b", 500)])
    assert level == "warn" and msg == "warning: packs use 901 of 1000 bytes on board t (over 90 percent)"
    level, msg = check_size("t", [("a", 300), ("b", 701)])
    assert level == "error" and msg == ("error: packs do not fit: board t has 1000 bytes for packs, "
                                        "these need 1001. Largest: b (701 bytes)")


def test_header_holds_each_pack_in_order():
    h = render_header([("standin", b"\x01\x02"), ("trio", b"\x03")])
    assert "alignas(4) static const uint8_t PP_GACHI_BAKED_0[] = {0x01, 0x02};" in h
    assert "PP_GACHI_BAKED_COUNT = 2;" in h and h.index("PP_GACHI_BAKED_0,") < h.index("PP_GACHI_BAKED_1,")


def test_main_writes_files_and_header():
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, "h", "x.h")
        os.makedirs(os.path.dirname(out))
        bdir = os.path.join(tmp, "b", "packs")
        rc, text = run_main(["--board", "clue", "--out", out, "--build-dir", bdir,
                             "--cache", os.path.join(tmp, "cache"), STANDIN, TRIO])
        assert rc == 0, text
        assert os.path.isfile(os.path.join(bdir, "standin.pgpk"))
        assert os.path.isfile(os.path.join(bdir, "trio.pgpk"))
        with open(out) as f:
            assert "PP_GACHI_BAKED_COUNT = 2;" in f.read()
        lines = text.splitlines()
        assert lines[0].startswith("pack standin: ") and lines[0].endswith(" bytes, 6 creatures")
        assert lines[1].startswith("pack trio: ") and lines[1].endswith(" bytes, 3 creatures")
        assert lines[2].startswith("total: ") and lines[2].endswith(" bytes on board clue")
        with open(os.path.join(bdir, "standin.pgpk"), "rb") as f:
            assert read_pack(f.read())["id"] == "standin"


def test_main_over_budget_writes_no_header():
    old = build_packs.BOARD_PACK_BUDGET["clue"]
    build_packs.BOARD_PACK_BUDGET["clue"] = 100
    try:
        with tempfile.TemporaryDirectory() as tmp:
            out = os.path.join(tmp, "x.h")
            bdir = os.path.join(tmp, "b")
            rc, text = run_main(["--board", "clue", "--out", out, "--build-dir", bdir, STANDIN])
            assert rc == 1
            assert "error: packs do not fit: board clue has 100 bytes for packs" in text
            assert not os.path.exists(out)
            assert not os.path.exists(bdir)
    finally:
        build_packs.BOARD_PACK_BUDGET["clue"] = old


def test_main_accepts_xiao147_and_reports_its_budget():
    budget = build_packs.BOARD_PACK_BUDGET["xiao147"]
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, "x.h")
        rc, text = run_main(["--board", "xiao147", "--out", out, "--build-dir", os.path.join(tmp, "b"),
                             "--cache", os.path.join(tmp, "cache"), STANDIN])
        assert rc == 0, text
        assert (" of %d bytes on board xiao147" % budget) in text
        assert os.path.isfile(out)


def test_xiao147_over_budget_errors():
    old = build_packs.BOARD_PACK_BUDGET["xiao147"]
    build_packs.BOARD_PACK_BUDGET["xiao147"] = 100
    try:
        with tempfile.TemporaryDirectory() as tmp:
            out = os.path.join(tmp, "x.h")
            rc, text = run_main(["--board", "xiao147", "--out", out, "--build-dir", os.path.join(tmp, "b"), STANDIN])
            assert rc == 1
            assert "error: packs do not fit: board xiao147 has 100 bytes for packs" in text
            assert not os.path.exists(out)
    finally:
        build_packs.BOARD_PACK_BUDGET["xiao147"] = old


def test_main_refuses_five_packs_duplicate_ids_and_unknown_board():
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, "x.h")
        base = ["--out", out, "--build-dir", os.path.join(tmp, "b")]
        rc, text = run_main(["--board", "clue"] + base + [TRIO] * 5)
        assert rc == 1 and "at most 4 packs in one build" in text
        rc, text = run_main(["--board", "clue"] + base + [STANDIN, TRIO, TRIO])
        assert rc == 1 and "pack id trio is used twice" in text
        rc, text = run_main(["--board", "nope"] + base + [TRIO])
        assert rc == 1 and "unknown board nope" in text
        rc, text = run_main(["--board", "nonsense"] + base + [TRIO])
        assert rc == 1 and "unknown board nonsense" in text
        assert not os.path.exists(out)


def test_fixtures_are_current():
    fx = make_fixtures.fixtures()
    for name, data in fx.items():
        with open(os.path.join(HERE, name + ".pgpk"), "rb") as f:
            assert f.read() == data, name + ".pgpk is stale: run python tools/packs/make_fixtures.py"
        assert len(data) < 65536, "%s.pgpk is %d bytes, slot is 65536" % (name, len(data))
        print("  %s.pgpk: %d bytes" % (name, len(data)))
    assert len(read_pack(fx["limit"])["creatures"]) == 255
    assert fx == make_fixtures.fixtures()


if __name__ == "__main__":
    for name, fn in list(globals().items()):
        if name.startswith("test_") and callable(fn):
            fn()
    print("build: all passed")
