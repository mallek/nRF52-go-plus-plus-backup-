# Pokemon GO Plus + nRF52 Emulator

Experimental nRF52 firmware for emulating a Pokemon GO Plus + BLE peripheral.

![Adafruit CLUE running the firmware in a printed Poke Ball case](docs/images/clue-case-cover.jpg)

This fork adds an [Adafruit CLUE port](#adafruit-clue-port-screen-multi-identity)
with a status screen, animations and more than one identity on a single device,
a Seeed XIAO nRF52840 port, and a port to the
[Seeed XIAO 1.47 touch display](#xiao-147-port-touch-display).

## Which Version For Which Board

The three boards no longer move together. Two are finished and frozen at a tag;
`main` carries on for the 1.47 only.

| Board | Build from | State |
| --- | --- | --- |
| Adafruit CLUE | tag `clue_v1.0.0` | Finished. In daily use. |
| Seeed XIAO nRF52840 with an LED ring (no screen) | tag `xiao-led_v1.0.0` | Finished. The last build made for this board and run on it, from before the CLUE port. |
| Seeed XIAO nRF52840 Plus with the 1.47 touch display | `main`, tags `1.47_vX.Y.Z` | Where new work goes. |

From here `main` is free to drop the CLUE and LED ring builds and to change the
pack and save formats, so do not expect `main` to build for those boards. Check
out the tag instead:

```sh
git checkout clue_v1.0.0
```

The LED ring tag is older than the rest of this README: it has one identity,
built in from `pp_device_material.h`, and no `tools/build.sh`. Build it with
`arduino-cli` for the Seeed XIAO nRF52840 board from
`code/nrf_emulator/pgpemu_xiao`, with the ring's data line on D7.

The sections below describe the CLUE and the 1.47 as they were at the CLUE tag.

This repository intentionally does not include private device material. To build
the firmware, provide your own `pp_device_material.h` from a device you own.

## What Is Included

- nRF52 Arduino firmware under `code/nrf_emulator/pgpemu_nrf52_plusplus_exp`
- a flash image reader under `tools/flash_image_reader`
- maintainer and protocol notes under `documentation`
- `pp_device_material.template.h` as the public device-material template

## What Is Not Included

- private BLE address / MAC
- cert block or selector/key material from any private device
- raw private flash images
- private app files or unrelated workspaces
- generated Arduino build output

## Device Material Setup

### Reading The External Flash

You need an external flash image from your own Plus+ device.

One working hardware setup is:

- CH341A 24/25-series EEPROM flash USB programmer
- 1.8V adapter for the CH341A
- SOP8/WSON8/QFN8/DFN8 spring-needle probe cable for WSON8 6x5 mm / 6.5 mm chips

The 1.8V adapter is important. Do not read the chip at 3.3V or 5V; higher
voltage can damage the flash chip.

Example probe cable:
https://www.aliexpress.us/item/3256811423345227.html

After reading the chip, save the external flash image file locally. Do not
commit that file to the repository.

### Generating Device Material

1. Put exactly one external flash image file in:

```text
tools/flash_image_reader/input
```

2. Run the reader:

```powershell
cd tools\flash_image_reader
python read_flash_data.py
```

3. Open `pp_device_material.generated.h`.
4. Fill `PP_DEVICE_PUBLIC_ADDR_LE_BYTES` with your device's public BLE address
   in little-endian byte order.
5. Change `PP_DEVICE_MATERIAL_CONFIGURED` to `1`.
6. Place the completed file at:

```text
code/nrf_emulator/pgpemu_nrf52_plusplus_exp/pp_device_material.h
```

The BLE address is not stored in the external flash image. You can read it from
a working device with a normal Bluetooth scanner app or phone Bluetooth device
info.

## Build

Install `arduino-cli`, the Adafruit nRF52 board package, and required Arduino
libraries, then run:

```powershell
arduino-cli compile --fqbn adafruit:nrf52:feather52840 --export-binaries "code\nrf_emulator\pgpemu_nrf52_plusplus_exp"
```

## Adafruit CLUE Port (screen, multi-identity)

`code/nrf_emulator/pgpemu_xiao` is a second sketch that runs on the Adafruit CLUE
(nRF52840, 240x240 screen, two buttons) and on the Seeed XIAO nRF52840. On the
CLUE it adds:

- a status screen: connected / waiting / disconnected, plus caught, fled and
  spun counts for the session
- short animations for boot, catch, PokeStop spin, GO handshake complete, and
  factory reset
- more than one identity in a single build, with an on-screen menu to switch
- a countdown to System OFF after 15 minutes disconnected
- PokeGachi, an optional pet game fed by real spins and catches (off by default)

<table>
  <tr>
    <td><img src="docs/images/screen-ready.jpg" width="200" alt="GO handshake complete"></td>
    <td><img src="docs/images/screen-catch.jpg" width="200" alt="Catch animation"></td>
    <td><img src="docs/images/screen-spin.jpg" width="200" alt="PokeStop spin animation"></td>
  </tr>
  <tr>
    <td align="center">ready</td>
    <td align="center">catch</td>
    <td align="center">spin</td>
  </tr>
  <tr>
    <td><img src="docs/images/screen-identity-menu.jpg" width="200" alt="Identity menu"></td>
    <td><img src="docs/images/screen-reset-hold.jpg" width="200" alt="Hold A to factory reset"></td>
    <td><img src="docs/images/screen-disconnected.jpg" width="200" alt="Disconnected with sleep countdown"></td>
  </tr>
  <tr>
    <td align="center">identity menu</td>
    <td align="center">hold A to reset</td>
    <td align="center">disconnected countdown</td>
  </tr>
</table>

The bare XIAO target (no screen) compiles with `tools/build.sh xiao`, but has not
been run on a board since the CLUE port landed, so treat it as untested. The
CLUE build is the one in daily use.

Controls:

| Buttons | Action |
| --- | --- |
| A or B | wake the screen |
| hold A 5 s | factory reset (a bar fills while you hold) |
| hold A+B 1.5 s | settings menu: B = next, A = select |

Settings menu. `Back` is the first row of every list, and B cycles past the
last row to it. The menu closes after 20 s without a press.

| Setting | Values | What it does |
| --- | --- | --- |
| Identity | names in the build | opens the identity list; picking another one switches to it |
| Animations | ON, OFF | OFF skips the catch, spin, ready and boot animations. Catches, spins and the GO handshake then neither light nor extend the screen; warnings such as bag full still do. Meant as a battery saver. |
| Sleep | 10s, 30s, 1m, 2m | how long the screen stays lit after a button press (default 30s) |
| PokeGachi | OFF, or `>` | while it reads OFF, A turns the game on and opens its page; once on, the row is the way into that page. Turning it off is under PokeGachi, Settings |

Settings are saved on the device and survive a reboot, an identity switch and
a factory reset. Switching identity clears the pairing and reboots, so pair
again in GO.

Adding a setting is one field in `pp_settings_logic`, one setter in
`pp_settings` and one table entry in `pp_menu_items.cpp`. The menu logic
(`pp_menu_logic`) and the drawing (`pp_menu_draw`) do not change. Host tests
for the logic: `bash tests/run.sh` from WSL.

### PokeGachi

An optional pet game. Spinning a PokeStop earns a berry (up to 10), a catch
brings an opponent to battle (up to 5), and the first catch after turning it on
brings a pet. Feed it, play with it and win battles to fill its three tracks,
then evolve it, and retire its final form to the sanctuary. Nothing decays and
nothing lights a dark screen. Off, the device behaves exactly as without it.
Progress is saved on the device and survives a reboot, an identity switch and
a factory reset; only Reset game clears it.

With PokeGachi on, the home screen is the pet face: identity and link state on
top, the pet's sprite, its name, stage and tracks, the berries and opponents
(the sleep countdown takes that line while it runs), and the last event or the
counters at the bottom. A new pet is announced by a card the next time the
screen is lit.

| Buttons | Action |
| --- | --- |
| B five times in 2 s | open the PokeGachi page (only while PokeGachi is on) |
| in a battle | B = next pick (fire, water, grass), A = throw; first to two round wins |

The PokeGachi page (also the PokeGachi row of the settings menu):

| Row | What it does |
| --- | --- |
| Evolve / Retire | only shown when all three tracks are full; it is then the first row |
| Play | a short chase that raises Happiness; the scene it played in becomes its home until the next play |
| Battle | fights the oldest waiting opponent; a win gives Experience |
| Feed | spends a berry for Nutrition |
| Pokedex | opens Species (every creature raised so far; a roster pack shows a `raised / total` row and then only the raised ones) and Sanctuary (retired pets, newest first) |
| Settings | Enabled (turns the game on or off; the pet and pantry are kept), Pack (only when the build has more than one pack) and Reset game (asks first, then wipes the active pack's game) |

After an action a result card shows for about 2 s, or until a press. A battle
left alone ends with no result when the screen sleeps.

#### The living pet

With PokeGachi on and Animations on, the home screen is a small stage: the
pet lives on a meadow and wanders whenever the screen is lit: it stands, bobs
now and then, and walks to a new spot. Lighting the screen sets it walking.

- Reactions (a dark screen stays dark for these): a catch makes it hop with
  hearts; a flee makes it flop with stars and get up; a spin drops a berry
  beside it (with 10 berries already banked nothing plays); a Pokemon nearby gives a small jump and a `!`.
- Disconnecting lights the screen for about 5 s and shows the pet asleep on a
  night meadow with Zzz. Reconnecting, when GO finishes its handshake, lights a
  dark screen too and the pet wakes with a hop on the day meadow (with Animations
  OFF a reconnect does not light a dark screen).
- The Feed result card shows the pet eating a berry (for creatures that have
  an eating animation; the others idle); the animation plays on the card.
- Play is a chase in one of four random scenes for about 5 s, then the result
  card. The pet runs after a butterfly (meadow), a beach ball (beach), a
  falling leaf (forest) or a firefly (night camp) and jumps for it at the end.
- Evolve flickers the stage between the old and new form, settles on the new
  one, then shows the card.
- Any button press skips a play chase or an evolve flicker and goes to the card.
- With no pet yet, the stage shows an empty ball on the meadow.

What plays when:

| Setting | Catch, spin, ready | Home screen |
| --- | --- | --- |
| PokeGachi off | the device animations (ball closing, coin flip, ready) | the text status screen |
| Animations OFF | no animation; the counters change only | the text status screen, or a still pet with PokeGachi on (no reactions; feed, play and evolve go straight to their cards) |
| PokeGachi on, Animations on | the pet's reactions replace the device animations | the pet stage |

Nothing but connecting, disconnecting and warnings (such as bag full) lights a
dark screen. A catch, flee or spin with the screen dark leaves it dark; the
counters are right when you wake it.

#### Packs

The game's creatures are not in the code. They come from packs: a folder with a
table (`pack.toml`) and art. The repo ships two. `packs/critters` is the game's
own pack: 14 small creatures in 6 lines, with CC0 art (see its CREDITS). It is
the default. `packs/standin` is made of placeholder shapes; the tests and the
preview are built from it. A pack's art keeps its own licence; a pack whose art
cannot be shared is a table with a fetch recipe that you build on your own
machine.

A pack can also be a roster: a table with no pictures at all (1.47 only). It
costs a few bytes per creature, so it can be long: ids go up to 1279. Its
creatures are drawn only from rich art on a card (below). Until a pet's art is on
the chip, and for any creature that is not the pet (an opponent, a result card),
a roster creature is drawn as a small built-in egg. A creature of a roster may
evolve into one of several forms; which one is picked at random when the pet
becomes that creature, and the line counts as complete when every final form
has been raised.

Build the packs before compiling. `--board` is `clue`, or `xiao147` for the 1.47
(its flash budget differs). The generated header is the same for both boards; only
the size check and the budget it is held to differ, so run it with the board you
are building for:

```powershell
python tools/packs/build_packs.py --board clue --out code/nrf_emulator/pgpemu_xiao/pp_gachi_packs.generated.h packs/critters
python tools/packs/build_packs.py --board xiao147 --out code/nrf_emulator/pgpemu_xiao/pp_gachi_packs.generated.h packs/critters
```

To add a pack from outside, put its folder in `packs-local/` (git ignores it) and
list it after the first one, up to 4 in a build:

```powershell
python tools/packs/build_packs.py --board clue --out code/nrf_emulator/pgpemu_xiao/pp_gachi_packs.generated.h packs/critters packs-local/<folder>
```

(Use `--board xiao147` for the 1.47.)

The first folder is the default pack. The tool reports sizes against the board's
budget. With more than one pack, the PokeGachi settings page has a Pack row to
switch; each pack keeps its own game. A build with no packs still
works as a catcher; the PokeGachi row reads `no pack`.

How to make a pack, with the limits and licence notes: [packs/README.md](packs/README.md).

#### Rich art on a card (1.47 only)

A pack in the firmware carries five animations per creature. The art some packs
are made from has many more: looking around, sitting, tumbling, fainting, waking.
On the 1.47 the pet on the stage can use them. They are not built into the
firmware; they are read from a microSD card in the display board's socket.

`tools/packs/rich_art.py` makes one file per creature (and one per shiny), from a
local copy of the sprite folder or for a pack whose art source is `pmd`:

```powershell
python tools/packs/rich_art.py --out <a folder> --sprites <sprite folder> --all
python tools/packs/rich_art.py --out <a folder> --cache tools/packs/cache packs-local/<folder>
```

The files are named by the creature's number in the art set
(`PGACHI/PMD/0025.PGA`, `0025S.PGA` for the shiny), not by a pack, and a pack
built from that art source carries each creature's number. So one card made
with `--all` serves every pack made from the set, now or later.

Copy the `PGACHI` folder it writes to the root of a FAT formatted card, put the
card in, and restart the device. When a pet is on the stage, its file is copied
from the card to the board's 2 MB flash chip (a few seconds, in the
background) and played from there. The copy is kept: after that the pet has its
rich art with the card out too, until another pet takes its place. The chip
holds two files: once the pet's is ready, the file of the form it evolves into
is copied next to it, so an evolve away from the card still has its art. A file
may be up to 1 MiB.

What changes on the stage with rich art: the pet breathes while it stands,
strolls in the direction it faces with its own walking frames for each side,
rests between strolls, and each reaction (happy, alert, a lost match, waiting by
a sign, waking) plays an animation picked from those the creature has, not the
same one twice running.

With rich art the pet also follows your catch streak: catches in a row with
nothing fleeing. Between events it is calm: it strolls from side to side and
rests, sometimes sitting down. The first catch gets a nod, and at 2, 4 and 7 in
a row it steps up to a hop, a show-off and its biggest animation, standing its
ground from 4 on; past that it hops again every few catches. The ball mark's
pill shows the streak (up to x99). A flee ends the streak with a slump that is
longer the more was lost, and 75 seconds without a catch lets it cool off. The
streak is for show only: it changes nothing in the game and is never saved.
A spin is its own thing: a disk spins in an upper corner, the berry drops from
it, and a calm pet looks up at it (at most once per 20 seconds). The "!" for a
Pokemon nearby shows only while the pet is calm. A creature can have its own
track in `pp_gachi_tracks.cpp`, a row that changes what it does at some steps.
Without rich art the stage behaves as before.

Serial diagnostics (115200 baud, one per line), for a connection that was not
there when something happened: `status` prints what the device is doing now
(firmware, uptime, free heap, pack, pet and its next form, the art on the chip);
`files` lists the files on the internal flash with their sizes, names only;
`log` prints again the game, art and screen lines since boot (the first 1 KB is
always kept, then the most recent 1.5 KB; lost on a reset). The log holds only
those lines: nothing about an identity is ever kept. None of the three changes
the game or a file.

Serial test commands (115200 baud, one per line), for trying art without
playing for it: `pet <id> [s]` makes the pet another creature of the active pack
(ids up to 1279, `s` for shiny) and saves at once; `art <number> [s]` plays the rich art of that
number of the pack's art set on the pet, and `art off` goes back to the pet's
own; `demo` plays a fixed script of about 75 seconds on the home screen (a
streak of eight, a spin, a flee, a spin from calm, a new streak, the phone going
away and coming back), the same every run, for a recording. The demo touches
only the stage: nothing in it reaches the game or the save, the top line reads
DEMO in place of the identity's name, and `demo off` or leaving the home screen
ends it. It needs a pet with rich art and Animations on. Away from a computer
the same demo starts from the menu: PokeGachi, Settings, Demo. The menu closes
and the demo plays; the row shows only when the demo can play.

A file holds the animations as they were drawn, by name, in every facing the art
has. What each one is for and how it is timed is in the firmware, in
`pp_gachi_roles.cpp`: the roles an animation plays, the shortest time a frame
shows, the extra time on a pose it ends in, and whether its frames are set down
on the ground. Tuning any of that is a firmware change; the card stays as it
is. An animation too wide for the scene at the pack's scale is not played.

No card, no file for the pet, or a file that fails its checksum: the pet is drawn
from the pack as before (a roster's pet as the egg). Only the pet has rich art;
an opponent and the old form in an evolve are drawn from the pack. The card is looked for once, at start up.
A card made from art that may not be shared must not be shared either.

#### Previewing on a PC

The preview tool renders the real drawing code (no board needed) to PNG
stills and animated GIFs of every pet scene and reaction. It renders
tests/packs/standin.pgpk, or the .pgpk given as a third argument (for example
build/packs/<id>.pgpk). The t147_ stills and gif_t147_ folders are every 1.47
screen at 172x320 with its safe margin drawn in magenta; a fourth argument
gives them their own pack (for example the critters pack) while the rest keeps
the third. From WSL, with
the Adafruit GFX library folder and an output folder that git ignores:

```bash
bash tests/preview/render.sh <Adafruit_GFX library dir> build/preview
```

Then, with a Python that has Pillow, turn the frames into images:

```powershell
python -I tests/preview/ppm_to_png.py build/preview
```

This writes a PNG per still, and a GIF plus a sheet of sampled frames per
animated preview. Never commit the output.

### Identity table

This sketch does not read `pp_device_material.h` directly. It builds from a
generated table, `pp_identities.generated.h`, which holds one or more
identities. The table is gitignored. Never commit or share a real one.

To try the screen and menu with no real device material (these fake identities
advertise but can never pair):

```powershell
python tools/identity_table/gen_identities.py code/nrf_emulator/pgpemu_xiao/pp_identities.generated.h --dummy TEST1 TEST2
```

With real material, pass one completed device-material header per identity.
The name is what the screen shows (10 characters max):

```powershell
python tools/identity_table/gen_identities.py code/nrf_emulator/pgpemu_xiao/pp_identities.generated.h MAIN=path/to/pp_device_material.main.h ALT=path/to/pp_device_material.alt.h
```

### Build and flash

The sketch builds for three boards. `tools/build.sh` holds the exact command for
each, so nobody types it from memory:

| Target | Board | Board package (arduino-cli core) |
| --- | --- | --- |
| `clue` | Adafruit CLUE | `adafruit:nrf52` |
| `xiao` | Seeed XIAO nRF52840 Plus, no screen | `Seeeduino:nrf52@1.1.13` |
| `xiao147` | XIAO 1.47 touch display | `Seeeduino:nrf52@1.1.13` |

Libraries: Adafruit GFX and Adafruit NeoPixel for every target, plus Adafruit
ST7735 and ST7789 for the CLUE. Make the identity table and build the packs
first (see Identity table and Packs), then:

```bash
bash tools/build.sh clue --uf2
```

This compiles into `build/clue/` and, with `--uf2`, writes
`build/clue/pgpemu_xiao.uf2` next to the hex. The same by hand:

```powershell
arduino-cli compile --fqbn adafruit:nrf52:cluenrf52840 --output-dir build/clue "code/nrf_emulator/pgpemu_xiao"
python uf2conv.py build/clue/pgpemu_xiao.ino.hex -c -f 0xADA52840 -o clue.uf2
```

(`uf2conv.py` is in `tools/uf2conv` inside the Adafruit nRF52 board package.)

Double-tap the CLUE reset button, then copy the UF2 to the `CLUEBOOT` drive.

### Power and case

The CLUE has no LiPo charger. It runs well from the Adafruit 3xAAA holder
(product 727) on the JST port. A printable pocket case for the CLUE and that
holder is here:

https://www.printables.com/model/1925937-poke-ball-pocket-case-for-adafruit-clue-3xaaa-pack

![Render of the printed case](docs/images/case-render.jpg)

Three single-color parts, no screws: the two trays slide onto the black chassis
and four snap tongues lock them. The screen and buttons sit below the surface so
a pocket cannot press on them.

## XIAO 1.47 Port (touch display)

This is the same firmware on the Seeed XIAO 1.47" IPS Touch Display: a XIAO
nRF52840 Plus (nRF52840) behind a 172x320 portrait touch screen, with two
buttons, a LiPo charger and a battery sense line. It does pairing and catching,
the settings menu and PokeGachi with the animated pet, driven by the two buttons
and by touch.

**Status: not yet flashed on a real board.** Everything that can be checked
without the board was checked: it compiles, the logic is tested on a PC, and
every screen is rendered at 172x320 and looked at. Nothing here is known to work
on hardware until someone flashes it. If you are the first, work through the
[bring-up checklist](docs/xiao147-bringup.md) in order and report which step
failed; it ends with what to send back.

**Credit.** The 1.47 support stands on Jack's work. The panel and touch driver
(`pp_lcd147`) is his, taken from
[Jackv-makes/nRF52-PoGoPP-Emu](https://github.com/Jackv-makes/nRF52-PoGoPP-Emu)
(AGPL, like this repo) and credited in the file header. His repository is also
where to find his own firmware for this board.

### Build it

1. Install the Seeed board package. Add Seeed's package index to arduino-cli's
   `board_manager.additional_urls` (or to the Arduino IDE's Additional Boards
   Manager URLs):

   ```text
   https://files.seeedstudio.com/arduino/package_seeeduino_boards_index.json
   ```

   then:

   ```powershell
   arduino-cli core update-index
   arduino-cli core install Seeeduino:nrf52@1.1.13
   ```

2. Install the libraries Adafruit GFX and Adafruit NeoPixel. The 1.47 build needs
   no ST7735/ST7789 library.
3. Make an identity table from your own device material (see
   [Identity table](#identity-table)). With one completed header per identity:

   ```powershell
   python tools/identity_table/gen_identities.py code/nrf_emulator/pgpemu_xiao/pp_identities.generated.h MAIN=path/to/pp_device_material.main.h
   ```

   To build and try the screen first with no real material (these identities
   advertise but can never pair):

   ```powershell
   python tools/identity_table/gen_identities.py code/nrf_emulator/pgpemu_xiao/pp_identities.generated.h --dummy TEST1 TEST2
   ```

   The table is gitignored. Never commit it or share it: a real one holds your
   device's keys.
4. Build the packs for this board:

   ```powershell
   python tools/packs/build_packs.py --board xiao147 --out code/nrf_emulator/pgpemu_xiao/pp_gachi_packs.generated.h packs/critters
   ```

5. Compile and make a UF2. The script sets the board flags, including the one
   that frees the NFC pins for button B:

   ```bash
   bash tools/build.sh xiao147 --uf2
   ```

   The UF2 is `build/xiao147/pgpemu_xiao.uf2`. The last lines print the code
   size; keep them, the bring-up checklist asks for the size line.

### Flash it

Plug the board in over USB and double-tap its reset button quickly. It should
appear as a USB drive. Copy `build/xiao147/pgpemu_xiao.uf2` onto it; the board
restarts by itself. This replaces whatever firmware was on it, Seeed's demo
included.

Button B sits on one of the nRF52840's NFC pins. The build switches those pins to
ordinary inputs, and the chip only applies that after one extra reset the first
time. If B does nothing on the very first boot, press reset once (or power
cycle) and try again.

On battery the screen can stay dark for up to 6.5 seconds after power-on, because
the firmware waits for a serial connection before it carries on. That is normal.

### Controls

Buttons, as on the CLUE:

| Buttons | Action |
| --- | --- |
| B | wake the screen; next row or pick |
| A | select |
| B five times in 2 s | open the PokeGachi page (only while PokeGachi is on) |
| hold A 5 s on the home screen | factory reset |
| hold A+B 1.5 s | settings menu: B = next, A = select |

Touch is a shortcut, and works only while the screen is lit:

| Tap | Action |
| --- | --- |
| Feed, Play or Battle on the home screen | the same as that row on the PokeGachi page |
| the pet | opens the PokeGachi page |
| a menu row | moves to it and selects it |
| a battle pick | throws it |
| a result card, a play chase or an evolve flicker | closes or skips it, as a button does |

Touch never wakes the screen; only a button does. Taps count only during a lit
period that a button press started. The firmware also lights the screen by itself
(about 5 s after a disconnect, on a reconnect with Animations on, for a warning), and taps are
ignored during those, so a pocket cannot act on it. A tap extends the lit time as
a button press does, but a finger held down does not keep extending it.

### Settings

The settings menu is the CLUE's, drawn for the tall screen, with one more row on
this board:

| Setting | Values | What it does |
| --- | --- | --- |
| Backlight | LOW, MID, HIGH | the panel brightness (default MID) |

### What is different here

- No ball, coin or ready animations. Those are drawn for the CLUE's screen area
  and are not ported. With PokeGachi off this board shows the text status screen
  with numbers only (identity, link state, battery, counters, last event). When GO
  finishes its handshake the screen still lights for the normal Screen sleep
  time, so you can see it connected. With PokeGachi on you get the pet and its
  reactions as described above.
- The card socket is optional, and used for one thing: rich art for the pet (see
  "Rich art on a card" above). The packs are still built into the firmware as on
  the CLUE, and with no card the pet looks as it does there.
- No touch lock.
- A small battery icon sits in the top bar of every screen that has one, filled to
  the charge, with a charging mark on USB. The level is read about every 10
  seconds and smoothed.

## Release Safety

Before publishing your own fork, make sure these are not committed:

- `pp_device_material.h`
- `pp_identities.generated.h`
- `tools/flash_image_reader/input/`
- `tools/flash_image_reader/device_material_info.txt`
- `tools/flash_image_reader/pp_device_material.generated.h`
- `code/nrf_emulator/pgpemu_nrf52_plusplus_exp/build/`

## Status

Current firmware behavior is documented in:

- `documentation/firmware_module_reference.md`
- `documentation/firmware_protocol_map.md`
- `documentation/plusplus_backup_reference.md`
