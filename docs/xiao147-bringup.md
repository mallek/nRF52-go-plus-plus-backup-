# XIAO 1.47 bring-up checklist

For the first flash of the firmware on a real Seeed XIAO 1.47" IPS Touch Display.
The port has **not yet been flashed on a real board**, so any step here can fail.
That is expected; the point of this list is to find the first failing layer.

Do the steps in order and stop at the first one that fails. Each step says what
to do, what you should see, and which layer a failure points at. The build and
flash steps are in the README section "XIAO 1.47 Port (touch display)".

Before you start:

- Open a serial monitor on the board's USB port at 115200 baud (any terminal
  program, or `arduino-cli monitor -p <port> -c baudrate=115200`).
- A dummy identity table is enough for every step except step 8, which needs
  your own device material.
- Powered from battery with no USB, the screen can stay dark for up to about 7
  seconds after power-on: boot waits for a serial connection (up to 5 s), pauses
  1.5 s, and the panel start-up adds roughly 0.65 s. A dark screen for that long
  right after power-on is not a failure; judge steps 2 onward after about 7 seconds.
- Button B is on an NFC pin. The build switches that pin to an ordinary input,
  and the chip applies that only after one extra reset the first time. If B does
  nothing at all on the first boot, press reset once and try again before you
  call step 4 failed. The firmware reports it at boot (step 1): a line `NFC pins
  as GPIO (button B): yes` or `NO - button B (P0.10) cannot work, see docs`. On NO,
  B is dead until that reset happens (A works either way).

## 1. Serial banner

Do: plug in USB, open the serial monitor, press reset.

You should see: the boot banner, then the line `NFC pins as GPIO (button B): yes`,
then `Feedback: board XIAO147, 0 pixel(s)`, and later `Display: up (XIAO147)`. If the NFC line says `NO`, button B
cannot work yet: press reset once and read it again (see the note at the top).
The board name `XIAO147` is how you know the 1.47 build is running, not the CLUE
or the bare XIAO build. The build tag line follows the banner.

A failure points at: serial or power. No port at all means the board is not
running the sketch: check the USB cable (some are power only), double-tap reset to
make sure the bootloader drive appears, and flash again. A port with no text
means the monitor is not at 115200 baud, or you connected after the banner
(press reset again). A board name that is not `XIAO147` means the wrong target
was built; rebuild with `bash tools/build.sh xiao147 --uf2`. A line
`Display: no canvas` (printed in addition to `Display: up`, not instead of it)
means the full-screen buffer could not be allocated and the screen draws straight
to the panel, slowly. If `Display: up` never appears, the sketch stopped earlier:
read the last line printed.

## 2. Backlight

Do: look at the screen after the boot pause.

You should see: the backlight comes on (the glass glows, even if the picture is
not right yet).

A failure points at: backlight. Black glass with serial alive and `Display: up
(XIAO147)` printed means the panel or its backlight pin is not being driven. On
battery, wait the full 6.5 seconds first. Try USB power.

## 3. Panel: fill, orientation, offset

Do: look at the boot screen and then the home screen.

You should see: solid colors and text the right way up, not mirrored, not
shifted sideways, with nothing missing at the left or right edge. The picture is
172 wide by 320 tall (portrait) with the board's USB port at the top and the two buttons below the screen.

A failure points at: panel orientation or offset (the driver's start-up values,
the 34 column offset, SPI speed). Garbled noise or a white screen is the panel
start-up. Mirrored text is the orientation setting. A strip of junk on one side,
or the picture shifted, is the column offset.

Corner clipping: the home, status, PokeGachi and battle screens are drawn at least
6 pixels in from the edges, set by one constant, `PP_SAFE_MARGIN_147` in
`code/nrf_emulator/pgpemu_xiao/pp_board.h` (6 to start; the tall layout follows it,
so it is the only value to change). The settings menu keeps its own fixed 6 px and
does not follow it. The panel's own corner rounding is not known yet. If the
top-bar text or a button corner is clipped by the corners on your board, raise it
a few pixels, rebuild, and report the value that looks right. This is a tuning,
not a failure of the step.

## 4. Buttons

Do: press A, then B, each with the screen dark and lit.

You should see: each press wakes the screen. On serial, every press prints one
line, `Display: button A` or `Display: button B`, even the press that only wakes
a dark screen. A also prints `Physical reset button press start on raw pin (...)`.

A failure points at: buttons. If A works and B does not, see the NFC-pin note
above (press reset once, retry); if B is still dead, the NFC-pin setting did not
take, and everything B does (next row, pick, wake, the 5-tap PokeGachi page) will
be missing. If neither works, the pins are wrong for this board revision. Do not
hold A for 5 s on the home screen unless you want a factory reset.

## 5. Touch

Do: with the screen lit (wake it with a button first), tap a few places: top left,
top right, bottom left, bottom right, the middle. Then let the screen go dark and
tap again.

You should see: for each tap on a lit screen, a serial line `Display: tap x,y` with
the point where your finger was (x from 0 at the left to about 171, y from 0 at
the top to about 319), printed when the finger lifts. A tap the firmware will not
act on (the screen was lit by something other than a button press, or a button is
held) prints the same line ending in ` ignored`. While the screen is dark the touch
chip is not read at all, so a tap prints nothing: touch never wakes the screen,
only a button does. To tell touch from a button wake: a button press prints
`Display: button A` or `Display: button B`; a finger prints only `Display: tap`
lines, and only while the screen is lit.

A failure points at: touch. No lines at all means the touch controller is not
answering (its address, interrupt or the shared reset line). Lines that appear
but are mirrored or swapped (tapping the left edge reads as the right) mean the
touch axes need flipping. Lines that are offset by a constant amount mean a
calibration problem. Do this step before step 9: tapping the home buttons needs
good coordinates.

## 6. Battery

Do: on USB only, then on a LiPo (with the board's battery switch on, and USB
unplugged).

You should see: a battery icon in the top bar of the home and status screens. On
USB it shows the charging mark. On battery its fill follows the cell: roughly
full on a charged cell, and lower as it runs down. The level is read about every
10 seconds and smoothed, so it takes a few seconds to settle after a change.

A failure points at: battery. An icon that is always empty or always full, or the
same on and off USB, points at the sense divider reading or the charge detect
pin. A board that goes dark the moment USB is unplugged is usually the battery
switch being off or no cell connected, not the firmware.

## 7. Settings menu and Backlight

Do: hold A and B together for 1.5 s. Press B until Backlight, press A, and pick
LOW, then HIGH, then MID.

You should see: the settings menu (`Display: settings menu open` on serial), with a
Backlight row after Screen sleep. The panel brightness visibly changes between LOW,
MID and HIGH (default MID). Back is the first row of every list and the menu closes
after 20 s with no press. The setting survives a reboot.

A failure points at: menu or backlight PWM. A menu that does not open points at the
buttons again (step 4: both must register). A Backlight row that changes the
setting but not the brightness points at the backlight PWM. Rows that tap-select
wrongly point at touch mapping (step 5).

## 8. Pairing and catching, PokeGachi off

Do: use your own device material (not the dummy table: dummy identities cannot
pair). Leave PokeGachi off. Never have your real Plus+ and this board on at the
same time. Pair it in Pokemon GO under Settings, Connected Devices and Services,
then catch and spin.

You should see: the screen shows connected, and the text status screen counts
caught, fled and spun. There are no ball or coin animations on this board by
design; numbers only. When GO finishes its handshake the screen lights for the
normal Screen sleep time. With the Animations setting OFF, a reconnect does not
light a dark screen.

A failure points at: BLE pairing, or the identity table. Pairing that fails
partway usually means the wrong public address in your device material. If the
board never shows in GO, check the serial log for BLE start-up errors.

## 9. PokeGachi

Do: in the menu turn PokeGachi on (the PokeGachi row, A), then catch once to get a
pet. Try Feed, Play and Battle by touch on the home buttons, and by buttons
(five quick taps of B opens the PokeGachi page).

You should see: the pet on the stage, wandering; the three tracks (FOOD, JOY,
XP) and the Feed, Play and Battle buttons with their counts; a full pantry reads
FULL on its button. Tapping a button does what that row on the page does. A tap
on a dark screen does nothing. With Animations OFF a reconnect does not light a
dark screen, and the pet does not wake with a hop.

A failure points at: PokeGachi. A button that does not react to a tap but works
from the page is a touch zone (step 5 coordinates). No pet at all, or a missing
Pack row, points at the packs built into the firmware: rebuild the packs
with `--board xiao147`, which also checks the 1.47 size budget.

## 10. Sleep and wake

Do: let the screen sleep (Screen sleep time after the last button press), then
press a button. Then disconnect the phone and leave it.

You should see: the screen goes dark after the sleep time and any button wakes it.
After 15 minutes disconnected, serial prints `Disconnected idle timeout reached ->
entering System OFF` and the board powers down; either A or B wakes it again (the
firmware restarts).

A failure points at: sleep or wake. A screen that never sleeps points at the
settings or a stuck input. A board that will not wake from System OFF points at
the wake pins (A and B) or the shared panel and touch reset line.

## What to send back

When you report back, include:

- the serial output of step 1 (from reset to the `Display: up` line, as text)
- the number of the step that failed, and what you saw instead
- a phone photo of the screen at that point
- your board revision (printed on the board) and whether it is on USB or battery
- the build size line from the end of `bash tools/build.sh xiao147 --uf2`
  (it starts with `Sketch uses`)
- anything you changed, for example a different `PP_SAFE_MARGIN_147` (the one margin knob)

Nothing in any of this should include your identity table or device material.
Never send those.
