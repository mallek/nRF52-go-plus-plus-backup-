# Packs

A pack is everything PokeGachi knows about its creatures: who they are, how they
evolve, what they look like. The firmware has no creatures of its own. It plays
whatever packs were baked into the build.

A pack is a folder with a `pack.toml` table and, depending on where the art comes
from, some art files. This repo ships two packs. `packs/critters` is the game's
default pack, with CC0 sheets art and a CREDITS file. `packs/standin` is made of
placeholder shapes and is the test pack: the host tests, the committed fixtures
and the preview are built from it. Packs from elsewhere go in `packs-local/`,
which git ignores.

## The table

`pack.toml` for the stand-in pack (trimmed):

```toml
format = 1
id = "standin"
name = "SHAPES"

[art]
source = "shapes"

[[creature]]
id = 1
name = "DOT"
care = 5
evolves_to = 2
starter = true

[[creature]]
id = 2
name = "BLOB"
care = 10
evolves_to = 3

[[creature]]
id = 3
name = "GLOB"
care = 5

[[creature]]
id = 6
name = "NUB"
care = 5
anims = ["idle"]
shiny = false
```

Keys:

| Key | Meaning |
| --- | --- |
| `format` | table format, 1 |
| `id` | the pack's id: 1 to 8 characters of a-z and 0-9. It names the save on the device. |
| `name` | what the menu shows: 1 to 10 characters of A-Z, 0-9 and space |
| `scale` | optional, 1 to 8: draw every creature on the home stage at this whole-number scale, so a later form drawn bigger looks bigger. Without it, each creature is scaled to fill the stage on its own. A creature too big for the stage at this scale is drawn smaller. |
| `[art] source` | `shapes`, `sheets`, `pmd` or `roster` (see below) |
| `[[creature]] id` | 1 to 1279. Never reused once the pack is published. |
| `name` | 1 to 10 characters of A-Z, 0-9, space, `.`, `'` and `-` |
| `care` | how many care points fill a track: 1 to 99 |
| `evolves_to` | the id of the next form. Leave it out for a final form. In a roster it may be a list of ids: the creature evolves into one of them, picked at random. |
| `starter` | `true` if its line can be a first pet. If no creature is marked, every line can be. |

Lines (a creature, what it evolves to, and so on) are worked out from
`evolves_to`. The order of the table is the Pokedex order, and the order of
lines and of opponent rolls follows it. Saves refer to creatures by id, not by
order.

Never change the id of a creature that people may already have in a save, and
never hand an old id to a different creature. A save refers to creatures by id.
If a creature you remove is still in someone's save, the game drops it quietly.

## Art sources

`shapes`: the tool draws placeholder shapes itself. No files needed. Optional
per creature: `anims = ["idle", ...]` (default all five), `shiny = false`
(default true), `px = 32` (frame width; height is px * 5 / 4).

`sheets`: your own PNG sheets. Each creature gets a table with one entry per
animation:

```toml
[creature.sheets]
idle = { file = "art/dot_idle.png", frame_w = 32, frame_h = 32, ms = [200, 200] }
walk = { file = "art/dot_walk.png", frame_w = 32, frame_h = 32, ms = [120, 120, 120, 120], row = 2 }
```

Frames run left to right in the chosen row (`row`, default 0). If the sheet has
no such row, row 0 is used. A matching
`[creature.shiny_sheets]` table gives the shiny art. If the shiny differs only in
color, the tool stores just a second palette.

`pmd`: art fetched at build time from a server you name, in the folder layout of
a sprite server (AnimData.xml plus sheets per creature). Set `base_url` (an address ending in `/`) and `shiny = true` under
`[art]`, and give each creature `pmd = <folder number>`. Downloads land in
`tools/packs/cache/`, which git ignores. You supply the address yourself:

```toml
[art]
source = "pmd"
base_url = "<address of the sprite server, ending in />"
shiny = true
```

`roster`: no pictures in the pack at all (1.47 only). The pack is the table
alone, a few bytes per creature, and its creatures are drawn from rich art on a
card (see "Rich art on a card" in the main README); without it they are drawn
as the firmware's built-in egg. Name the art set under `[art]` and give each
creature its number in that set with `art`; `shiny = true` on a creature says
the set has a shiny file for it. A top-level `scale` sets the scale the art is
drawn at (3 without it).

```toml
[art]
source = "roster"
rich_set = "<the art set's name, the folder under PGACHI on the card>"

[[creature]]
id = 1
name = "FIRST"
care = 5
evolves_to = [2, 3]
art = 1
shiny = true
```

The animations are Idle, Hop, Sleep, Eat and Walk.

## Limits

| Thing | Limit |
| --- | --- |
| Creatures per pack | ids 1 to 1279. A pack with pictures is bounded by the board's size budget long before that. |
| Packs per build | 4 |
| Creature name | 10 characters |
| Pack name | 10 characters |
| Pack id | 8 characters |
| Care | 1 to 99 |
| Colors | 15 plus transparent, per sprite. More are reduced, and the tool says so. |
| Frame size | up to 255 by 255 pixels |
| One creature's art | 20480 bytes, all animations and the shiny together |
| One creature's Idle | 4096 bytes |

The tool stops with a message that names the creature when one of these is broken.

## Thin art

Only Idle is required. When a creature lacks an animation, the game fills in:

- Hop: the Idle frame, moved up and down.
- Sleep: the Idle frames, played as usual, with the Zzz on top.
- Eat: the Idle frames with the berry beside it.
- Walk: the Idle frames, moved and mirrored.

A shiny is only rolled when the arriving creature has shiny art, so a creature
with none never arrives shiny. A shiny pet whose next form has no shiny art stays
shiny and is drawn with the normal art.

## Building

```
python tools/packs/build_packs.py --board clue --out code/nrf_emulator/pgpemu_xiao/pp_gachi_packs.generated.h packs/critters
```

List one folder per pack. The first folder is the default pack: the one a fresh
device plays, and the one used if a saved choice is missing. Up to 4 folders.

```
python tools/packs/build_packs.py --board clue --out <header> packs/critters packs-local/<other>
```

The tool writes the generated header, which the sketch compiles in, and a
`.pgpk` file per pack under `build/packs/`. Both are ignored by git.

For the 1.47 use `--board xiao147` instead. Then compile the sketch as in the main README.

## The size report

The tool prints each pack's size and the total against the board's budget (502784
bytes on the CLUE, 471040 on the 1.47 as `--board xiao147`). Above 90 percent of the budget it warns. Above 100 percent it
stops and writes nothing.

When it says the packs do not fit:

- drop a pack from the build, or
- cut animations (an `anims` list on `shapes`, fewer sheets), or
- drop shiny art (`shiny = false`), or
- use smaller frames, or fewer creatures.

## Saves

Each pack keeps its own game on the device: its own pet, pantry, battles and
Pokedex. Switching packs from the PokeGachi settings saves the game being left
and loads the other, exactly as it was. Reset game wipes only the active pack.
When a build has one pack there is no Pack row.

## Licences

The firmware is AGPL. A pack's art keeps its own licence, whatever that is. Only
commit or share art you have the right to share, and keep the credit the art's
licence asks for. A pack whose art cannot be shared goes out as a table with a
fetch recipe (a `pmd` source with your own address), and each person builds the
art on their own machine. Put such packs in `packs-local/`.
