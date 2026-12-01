# Tower Dash

A steampunk vertical platformer in C++17 / SFML 3.0. Climb three themed towers (Factory, Foundry and Server Farm), beat a boss at the top of each, and chase gold medal times.

**[Play in the browser](https://chandramouleshwar-06.github.io/tower-dash/)**, no install needed.

## Build and run

```powershell
# from the project folder
$env:PATH = "$PWD\toolchain\mingw64\bin;" + $env:PATH
mingw32-make          # build main.exe
.\main.exe            # play
```

In VS Code: **Terminal → Run Build Task** (Ctrl+Shift+B), then run the **Run Tower Dash** task.

**First-time setup:** the toolchain, SFML and runtime DLLs are not stored in this repo. Download [WinLibs GCC 14.2.0 UCRT](https://winlibs.com/) into `toolchain/mingw64/` and [SFML 3.0.0 (GCC 14.2.0 MinGW 64-bit)](https://www.sfml-dev.org/download/sfml/3.0.0/) into `SFML/`, then copy the SFML `.dll` files from `SFML/bin/` and the GCC runtime DLLs (`libgcc_s_seh-1.dll`, `libstdc++-6.dll`, `libwinpthread-1.dll`) from `toolchain/mingw64/bin/` next to `main.exe`.

Once set up, the project is self-contained:
- **Toolchain:** `toolchain/` holds WinLibs GCC 14.2.0 UCRT, the compiler the SFML 3.0.0 binaries were built with.
- **SFML:** `SFML/` holds SFML 3.0.0.
- **Runtime DLLs:** the SFML and GCC DLLs sit next to `main.exe`.

## Browser version

The same C++ sources also compile to WebAssembly with [Emscripten](https://emscripten.org/). SFML has no web target, so `web/sfml-shim/` provides a small stand-in for the parts of SFML 3 the game uses, built on SDL2, WebGL2, SDL_ttf and SDL_mixer. In the browser, progress is saved to `localStorage` instead of `save.txt`.

```bash
bash web/build.sh                 # needs emsdk activated; output in web/dist
python -m http.server -d web/dist # then open http://localhost:8000
```

Every push to `main` rebuilds the web version and deploys it to GitHub Pages (`.github/workflows/deploy.yml`).

## Controls

| Key | Action |
|---|---|
| ← → (or A/D) | Run |
| Space | Jump (hold for higher) / wall-jump / jump off a ladder |
| ↑ ↓ (or W/S) | Climb ladders |
| X or Shift | Dash: once you have the Dash Core; it also smashes cracked walls |
| Esc / P / MENU button | Pause menu |
| R | Restart the tower |
| F1 | Toggle debug hitboxes. They're on by default; change that in Settings. |

## Game rules

- **Deaths and checkpoints:** any hazard kills in one hit, and you respawn at the last checkpoint valve. The HUD counts deaths.
- **Abilities:** the Dash Core is in Tower 1 and the Wall Gloves are in Tower 2. Both are kept permanently once found.
- **Collectibles and doors:** each tower hides 3 brass cogs. Coloured keycards open matching blast doors, which act as shortcuts.
- **Medals:** each tower has bronze, silver and gold target times, plus a hidden developer time.
- **Progress:** best times, medals, cogs, unlocks and settings are saved to `save.txt`. Settings has a RESET PROGRESS option.

## Content pipeline

| Script | Output |
|---|---|
| `python generate_assets.py` | All pixel-art PNGs, written to `assets/textures/` |
| `python generate_sounds.py` | Chiptune sound effects and music, written to `assets/sounds/` |
| `python tools/build_levels.py` | `levels/*.txt`, the ASCII maps. These can also be edited by hand; the format is documented at the top of the script. |
| `python tools/check_levels.py` | Validates every level: widths, spawn and exit, keys and doors, cogs, routes up |

Hazard timing lives in the `@set` and `@at` lines of each level file (`period`, `offset`, `on`, `speed`, `range`). That is where to tune difficulty.

## Test and debug flags

```text
main.exe --check                      load every asset and level, simulate 2 s each
main.exe --level 2                    jump straight into tower 2
main.exe --boss 1                     jump straight into the Steam Golem fight
main.exe --at 46,34                   start on a specific tile
main.exe --screenshot out.png --frames 120 [--script "0:R;20:U"] [--abilities]
```

`--script` feeds timed input for automated tests:
- `L` `R` `U` `D` hold a direction
- `J` holds jump
- `j` presses jump
- `x` presses dash

Test runs never write `save.txt`.

## Source layout

```text
src/Entity.hpp     abstract base: sprite, velocity, update(), draw(), getBounds()
src/Player.*       SteamMan physics: one-way floors, ladders, dash, wall-jump, coyote time, jump buffer
src/Enemy.*        Spikes, PatrolBot, Drone, Turret, SteamVent, Crusher, ElectricFence
src/Boss.*         SteamGolem, FurnaceGuardian, DrillChase
src/Level.*        level loader, tile collision, ladders, doors, crumbling floors, conveyors, tile rendering
src/Game.*         window, state machine, camera, HUD, menus, main loop
src/Assets.hpp     textures, font, sounds   src/Audio.hpp   sound pool + music
src/Particles.hpp  dust, sparks, steam     src/SaveData.hpp  save.txt   src/UI.hpp  text + buttons
```

Font: Press Start 2P by CodeMan38 (SIL Open Font License).
