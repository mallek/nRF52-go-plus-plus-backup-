import io
import os
import sys
import tempfile
from contextlib import redirect_stdout, redirect_stderr

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tools", "packs"))

from table import PackError, chain_info, lines, load_pack  # noqa: E402

STANDIN = os.path.join(ROOT, "packs", "standin")
TRIO = os.path.join(HERE, "src", "trio")
ODD = os.path.join(HERE, "src", "odd")
SOLO = os.path.join(HERE, "src", "solo")

_TMP = tempfile.TemporaryDirectory()
_COUNT = [0]


def write_table(text):
    _COUNT[0] += 1
    folder = os.path.join(_TMP.name, "case%d" % _COUNT[0])
    os.makedirs(folder)
    with open(os.path.join(folder, "pack.toml"), "w", newline="\n") as f:
        f.write(text)
    return folder


HEAD = 'format = 1\nid = "t"\nname = "T"\n\n[art]\nsource = "shapes"\n'


def creature(cid, name="A", care=1, evo=None, extra=""):
    s = '\n[[creature]]\nid = %s\nname = "%s"\ncare = %s\n' % (cid, name, care)
    if evo is not None:
        s += "evolves_to = %s\n" % evo
    return s + extra


def expect_error(text, message, prefix=None):
    try:
        load_pack(write_table(text))
    except PackError as e:
        assert message in str(e), "%r not in %r" % (message, str(e))
        if prefix is not None:
            assert str(e).startswith(prefix), "%r does not start with %r" % (str(e), prefix)
        return
    raise AssertionError("no PackError for: " + message)


def test_standin_loads():
    p = load_pack(STANDIN)
    assert (p.id, p.name, p.source) == ("standin", "SHAPES", "shapes")
    assert [c.id for c in p.creatures] == [1, 2, 3, 4, 5, 6]
    assert p.creatures[5].art == {"anims": ["idle"], "shiny": False}
    assert lines(p) == [(1, 3, True), (4, 5, True), (6, 6, False)]
    assert chain_info(p)[2] == (1, 2, 3) and chain_info(p)[6] == (6, 1, 1)


def test_no_starter_marked_means_every_line():
    assert lines(load_pack(TRIO)) == [(1, 1, True), (2, 2, True), (3, 3, True)]


def test_odd_lines_follow_table_order_and_ids_have_gaps():
    p = load_pack(ODD)
    assert lines(p) == [(200, 255, True), (7, 7, False), (3, 9, False)]
    assert chain_info(p)[255] == (200, 5, 5)


def test_solo_loads():
    p = load_pack(SOLO)
    assert lines(p) == [(1, 1, True)]
    assert p.creatures[0].care == 99


def test_unknown_keys_warn_and_art_keys_do_not():
    text = HEAD.replace("format = 1\n", "format = 1\nbogus = 1\n") + creature(
        1, extra='px = 8\nshiny = false\nwobble = 3\n')
    buf = io.StringIO()
    with redirect_stdout(buf), redirect_stderr(buf):
        p = load_pack(write_table(text))
    out = buf.getvalue()
    assert "warning: pack t: unknown key bogus" in out
    assert "warning: pack t: unknown key wobble" in out
    assert "px" not in out and "shiny" not in out
    assert p.creatures[0].art == {"px": 8, "shiny": False}


def test_each_rule_has_its_message():
    d = os.path.join(_TMP.name, "empty_folder")
    os.makedirs(d)
    try:
        load_pack(d)
        raise AssertionError("no error for missing pack.toml")
    except PackError as e:
        assert str(e) == "pack empty_folder: pack.toml not found"

    base = HEAD + creature(1)
    pk = "pack case"
    expect_error(base.replace("format = 1", "format = 2"), "unknown table format", pk)
    expect_error(base.replace('id = "t"', 'id = "Bad"'),
                 "pack id must be 1 to 8 characters of a-z and 0-9", pk)
    expect_error(base.replace('id = "t"', 'id = "waytoolong1"'),
                 "pack id must be 1 to 8 characters of a-z and 0-9", pk)
    expect_error(base.replace('name = "T"', 'name = "lower"'),
                 "pack name must be 1 to 10 characters of A-Z, 0-9 and space", pk)
    expect_error(base.replace('name = "T"', 'name = "ELEVENCHARS"'),
                 "pack name must be 1 to 10 characters of A-Z, 0-9 and space", pk)
    expect_error(base.replace('"shapes"', '"photos"'),
                 "art source must be shapes, sheets or pmd", pk)
    expect_error(HEAD, "a pack needs 1 to 255 creatures", pk)
    many = HEAD + "".join(creature(i % 255 + 1) for i in range(256))
    expect_error(many, "a pack needs 1 to 255 creatures", pk)

    cp = "pack t: creature "
    expect_error(HEAD + creature(0), "id must be 1 to 255", cp + "0 (A): ")
    expect_error(HEAD + creature(256), "id must be 1 to 255", cp + "256 (A): ")
    expect_error(HEAD + creature(1) + creature(1, "B"), "id is used twice", cp + "1 (B): ")
    expect_error(HEAD + creature(1, "lower"),
                 "name must be 1 to 10 characters of A-Z, 0-9, space, . ' and -",
                 cp + "1 (lower): ")
    expect_error(HEAD + creature(1, "ELEVENCHARS"),
                 "name must be 1 to 10 characters of A-Z, 0-9, space, . ' and -")
    expect_error(HEAD + creature(1, care=0), "care must be 1 to 99", cp + "1 (A): ")
    expect_error(HEAD + creature(1, care=100), "care must be 1 to 99")
    expect_error(HEAD + creature(1, evo=9),
                 "evolves into 9, which is not in the pack", cp + "1 (A): ")
    expect_error(HEAD + creature(1, evo=1), "evolution chain loops", cp + "1 (A): ")
    expect_error(HEAD + creature(1, evo=2) + creature(2, "B", evo=3) + creature(3, "C", evo=1),
                 "evolution chain loops", cp)
    expect_error(HEAD + creature(1, evo=3) + creature(2, "B", evo=3) + creature(3, "C"),
                 "two creatures evolve into 3", cp + "2 (B): ")


def test_scale_is_optional_and_checked():
    assert load_pack(write_table(HEAD + creature(1))).scale == 0
    with_scale = HEAD.replace('name = "T"\n', 'name = "T"\nscale = 2\n')
    assert load_pack(write_table(with_scale + creature(1))).scale == 2
    assert load_pack(TRIO).scale == 2
    assert load_pack(STANDIN).scale == 0
    for bad in ("0", "9", '"2"', "true", "1.5"):
        text = HEAD.replace('name = "T"\n', 'name = "T"\nscale = %s\n' % bad) + creature(1)
        expect_error(text, "scale must be a whole number from 1 to 8", "pack case")


def main():
    for name, fn in list(globals().items()):
        if name.startswith("test_") and callable(fn):
            fn()
    print("table: all passed")


if __name__ == "__main__":
    main()
