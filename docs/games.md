---
title: Games
description: Built-in games, local and network libraries, controllers and save options in the MightyBox RC5 source preview.
---

# Games

> **MightyBox RC5 is a [source preview](preview.md).** These controls describe the code and existing development installations. Keep your current box unchanged during review. Screenshots and game examples come from the upstream Freetvbox guide.

MightyBox includes six games you can play with the remote. Choose [Snake](#snake), [Tennis](#tennis), [Bricks](#bricks), [Runner](#runner), [Mini golf](#mini-golf) or [Racer](#racer). For classic console games, the TV has separate tabs for [Your games](#your-games) and [Network](#network-library).

![The Games list with the built-in games.](/screens/games.png)

These keys work in every built-in game:

| Key        | What it does        |
| ---------- | ------------------- |
| Back       | Pause               |
| Play/Pause | Pause               |
| Text       | Music on or off     |
| Blue ●     | Pause and show help |
| Exit       | Quit                |

> [!TIP]<br>
> If the game reacts late to your buttons, choose Game in the picture mode settings of your TV. It takes away most of the delay.

Idle games close automatically. For [your own games](#your-games), MightyBox tries to save your place when the game closes. Check for a save warning before relying on a resume point.

## Snake

Steer the snake to the gems. It gets longer with each one, and harder to keep out of its own way.

![Snake: a jewelled green snake, gems and a blue rival snake inside a fire fence.](/screens/game-snake-detailed.png)

Turn with the arrows, and don't crash into yourself, another snake or a fence.

## Tennis

Beat the computer to 7 points.

![Tennis: a night stadium seen from above, with a green paddle, a blue paddle and the ball in the air.](/screens/game-tennis-detailed.png)

Move the green paddle with Up and Down. It hits the ball by itself, or you can press OK just before the ball arrives for a smash. Catch the ball on the end of the paddle to send it off at an angle.

## Bricks

Bounce the ball off your paddle and break every brick.

![Bricks: glossy yellow, blue and orange bricks in a spaceship window, with one brick breaking.](/screens/game-bricks-detailed.png)

Move the paddle with Left and Right, and don't let the ball get past you. Break an orange brick for a wider paddle.

## Runner

Jump the gaps and obstacles, grab the chips and run as far as you can.

![Runner: a robot jumps a gap towards a row of gold chips, with a steel girder and a city at dusk behind.](/screens/game-runner-detailed.png)

Press OK or Up to jump, and press it again in the air to jump higher. The lines of chips show you the safe way.

Jump into a rope to swing across a gap. Later in a run, some ropes hang so high that you need the second jump to reach them. Others lead to the next rope. On Easy, you let go by yourself at the right moment. On Normal and Hard, press OK on the way up to let go. If you wait, you keep swinging and let go by yourself after a few swings.

When the next rope is too far away to reach, the chips show the jump you need. You let go of the first rope by yourself, then press OK in the air to jump to the next one.

## Mini golf

Get around the course in as few strokes as you can.

![Mini golf: the ball rolls past a windmill to the cup on a green carpet, with the power bar at the right.](/screens/game-golf-detailed.png)

Aim with Left and Right, or Up and Down for small changes. Press OK when the power bar reaches the strength you want, and go gently near the cup. Normal and Hard put more obstacles in the way.

Press OK on the intro screen, then choose One player or Two players. Two players take turns on the same hole, one stroke each, for 9 holes. Player 1 has the white ball and Player 2 has the blue one. Each player chooses a difficulty, and the fewest strokes over par wins. One remote or game pad is enough: pass it on after each stroke. With two game pads, each pad plays its own ball.

## Racer

Weave through the traffic and drive as far as you can.

![Racer: a green sports car on a coast road in gear 4, with a line of chips and three other cars ahead.](/screens/game-racer-detailed.png)

Change lanes with Left and Right. Shift up a gear with Up or OK, and down with Down when it gets busy.

One press moves the car one lane, in bends too. On Easy and Normal the car stays in its lane around every bend. On Hard, a bend taken too fast makes the tyres squeal and smoke. Press toward the inside of the bend or shift down, or the car slides out one lane. Early in the game you have almost two seconds to do it, and later one. Gears 1 and 2 are slow enough for every bend.

## Difficulty and graphics

Each game has its own options. Press Yellow ● on the intro screen of the game, or pause and choose Options.

![The Options card for Tennis, with Graphics, Difficulty, Voiceover and Music.](/screens/game-options.png)

- **Graphics**: Detailed, or Simple with plain shapes.
- **Difficulty**: Easy, Normal, Hard or Free play. Easy suits young kids.
- **Voiceover**: an Australian or American announcer, or none.
- **Music**: on or off.

<div class="screen-pair">
<div><img src="/screens/small/game-racer-detailed.webp" width="640" height="360" loading="lazy" alt="Racer with Detailed graphics: a green sports car on a coast road in gear 4, with a line of chips and three other cars ahead."><p>Detailed</p></div>
<div><img src="/screens/small/game-racer-simple.webp" width="640" height="360" loading="lazy" alt="The same moment in Racer with Simple graphics: a plain green car, square cars and yellow chips on a dark road."><p>Simple</p></div>
</div>

### Free play

Free play is for little kids. It plays like Easy, and crashes don't end the game. Every game except Mini golf has it. To hide it, turn off Settings › Games › Allow free play.

## Your games

If you have game files for an old console, you can play them on the TV too.

> [!IMPORTANT]<br>
> Add only games you have the right to play, such as homebrew games their authors give away. The MightyBox source includes no console games.

![The Your games tab on the TV, with three homebrew games: Thwaite, Libbet and the Magic Floor, and uCity.](/screens/your-games.png)

### File types

| Console          | File types                                      |
| ---------------- | ----------------------------------------------- |
| NES              | `.nes`                                          |
| Super Nintendo   | `.sfc`, `.smc`                                  |
| Game Boy         | `.gb`, `.gbc`                                   |
| Game Boy Advance | `.gba`                                          |
| Mega Drive       | `.md`, `.gen`, `.bin`                           |
| Master System    | `.sms`                                          |
| Game Gear        | `.gg`                                           |
| PlayStation      | `.chd`, `.pbp`, or `.cue` with its `.bin` files |
| Atari 2600       | `.a26`                                          |

If a game comes in a `.zip` file, unzip it first. An Atari 2600 game must end in `.a26`, so rename it if it ends in `.bin`. The PlayStation file limit is 1 GiB. **Your games** lists up to 64 games across local storage and USB combined. Compatibility varies by game.

### Add games with the web app

1. On the phone or computer that has the files, open the [web app](/using-web-app).
2. Go to Settings › Games › Your games and choose Add games.
3. Choose the files. For a PlayStation `.cue` game, choose its `.bin` files too.

### Add games with a USB stick

1. On a computer, make a folder called `Games` at the top of a USB stick. The stick must be in the FAT32 or exFAT format.
2. Copy the game files straight into that folder, not into folders inside it.
3. Plug the stick into the box, and leave it there while you play.

### Play your games

1. Open Games, press Up to reach the tabs, then Right to Your games.
2. Choose a game and press OK.
3. Press Back to pause. Choose **Options** for game controls or **Quit** to leave the game.

The arrows steer. This is what the other buttons on the remote do:

| Console          | OK    | Green ● | Yellow ● | Play/Pause | Red ● |
| ---------------- | ----- | ------- | -------- | ---------- | ----- |
| NES, Game Boy    | A     | B       | Select   | Start      |       |
| Super Nintendo   | A     | B       | Select   | Start      | L     |
| Game Boy Advance | A     | B       | Select   | Start      | L     |
| Mega Drive       | B     | C       | A        | Start      |       |
| Master System    | 1     | 2       |          | Pause      |       |
| Game Gear        | 1     | 2       |          | Start      |       |
| PlayStation      | Cross | Circle  | Select   | Start      | L1    |
| Atari 2600       | Fire  | Fire    | Select   | Reset      |       |

Nearly every game you add plays better with a Bluetooth [game pad](#game-pads). Many need two buttons at once, such as a direction and jump, and the Fetch remote sends only one at a time. Your [phone](#phone-game-pad) works as a game pad too.

To delete a local game or start it over, go to Settings › Games › Your games. Starting over removes the resume point, in-game saves and both save slots. Local and USB games use the same save folder, `games/saves`, so games with identical filenames can share progress.

### Save slots and game options

While playing a console game, press Back and choose **Options**. Select **Slot 1** or **Slot 2**, then **Save state** or **Load state**. Confirming a save replaces the previous state in that slot. Loading replaces your current progress. Saving, loading and rewind depend on emulator support.

**More settings** controls rewind, speed, volume and A/B swapping for both players. Double speed mutes game audio. At normal speed, volume can be off, 50% or 100%. See [Player 1 Xbox shortcuts](controllers.md#player-1-xbox-shortcuts) for quick saves, loads and rewind.

### Cheat codes

The **Cheats** menu supports manual entry for NES, Mega Drive, Game Boy Advance and PlayStation games. Choose **Enter code** and follow the format shown for that console. Up and Down change a character. OK advances and enables the code at the last character. Up to 16 codes can be active at once. **All off** clears them.

The source preview includes an empty cheat catalogue. **Browse** appears only when a developer has built in an authorised local catalogue and a title matches the game file. The optional importer is documented in `scripts/import-catalog.py`.

### Network library

**Games › Network › Connection settings** offers HTTPS for a compatible library service or SMB 2/3 for a Windows or NAS share. HTTPS is the default. SMB requires the optional Alpine helper. Use a dedicated read-only account on a trusted LAN. The box stores the SMB login locally without encryption. Switching to HTTPS keeps it. **Forget login** removes it.

**Test and save** contacts the server and saves settings only after a successful listing. The network list supports up to 10,000 games. SMB lists one folder and skips subfolders and `.bin` files. Both protocols skip `.cue` files. For PlayStation over the network, use a single `.chd` or `.pbp` file.

Network saves are separate from local and USB saves. Back up `games/network-saves` before changing builds. See [moving network game saves](network-saves.md) for older saves and how filenames affect progress.

### Picture settings

In Settings › Games you can choose sharp pixels or fill the screen (Picture size), and turn the blurred sides on or off (Show background effects). They change every console except PlayStation.

### Game sources

Here are some free games to start with. For more, search the web for "homebrew" and the name of the console.

<!-- source cards -->

#### Thwaite

![Drawing of a small town at night, where a rocket rises to stop one of three falling missiles.](./sources/thwaite.svg)

Defend a small town from missiles, night after night.

- Console: NES
- File: `thwaite.nes`
- Cost: Free, GPL-3.0
- Address: <https://github.com/pinobatch/thwaite-nes/releases>

#### Libbet and the Magic Floor

![Drawing of a ball that rolls across a tiled floor and colours each tile.](./sources/libbet.svg)

Roll over every tile of the floor in this puzzle game.

- Console: Game Boy
- File: `libbet.gb`
- Cost: Free, zlib licence
- Address: <https://github.com/pinobatch/libbet/releases>

#### µCity

![Drawing of a small city with towers, a power station and a train.](./sources/ucity.svg)

Build a city and keep it running.

- Console: Game Boy Color
- File: `ucity.gbc`
- Cost: Free, GPL-3.0
- Address: <https://github.com/AntonioND/ucity/releases>

#### Anguna

![Drawing of a stone doorway with two eyes in the dark, and a shield and a sword beside it.](./sources/anguna.svg)

Explore dungeons, find items and fight monsters. Each console has its own game.

- Console: Game Boy Advance or Atari 2600
- File: `anguna.zip` has the Game Boy Advance game, `anguna.gba`. The Atari 2600 game is `anguna.bin`: change `.bin` to `.a26` in the file name
- Cost: Free. Cartridges cost money
- Address by console:
  - Game Boy Advance: <https://www.bitethechili.com/anguna/>
  - Atari 2600: <https://www.bitethechili.com/anguna2600/>

#### Robo-Ninja Climb

![Drawing of a robot with a headband that jumps between two walls of spikes.](./sources/robo-ninja-climb.svg)

Jump from wall to wall, and stay off the spikes.

- Console: NES or Atari 2600
- File: `roboninja-climb.zip` has the NES game, `robo-ninja-climb.nes`. The Atari 2600 game is `robo-ninja-climb.bin`: change `.bin` to `.a26` in the file name
- Cost: Free
- Address: <https://www.bitethechili.com/roboninja-climb/>

#### Borderline

![Drawing of an hourglass that holds two worlds, a sunny sea and a stormy night.](./sources/borderline.svg)

A short adventure. Every 30 seconds you move between two worlds.

- Console: Super Nintendo
- File: `Borderline1.0.smc`
- Cost: Free
- Address: <https://lockeddoorpuzzle.itch.io/borderline>

#### Miniplanets

![Drawing of a robot that jumps over a small round planet, with a ringed planet and stars behind.](./sources/miniplanets.svg)

Run and jump around tiny round planets to find Qisha's children, by Sik.

- Console: Mega Drive
- File: `Miniplanets REMIX Ver (REV04).bin`, in the list of files at the address
- Cost: Free. The code has the zlib licence
- Address: <https://github.com/sikthehedgehog/miniplanets>

#### Heroes Against Demons

![Drawing of rows of gems, shields and swords, with three potions matched in a row.](./sources/heroes.svg)

Swap potions, gems and swords to match three in a row.

- Console: Master System or Game Gear
- File: `.sms` in a `.zip` for the Master System, `HeroesAgainstDemons.gg` for the Game Gear
- Cost: Free
- Address by console:
  - Master System: <https://2minds.itch.io/heroes-against-demons>
  - Game Gear: <https://2minds.itch.io/heroes-against-demons-game-gear-edition>

#### Buzzy Bee

![Drawing of a bee that flies from flower to flower.](./sources/buzzy-bee.svg)

Fly a bee from flower to flower, and stay away from the wasps.

- Console: PlayStation
- File: `BuzzyBee_v1.1_image.zip`, with a `.cue` file and a `.bin` file inside. Add both
- Cost: Free. The code has the MIT licence
- Address: <https://ndr008.itch.io/buzzy-bee>

<!-- end of source cards -->

The pictures are drawings, not screenshots of the games.

## Game pads

MightyBox can remember two Bluetooth pads. Both players can navigate the TV menus. Player 2 uses the second controller port when both the game and emulator support local multiplayer. The Game Boy Advance emulator has no second port or link cable support. See [controller support and Xbox shortcuts](controllers.md).

### Pair a game pad

1. On the TV, open Settings › Games › Game pad. Choose Pair a game pad.
2. Put the pad in pairing mode (see the table below).
3. Choose the pad on the TV and press OK.

| Game pad      | Pairing mode                                                                                                                              |
| ------------- | ----------------------------------------------------------------------------------------------------------------------------------------- |
| 8BitDo Micro  | Set the mode switch to S, press Home (the heart button), then hold Pair until the light blinks fast. It shows on the TV as Pro Controller |
| Other 8BitDo  | Use Switch mode, then hold Pair until the light blinks fast                                                                               |
| Switch Pro    | Hold the sync button on top until the lights move                                                                                         |
| PlayStation 4 | Hold Share and PS until the light bar flashes                                                                                             |
| PlayStation 5 | Hold Create and PS until the lights flash                                                                                                 |
| Xbox          | Hold the pair button on top until the Xbox button flashes fast                                                                            |

If yours isn't listed, check its manual. Next time you play, press Home on the pad to connect it again.

In your own games on an 8BitDo or Switch pad, + is Start and − is Select, and Home pauses and opens the Freetvbox menu. On other pads, press Back on the remote for that menu. Many games pause with Start, and some only take it from Player 1.

### Two players

You can pair two game pads. Your own NES, Super Nintendo, Mega Drive, Master System, PlayStation and Atari 2600 games for two players then have a Player 1 and a Player 2. [Mini golf](#mini-golf) is for two players too, and the other built-in games are for one player.

1. On the Game pad page, press Green ● to pair the second pad.
2. Press L or R on a pad to see which row it is.
3. Press Yellow ● to swap Player 1 and Player 2.

A pad on its own is always Player 1. Both pads work in the menus. If a pad that you play with turns off, the game pauses.

To use a different pad, choose the old one on the Game pad page and press Red ● to forget it.

## Phone game pad

1. Start a game on the TV.
2. On your phone, open the [web app](/using-web-app) and choose Remote.
3. Turn the phone sideways for a bigger pad.

<div class="phone-frames">
<div><img src="/screens/web-game-pad.png" width="804" height="1748" loading="lazy" alt="The phone game pad for a Super Nintendo game, with a cross pad, the A, B, X and Y buttons, L, R, Select and Start."></div>
</div>

On a computer, you can play with the keyboard. The page lists the keys.

## Hide the games

If nobody at your place plays, turn off Settings › Games › Show games in the menu.
