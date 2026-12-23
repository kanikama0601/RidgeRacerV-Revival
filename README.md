<div align="center">

<img src="sce_sys/icon0.png" width="128" alt="Ridge Racer V Revival icon">

# Ridge Racer V Revival

**A native C++ engine that runs Ridge Racer V on the PS Vita**

[Download](https://github.com/kanikama0601/RidgeRacerV-Revival/releases/latest) ・ [Installation](#installation) ・ [Controls](#controls) ・ [Developer notes (Japanese)](docs/DEVELOPMENT.md)

**English** | [日本語](README_jp.md)

</div>

---

This project runs the PS2 game *Ridge Racer V* (Japanese version, SLPS-20001) by reading its data at run time from **an image made from your own disc**. It is not an emulator: the original game's logic was analysed and rewritten in C++.

> [!IMPORTANT]
> Neither this repository nor the released VPK contains any game data. To play, you need an image made from a disc you own.

## Features

- **Handling based on the original game** — cars, rivals and cameras are calculated every 1/60 second with the same formulas, in the same order, as the original
- **960×544 widescreen** — both races and menus are laid out for the Vita's screen
- **7 courses and 27 cars** — with day, evening and night settings, reverse courses and paint changes
- **The presentation is here too** — opening, introduction, ending, race commentary, electronic billboards and replays
- **RIDGE CITY FM** — a music player with the DJ and the soundtrack, to enjoy while watching cars run

### Added in this port

- Saving (up to 10) and playing back replays
- Choosing the time of day in Time Attack
- Changing the button assignments and the stick's dead zone
- Switching which car the camera follows in RIDGE CITY FM

## Game modes

| Mode | Description | How to unlock |
|---|---|---|
| GRAND PRIX | Race 13 rivals and aim to win the GP | Available from the start |
| TIME ATTACK | Compete for the best time over 3 laps | Available from the start |
| FREE RUN | Drive with no lap limit | Available from the start |
| DUEL | One-on-one against a rival | In Time Attack, beat the same rival's record in both STANDARD and EXTRA |
| DUEL (BATTLE ROYAL) | Race against four rivals | Beat all four rivals in DUEL |
| 99 TRIAL | A 99-lap endurance race | Win BATTLE ROYAL, or drive 999 km in total |
| PAC-MAN | Race against four ghosts | Drive 3,000 km in total and win two Grands Prix in order |

DESIGN, GARAGE and RECORD are also available. As in the original game, you gain cars and engines according to your race results.

## Installation

### Requirements

- A PS Vita with HENkaku, Ensō or similar installed
- `libshacccg.suprx` (if you do not have it, see [this guide](https://cimmerian.gitbook.io/vita-troubleshooting-guide/shader-compiler/extract-libshacccg.suprx))
- An image made from your own disc of the Japanese version of *Ridge Racer V* (SLPS-20001), as an `.iso` or a MODE2/2352 `.bin`

### Steps

1. Download the VPK from [Releases](https://github.com/kanikama0601/RidgeRacerV-Revival/releases/latest) and install it with VitaShell or a similar tool.
2. Put exactly one disc image in `ux0:data/RRV/`. Any file name will do.
3. Launch the game from LiveArea.

```text
ux0:data/RRV/
├── (disc image).iso or .bin             <- you put this here
├── save.dat, save2.dat, save3.dat       save data
├── replay01.dat to replay10.dat         saved replays
└── log.txt                              log
```

> [!NOTE]
> There is no autosave. Save your progress with SAVE in SELECT GAME MODE.

## Controls

### Racing

| Button | Action |
|---|---|
| Left stick / D-pad left and right | Steer |
| `×` | Accelerate |
| `□` | Brake |
| `R` / `L` | MT: shift up / shift down<br>AT: accelerate / brake |
| `△` | Change the view |
| `START` | Pause |

Everything except steering and `START` can be reassigned in CONTROLLER under OPTION.

### Menus

| Button | Action |
|---|---|
| D-pad | Select |
| `○` | Confirm |
| `×` | Back |
| `□` | Change the paint (car select screen) |

### Replays

| Button | Action |
|---|---|
| `△` | Change the camera |
| `□` | Save the replay |
| `START` | Exit |

Saved replays can be played back and deleted in REPLAY under OPTION. If all 10 slots are full, pressing `□` again replaces the oldest one.

Hold `SELECT` and press `△` to toggle the display of FPS and other information.

### Driving tips

- **Drifting**: At 120 km/h or more, release the accelerator (or brake) and steer at the same time to start a slide. Once sliding, get back on the accelerator and countersteer to straighten out. How easily a car slides differs from car to car.
- **Starting**: Press the accelerator about 0.5 seconds before the signal for a quick start. Too early and the wheels spin, slowing you down.

## Troubleshooting

| Symptom | What to check |
|---|---|
| `Shaders could not be compiled.` appears | Is `libshacccg.suprx` in `ur0:data/`? |
| `No disc image found.` appears | Is there an `.iso` or `.bin` in `ux0:data/RRV/`? |
| `not a PlayStation 2 disc image` or similar appears | Is the image intact, and is it the Japanese version? |

If that does not solve the problem, please report it in [Issues](https://github.com/kanikama0601/RidgeRacerV-Revival/issues) with the contents of `ux0:data/RRV/log.txt`. Do not attach disc images or any other game data.

## Known limitations

- VS (versus) mode is not playable.
- Discs other than the Japanese version (SLPS-20001) have not been tested.
- Testing during development is done mainly on a Mac and Vita3K.
- Some graphics and sounds differ slightly from the original game.

## Development

Build instructions, the test programs and the release process are described in [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) (in Japanese).

## License and rights

The code in this repository is under the [MIT License](LICENSE). [vitaGL](https://github.com/Rinnegatamante/vitaGL), used for rendering, is under LGPL-3.0.

*Ridge Racer V* and its assets belong to their respective rights holders. This is an unofficial project and is not affiliated with them.
