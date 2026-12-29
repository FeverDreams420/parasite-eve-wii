# Parasite Eve for Wii

A native Wii homebrew version of Parasite Eve (PS1). It is not an emulator: the game code is
compiled for the Wii. It is unofficial, and built on version 0.18.1 of the
[Parasite Eve PC port](https://github.com/khasinski/parasite-eve-pc) and
[its PsyZ fork](https://github.com/khasinski/parasite-eve-psyz) by khasinski and contributors.
Please report Wii problems here, not to them.

![Aya's menu with the Wii Remote pointer](docs/images/wii-pointer.png)

**This is an early test version. Save often, in more than one slot.**

## What you need

- A Wii that can run homebrew, and an SD card (or USB drive)
- Your own copy of the original North American discs, as `.bin`, `.cue` or `.chd` images.
  **No game data is included, and none can be provided.**
- A GameCube controller, Wii Remote, Nunchuk or Classic Controller

## Install

1. Download the zip from [Releases](https://github.com/FeverDreams420/parasite-eve-wii/releases) and
   copy its `apps` folder to the root of your SD card.
2. Put your disc images in `/apps/parasite-eve/`, named `disc1.bin` and `disc2.bin`.
3. Start Parasite Eve from the Homebrew Channel or your loader.

Use unmodified disc images. Font-patched ones can stop at the first line of dialogue.

## Controls

| PlayStation | GameCube | Remote sideways | Remote and Nunchuk | Classic |
|---|---|---|---|---|
| Move | stick, D-pad | D-pad | stick, D-pad | left stick, D-pad |
| Cross (act, confirm) | A | 2 | A | b |
| Circle (cancel, run) | B | 1 | B | a |
| Triangle | Y | A | C | x |
| Square | X | B | Z | y |
| L1, R1 | L, R | none | 1, 2 | L or ZL, R or ZR |
| Start, Select | Start, Z | +, - | +, - | +, - |
| Settings menu | Z and Start | HOME | HOME | HOME |

## Saves

Saves are in `/apps/parasite-eve/bu00` and `bu10`, one folder per memory card. They use the same
format as the PC version, and original PlayStation saves load too.

## What works

| | |
|---|---|
| Runs on a real Wii | Yes, with limited play so far |
| Picture, sound, opening movie | Yes |
| Loading PlayStation saves | Tested in the Dolphin emulator |
| Battles | Tested in Dolphin, with shortened fights |
| Writing and replacing a save | Tested in Dolphin |
| Swapping to disc 2 | Tested in Dolphin; automatic when `disc2.bin` is on the card |
| Boss fights | 15 of 19 tested in Dolphin, see below |
| A full playthrough, the bonus Chrysler Building | **Not tested yet** |
| Japanese discs, mods | Not tested on Wii |

### Boss fights

These started, played and ended without a crash in Dolphin. The tests used a level 32 save, kept
Aya's HP topped up and cut the boss's HP to finish the longer fights, so they do not show that the
difficulty is right.

- **Work:** Eve (Day 1 and the carriage), sewer Alligator (Day 1), Giant Dogman, Sheeva, Hospital
  Spawn, Giant Slime, Giant Spider, Crab, Triceratops, Tyrannosaur, the final Eve at the Statue of
  Liberty, and all three Ultimate Being fights
- **Not tested yet:** Central Park Worm, sewer Alligator (Day 5), Centipede, and the first Eve fight
  at the Statue of Liberty. Their rooms load, but the test did not start the fights.

## If something goes wrong

The game writes `/apps/parasite-eve/log.txt`. When you report a problem, include that file and say
where you were in the game.

## Building

See [platform/wii/README.md](platform/wii/README.md). Clone with the submodule (PsyZ with its Wii
backend, kept in this repository's `psyz-wii` branch):

    git clone --recurse-submodules https://github.com/FeverDreams420/parasite-eve-wii.git

## Legal

An unofficial fan project, not affiliated with or endorsed by Square Enix, Sony or Nintendo.
Parasite Eve belongs to Square Enix. See [LICENSE.md](LICENSE.md) and
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
