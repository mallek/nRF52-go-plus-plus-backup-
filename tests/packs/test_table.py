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
                 "art source must be shapes, sheets, pmd or roster", pk)
    expect_error(HEAD, "a pack needs 1 to 1279 creatures", pk)
    many = HEAD + "".join(creature(i % 255 + 1) for i in range(1280))
    expect_error(many, "a pack needs 1 to 1279 creatures", pk)

    cp = "pack t: creature "
    expect_error(HEAD + creature(0), "id must be 1 to 1279", cp + "0 (A): ")
    expect_error(HEAD + creature(1280), "id must be 1 to 1279", cp + "1280 (A): ")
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


ROSTER = os.path.join(HERE, "src", "roster")


def test_roster_pack_loads_with_branches():
    pack = load_pack(ROSTER)
    assert pack.source == "roster" and len(pack.creatures) == 7
    by_id = {c.id: c for c in pack.creatures}
    assert by_id[300].evolves_to == 301 and by_id[300].branches == (301,)
    assert by_id[310].evolves_to == 311 and by_id[310].branches == (311, 312)
    assert by_id[302].evolves_to == 0 and by_id[302].branches == ()
    # One line per base; a branching line's final is the end of its first branch.
    assert lines(pack) == [(300, 302, True), (310, 311, True), (320, 320, True)]
    info = chain_info(pack)
    assert info[301] == (300, 2, 3)
    assert info[310] == (310, 1, 2) and info[311] == (310, 2, 2) and info[312] == (310, 2, 2)


def test_roster_rules():
    head = 'format = 1\nid = "r"\nname = "R"\n[art]\nsource = "roster"\nrich_set = "pmd"\n'
    one = '[[creature]]\nid = 1\nname = "A"\ncare = 1\n'
    expect_error(head + one, "a roster creature needs art, a number from 0 to 65535", "pack r: creature 1")
    expect_error('format = 1\nid = "r"\nname = "R"\n[art]\nsource = "roster"\n' + one + 'art = 1\n',
                 "a roster needs rich_set, 1 to 8 characters of a-z and 0-9", "pack case")
    expect_error(head + one + 'art = 1\nevolves_to = [2, 2]\n[[creature]]\nid = 2\nname = "B"\ncare = 1\nart = 2\n',
                 "evolves_to names 2 twice", "pack r: creature 1")
    expect_error(head + '[[creature]]\nid = 1280\nname = "A"\ncare = 1\nart = 1\n',
                 "id must be 1 to 1279", "pack r: creature 1280")
    # Ids above 255 are fine now, in any kind of pack.
    pack = load_pack(write_table(head + '[[creature]]\nid = 1279\nname = "A"\ncare = 1\nart = 9\n'))
    assert pack.creatures[0].id == 1279


def main():
    for name, fn in list(globals().items()):
        if name.startswith("test_") and callable(fn):
            fn()
    print("table: all passed")


if __name__ == "__main__":
    main()
