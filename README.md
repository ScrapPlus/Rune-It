# Rune It

An SKSE plugin (Skyrim SE, AE and VR through the Address Library) that adds two mini games to the enchanting table:

- **Rune Rings** when you craft an enchantment. The score sets the quality tier: Failed, Flawed, Standard, Fine, Superior or Masterwork. Each tier scales the effect magnitudes of the new enchantment.
- **Unweave Threads** when you disenchant. The score sets the outcome: Backlash, Partial, Clean or Perfect. A Perfect result can also roll a chance to keep the item.

Everything is configurable in game on a **Magelight settings page** opened from **Risa's All In One Menu** ("Rune It Settings"), through **SKSE Menu Framework** (pages: General, Enchanting, Disenchanting, About), and in `Data/SKSE/Plugins/RuneIt.ini`. Changes made on the Magelight page are saved to the ini as you make them.

## Credits

Rune It - An Enchanting Minigame was created by **kuroishitam**, who published it on Nexus Mods: [Rune It - An Enchanting Minigame](https://www.nexusmods.com/skyrimspecialedition/mods/201196). All credit for the original mod and its design goes to them. This repository is a community-maintained source for it (Magelight UI port, in-game settings page, fixes and additions) and is not an official release by the original author. Please get the mod itself from the Nexus page and support the author there.

## Licence

The original author released this mod under the **GNU General Public License v3.0**, so this modified version is also licensed under GPL-3.0: see [`LICENSE`](LICENSE). You may use, change and share it under those terms, and any version you distribute must stay under GPL-3.0 with its source available.

Changes from the original release (GPL-3.0 section 5a):

- 2026-12: 1.1.0, in-game Magelight settings page opened from Risa's All In One Menu.
- 2026-12: 1.1.1, disenchanting bonus XP takes decimals (`fCleanXP` / `fPerfectXP`); defaults cut to 1/100 (0.15 / 0.30).

Bundled third-party files keep their own licences (for example `MagelightUI_API.h`, MIT, (c) 2026 Severause).

## Requirements (players)

- SKSE64, Address Library for SKSE Plugins, Microsoft Visual C++ Redistributable 2015-2022 (x64)
- [Magelight UI](https://github.com/Severause/MagelightUI) 0.30.1 or newer (hosts the mini game overlay). Without it the plugin does nothing and the vanilla table is used. PrismaUI is not used by this version.
- SKSE Menu Framework (optional, for the in-game settings pages)

## Install

Copy the contents of `RuneIt_Data` into your `Data` folder (or install it as a mod):

```
Data/SKSE/Plugins/RuneIt.dll          <- you build this, see below
Data/SKSE/Plugins/RuneIt.ini
Data/Magelight/RuneIt/views/game/index.html
```

## Build

Same setup as the SKSE template this project is based on: Visual Studio 2022, CMake 3.21+, Ninja, vcpkg, and a CommonLibSSE-NG clone (`ng` branch). Set `COMMONLIB_SSE_FOLDER` and `VCPKG_ROOT`, then:

```
cmake --preset release
cmake --build build/release
```

Edit `AUTHOR_NAME` in `CMakeLists.txt` first.

## How it works

1. `src/Hooks.cpp` patches the `Run()` virtual of the table's *craft* and *disenchant* confirmation callbacks (vtable slot, so it is version independent).
2. When you confirm, `src/Flow.cpp` holds the vanilla action, works out a difficulty (enchant strength, soul gem size, your Enchanting skill) and starts the mini game through Magelight UI (`src/Minigame.cpp`, which uses the C API in `include/MagelightUI_API.h`).
3. The page (`Data/Magelight/RuneIt/views/game/index.html`) returns a score. `Flow.cpp` maps it to a tier, then runs the vanilla action and applies the outcome (scaling the new enchantment's effects, failing the craft, un-learning on backlash, returning items and so on).
4. Esc cancels the mini game and consumes nothing.

## JS interface

C++ calls `rfStart(json)` and `rfCancel('')` on the page (`InteropCall`). The page calls `rfReady('')` once and `rfResult(json)` when the player is done; both are registered with `RegisterJSListenerEx`, which installs the same `window.<name>(arg)` globals PrismaUI did, so the page is identical on both hosts. Listener callbacks arrive on Magelight's render thread, so `Minigame.cpp` hands the result to the game thread with `PostGameTask`. The payload shapes are in `include/Minigame.h`. `web-src/` holds the page source and `build.py`, which generates both the in-game page and the browser preview from one source.

## Licences

This project includes `include/MagelightUI_API.h` from Magelight UI (MIT, (c) 2026 Severause); its licence text is in `licenses/MagelightUI-LICENSE.txt`.

## Troubleshooting

Turn on **Debug logging** (General page) and check `Documents/My Games/Skyrim Special Edition/SKSE/RuneIt.log`. Magelight's own log (`Magelight.log`, same folder) names the page and says why a view did not load; its lines are also copied into `RuneIt.log` with a `Magelight:` prefix. The log shows each confirmation the hooks see, the computed difficulty, the score and the tier. If nothing is logged when you confirm a craft, the hook is not firing for your game version; please report the log.

## Known limits

- The page needs Magelight's UI mode (cursor up, keyboard to the page) over the crafting menu. If another mod's page already holds UI mode the plugin falls back to the vanilla table for that craft.
- The page handles Esc itself (the plugin turns on Magelight's Escape capture for the view). Magelight's own toggle key (PageUp by default) also closes UI mode, which cancels the run and consumes nothing.
- Magnitude scaling applies to enchantments created by the craft. Charge and soul gem usage stay vanilla.
- Premade enchanted items cannot be stripped, so "keep without enchantment" does not apply to them.
