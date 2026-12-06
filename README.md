# Galagatris

A 2-player local battle game that mashes **Galaga** and **Tetris** together, built with [raylib](https://www.raylib.com/) in C++17. One keyboard, two players, no assets, one source file.

## Game modes

Pick one on the title screen (`↑`/`↓` then `Enter`, or press `1` / `2` / `3`):

1. **Play as Tetris** - you drop blocks, the CPU flies the ship
2. **Play as Ship** - you fly the ship, the CPU drops blocks
3. **Two players** - local versus on one keyboard

`←`/`→` changes the CPU difficulty (**Easy / Normal / Hard**). Difficulty changes how fast the CPU thinks, how well it plays and how often it dodges or aims missiles. In the CPU modes the human can use either key set.

## Controls

| | **Tetris Player** | **Ship Pilot** |
|---|---|---|
| Move | `A` / `D` (1P: also `←` / `→`) | `←` / `→` (1P: also `A` / `D`) |
| Action | `W` rotate, `S` soft drop, `E` hard drop, **`Q` launch missile** (1P: arrows, `Space`, `X`) | **`↑` or `Right Shift`** fire (1P: also `Space` / `W`) |
| Wins by | Draining the ship's hull (5 HP) | Demolishing 180 blocks **or** topping out the stack |

`P` pauses, `M` returns to the menu (from pause / game over), `Enter` starts / rematches, `Esc` quits.

## How it plays

- The Tetris player gets the classic 7 tetrominoes **plus 9 wild shapes** (dot, domino, corner, plus, U, P, long-L, stairs...).
- Every **line cleared** earns a missile charge (bank up to 3), and a free charge also trickles in every few seconds. Press `Q` and the current piece turns into a **phase missile** that screams down the board through the stack and into the ship lane. A red warning lane shows the ship where it will land.
- The ship's bullets hit the falling piece (1 hit per block) and the **locked stack (2 hits: the first cracks a block, the second destroys it)**. When a block is destroyed, the blocks above it drop down. Shooting a missile **shrinks** it, so you can whittle it down to dodge it.
- Gravity speeds up over time. Matches usually last 1-2 minutes.

## The CPU players

- **CPU Tetris** tries every rotation and column for each piece and scores them (lines, height, holes, bumpiness). When it has a charge it lines the piece up with your ship and fires a missile (on Hard it leads your movement).
- **CPU Ship** dodges missiles after a reaction delay (and sometimes doesn't notice them), and aims at the columns that would break nearly-full rows.

## Build & run

You need **raylib 5.0+** and a C++17 compiler (g++, clang++, or MSVC).

**Linux**
```bash
sudo apt install build-essential libraylib-dev   # or build raylib from source
make run
```
**macOS**
```bash
brew install raylib
make run
```
**Windows** - install [w64devkit](https://github.com/skeeto/w64devkit) + raylib (or use the raylib installer), then `make`.

**Any OS with CMake** (downloads raylib automatically if it isn't installed)
```bash
cmake -B build
cmake --build build
./build/galagatris
```

## Tweaking balance

All the knobs live at the top of `src/main.cpp`:

`SHIP_MAX_HP`, `DEMOLISH_GOAL`, `MAX_CHARGES`, `CHARGE_INTERVAL`, `SHIP_SPEED`, `FIRE_COOLDOWN`, the CPU tables (`AI_REACTION`, `AI_TETRIS_DELAY`, ...), the `SHAPES[]` table (add your own pieces - they're just cell offsets plus a spawn weight), and the gravity curve in `UpdatePlay`.

## Ideas for extending it

- Sound effects / music (`InitAudioDevice`, `LoadSound`)
- Gamepad support
- Power-ups dropped from cleared lines (shield, spread shot)
- Enemy "Galaga" formations that the Tetris player can also control
- Online play with a tiny UDP netcode layer

## License

MIT - see [LICENSE](LICENSE).
