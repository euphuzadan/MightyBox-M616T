# MightyBox game controllers

> **MightyBox RC5 is a [source preview](preview.md).** The controls below describe the intended behaviour. You can run the [local checks](#verification) without a box.

Pair one pad at a time. Both players can navigate menus. Yellow swaps player numbers. Switch-compatible pads that accept the player light command should
show one light for Player 1 and two for Player 2.

Player 2 uses the second joypad port in compatible multiplayer games.
The game and emulator must both support local two-player input. MightyBox
does not configure a second port for mGBA or emulate a link cable.

During gameplay, tap the Xbox logo on either controller to open the pause menu.
The controller that opened it can navigate immediately. This requires a pad
that reports Home in its normal button report.

## Player 1 Xbox shortcuts

Shortcuts require the Bluetooth HID device ID `045e:0b13`. Other Xbox models
may work as ordinary pads. Menu and View retain their normal Start and Select
functions. Hold R3 (press the right stick) before pressing one other button.

| Input | Action |
| --- | --- |
| R3 + Menu | Open game options |
| R3 + A or B | Save or load slot 1, respectively |
| R3 + X or Y | Save or load slot 2, respectively |
| Hold L3 (press the left stick) | Rewind while history is available and enabled |

Release the face button between actions. Saving replaces the previous state
in that slot. Save, load and rewind depend on core state support.

## Verification

Run `sh freetvboxd/tests/controllers.sh` from the project root with a native
C compiler. To also test player routing, append paths to a runnable daemon
and game runner, in that order. Both must support `--check-players`.
These checks cover synthetic reports, button combinations and (with both
binaries) player isolation. On a box, verify pairing and reconnect after a
restart, player lights, independent input in a two-player game, and that
both pads navigate menus while only Player 1 triggers Xbox shortcuts. Use disposable game saves.
