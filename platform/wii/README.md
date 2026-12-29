# Wii build

Experimental. See the [main page](../../README.md) for what has been tested, and for installing.

## Build

Needs devkitPro with devkitPPC, libogc and libfat, and the PsyZ checkout in `third_party/psyz`
with its `src/wii` folder.

    C:/devkitPro/msys2/usr/bin/bash platform/wii/build.sh

The result is `build-wii/parasite-eve-wii.dol`. It looks for `disc1` and `disc2` (`.cue`, `.bin`
or `.chd`) in `/apps/parasite-eve` on the SD card or a USB drive, and logs to the screen.

## Controls

A GameCube controller in port 1 or the first Wii Remote. With a stick, a gentle push walks and a
full push runs.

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

Point the Remote at the TV on the title screen, in menus and at dialogue choices: a hand shows, the
game's own cursor follows it and A picks what is under it. This works with or without a Nunchuk.
A Remote alone is held upright while it points: A confirms, B cancels, 1 is Triangle and 2 is Square.
Away from those screens it goes back to the sideways controls. The D-pad or stick hides the hand
until the Remote is moved. Walking and choosing battle targets do not use the pointer.

The menu has volume, picture, run and pointer settings, saved in `settings.txt` beside the disc image.

## Parts

- `wii_main.c`: entry point, replacing the desktop `src/main/boot/main.c`
- `settings_menu.c`: the HOME menu
- `save-editor/samples/bu00` holds saves to try; `bu00` and `bu10` beside the disc image are the cards
- `sdl_shim.c`, `include/SDL3`: the few SDL calls the game's own sources make
- `limits.ld`: fails the link when static data no longer fits in MEM1
- `third_party/psyz/psyz/src/wii`: PsyZ backend (libogc threads and clock, controllers, video)
  - `wii_raster.c`: draws PS1 primitives into VRAM on the CPU, matching PsyZ's software renderer
  - `wii_video.c`: shows the displayed part of VRAM on the TV through GX
  - `wii_audio.c`: resamples the software SPU's 44.1 kHz to 48 kHz
  - `wii_audio_out.c`: audio thread, lock and playback, 53 ms ahead; `Wii_AudioStats` counts late blocks

Desktop-sized buffers are cut down under `#ifdef __wii__`.

For test runs, `/apps/parasite-eve/pad.txt` replaces the controller: lines of `frame buttons`
(decimal, then `WII_PAD_*` bits in hex), at most 64, each held until the next line's frame.
Two more numbers point at the screen, in thousandths from its left and top.

Discs whose text uses letters past the original 78, such as font patches, stop at the first such
line, on every platform.

## Byte order

Done:

- **Draw packets.** A packet is a list of native 32-bit GP0 words. `include/pe1/byte_order.h` (and
  the `PSYZ_GP0_*` macros in PsyZ's `libgpu.h`) declare the fields inside each word in reverse on
  a big-endian CPU, so writing a field and writing the whole word agree. Reach a whole word with
  `PE1_GP0_WORD(packet->x0)`, never `&packet->x0`. Colours outside packets (`RenderColor`) stay
  `r, g, b, code` in memory; `PE1_COLOR_WORD` converts.
- **GTE loads and matrices.** A GTE register holds x in the low half and y in the high half, but in
  memory they are separate halfwords. The macros in `gte.h` and the `psyq/libgte` files read and
  write them one by one (`Pe1_GteReadPair`, `Pe1_GteWritePair`). Colours are read as bytes; colour
  and screen results are stored as native words.
- **Positions and animation frames.** 16.16 numbers read both whole and by half are declared with
  `PE1_LOW_HIGH(fraction, integer)`, which puts the low part where the CPU keeps it. This covers
  actor positions and frames, and the frame counters of animated backgrounds.
- **Battle flags.** Turn, attack, result, status, armour and animation event words are read both with
  masks and by named bits. `PE1_BITS(...)` declares the bits lowest first and must fill the word.
  An enemy's rank, kind and ids are halfwords that scripts write by byte (`PE1_LOW_HIGH`).
- **Disc tables** in the executable: rooms, `PE.IMG` sectors, audio directory, menu widgets.
- **Room files.** `src/main/scene/archive_order.c` converts an archive in place, once, right after it
  is read; on a little-endian CPU it does nothing. `SceneArchive_ToNative` does the record tables
  every `PE.IMG` archive shares and the models and animations they point to, `SceneRoom_ToNative`
  also a room's scripts, floor, background layout and cameras. An archive that points outside itself
  is refused.
- **Pictures.** Only the numbers around them are converted: the headers of TIM files and of upload
  lists (`TimImage_ToNative`, `TimTable_ToNative`, `TitleImages_ToNative`), and movie sector headers.
  Pixels and palettes keep PS1 order in memory and in VRAM, so uploads need no swap; code that
  works out a pixel uses `Pe1_ReadLe16` and `Pe1_WriteLe16`. PsyZ's MDEC decoder (`libpress`) reads
  its input by byte, and its tables are declared in that order.
- **Models and animations.** Actor models, their animations, effect models and the weapon range dome,
  in every archive that has them. Vertex colours, `u` and `v`, byte angles and matrix commands are
  bytes and stay as they are. The city map (`fx_common`) has two files of its own, converted by
  `CityModels_ToNative` and `CityPaths_ToNative`; the latter leaves the text and sounds.
- **Sound.** Sequences, sample headers and instrument records stay in disc order in memory, as they are
  copied and compared whole, and are read with `Pe1_ReadLe16` and `Pe1_ReadLe32` where they are
  used (`Akao_LoadInstruments` for records). SPU memory keeps PS1 order. Command arguments, tempo and
  bank pitch, read by part, are declared with `PE1_LOW_HIGH`.
- **Resident data pack** (text tables, items, growth, levels, spells). `ResidentPack_ToNative`
  converts it once, in `Scene_LoadSceneData`.

Left:

- **Save files** must stay little-endian to be shared with the PC version and emulators.

## Tests

`sh platform/wii/tests/run.sh` (Linux or WSL) runs the converted code as a little-endian program and,
under `qemu-ppc`, as a big-endian one, against the same expected values. The sound test compares
every sample with the original code's; it needs `gcc -m32`, because on 64-bit hosts commands
0xA8 to 0xAD (volume, pan and pitch of all sound effects) miss their track fields. To find code that takes a
packet field's address, syntax-check the sources with `-DPE1_GP0_AUDIT`; only `offsetof` may fail.
With `-DPE1_GTE_AUDIT`, pointer type warnings list what each GTE load and store is given.
