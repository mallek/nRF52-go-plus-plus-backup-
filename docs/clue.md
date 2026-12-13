# Adafruit CLUE Port

![Adafruit CLUE running the firmware in a printed Poke Ball case](images/clue-case-cover.jpg)

The CLUE was the first board with a screen. It is finished and frozen at the tag
`clue_v1.0.0`; `main` now carries on for the
[XIAO 1.47](../README.md) only and may not build for the CLUE. Build from the
tag:

```sh
git checkout clue_v1.0.0
```

The README at that tag has the full instructions as they were. This page is the
short version, kept here so the main README can be about the 1.47.

## What it does

`code/nrf_emulator/pgpemu_xiao` runs on the Adafruit CLUE (nRF52840, 240x240
screen, two buttons). On the CLUE it adds:

- a status screen: connected / waiting / disconnected, plus caught, fled and
  spun counts for the session
- short animations for boot, catch, PokeStop spin, GO handshake complete, and
  factory reset
- more than one identity in a single build, with an on-screen menu to switch
- a countdown to System OFF after 15 minutes disconnected
- PokeGachi, an optional pet game fed by real spins and catches (off by default).
  On the CLUE the pet plays in four scenes; the 10 places and rich art are 1.47
  only. See [PokeGachi](../README.md#pokegachi).

<table>
  <tr>
    <td><img src="images/screen-ready.jpg" width="200" alt="GO handshake complete"></td>
    <td><img src="images/screen-catch.jpg" width="200" alt="Catch animation"></td>
    <td><img src="images/screen-spin.jpg" width="200" alt="PokeStop spin animation"></td>
  </tr>
  <tr>
    <td align="center">ready</td>
    <td align="center">catch</td>
    <td align="center">spin</td>
  </tr>
  <tr>
    <td><img src="images/screen-identity-menu.jpg" width="200" alt="Identity menu"></td>
    <td><img src="images/screen-reset-hold.jpg" width="200" alt="Hold A to factory reset"></td>
    <td><img src="images/screen-disconnected.jpg" width="200" alt="Disconnected with sleep countdown"></td>
  </tr>
  <tr>
    <td align="center">identity menu</td>
    <td align="center">hold A to reset</td>
    <td align="center">disconnected countdown</td>
  </tr>
</table>

## Controls

| Buttons | Action |
| --- | --- |
| A or B | wake the screen |
| hold A 5 s | factory reset (a bar fills while you hold) |
| hold A+B 1.5 s | settings menu: B = next, A = select |
| B five times in 2 s | open the PokeGachi page (only while PokeGachi is on) |

## Settings

`Back` is the first row of every list, and B cycles past the last row to it. The
menu closes after 20 s without a press.

| Setting | Values | What it does |
| --- | --- | --- |
| Identity | names in the build | opens the identity list; picking another one switches to it |
| Animations | ON, OFF | OFF skips the catch, spin, ready and boot animations. Catches, spins and the GO handshake then neither light nor extend the screen; warnings such as bag full still do. Meant as a battery saver. |
| Sleep | 10s, 30s, 1m, 2m | how long the screen stays lit after a button press (default 30s) |
| PokeGachi | OFF, or `>` | while it reads OFF, A turns the game on and opens its page; once on, the row is the way into that page. Turning it off is under PokeGachi, Settings |

Settings are saved on the device and survive a reboot, an identity switch and
a factory reset. Switching identity clears the pairing and reboots, so pair
again in GO.

What plays when on the CLUE:

| Setting | Catch, spin, ready | Home screen |
| --- | --- | --- |
| PokeGachi off | the device animations (ball closing, coin flip, ready) | the text status screen |
| Animations OFF | no animation; the counters change only | the text status screen, or a still pet with PokeGachi on (no reactions; feed, play and evolve go straight to their cards) |
| PokeGachi on, Animations on | the pet's reactions replace the device animations | the pet stage |

## Build and flash

Make the identity table and build the packs first (see
[Identity table](../README.md#identity-table) and
[Packs](../README.md#packs), with `--board clue`). Libraries: Adafruit GFX,
Adafruit NeoPixel, Adafruit ST7735 and ST7789. Then, from the tag:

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

## Power and case

The CLUE has no LiPo charger. It runs well from the Adafruit 3xAAA holder
(product 727) on the JST port. A printable pocket case for the CLUE and that
holder is here:

https://www.printables.com/model/1925937-poke-ball-pocket-case-for-adafruit-clue-3xaaa-pack

![Render of the printed case](images/case-render.jpg)

Three single-color parts, no screws: the two trays slide onto the black chassis
and four snap tongues lock them. The screen and buttons sit below the surface so
a pocket cannot press on them.
