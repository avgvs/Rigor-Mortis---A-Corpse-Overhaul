# Rigor Mortis - A Corpse Overhaul

An SKSE plugin for Skyrim SE/AE. The dead stiffen, freeze on snow, thaw by a fire, swell up, rot, dry out and end as skeletons.

Download: [Nexus Mods](https://www.nexusmods.com/skyrimspecialedition/mods/206166)

- Rigor mortis sets in a few hours after death and fades later. Force a stiff joint far enough and it breaks loose for good.
- Bodies on snow frost over and freeze solid. A frozen body doesn't rot until a fire or a warm room thaws it.
- People go through every stage, with fluids on the ground and real holes in the flesh. Creatures stiffen and freeze.
- Maggots crawl in open wounds, and flies buzz around rotting bodies.
- Crows circle over dead people and larger animals, come down to eat, and fly off when you get close.
- People raised from the dead stay as rotten as they were, and go on rotting when they fall again.
- The mod never removes a body, and everything it carries can still be looted.
- Two speeds, or your own times. Bodies can also stop at the stage you choose.

Tested on Skyrim 1.5.97.

Requires [SKSE](https://skse.silverlock.org/) and [Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444).

Optional:
- [Immersive Death Cycle](https://www.nexusmods.com/skyrimspecialedition/mods/97048): rotting bodies and bones for creatures.
- [Dismembering Framework](https://www.nexusmods.com/skyrimspecialedition/mods/126203): frozen limbs snap off.
- [Flesh and Steel](https://www.nexusmods.com/skyrimspecialedition/mods/200900) 1.5 or later: the same, still experimental.

Settings: `Data\SKSE\Plugins\RigorMortis.ini`. Log: `Documents\My Games\Skyrim Special Edition\SKSE\RigorMortis.log`.

## Building

Requirements:
- Visual Studio 2022 with the C++ tools and a Windows SDK
- CMake
- vcpkg

```
git clone https://github.com/avgvs/Rigor-Mortis---A-Corpse-Overhaul.git
cd Rigor-Mortis---A-Corpse-Overhaul
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows-static
cmake --build build --config Release
```

CommonLibSSE-NG is included in `extern`, with `patches/commonlibsse-ng-skyrim-1.7.patch` already applied.

The plugin is `build\Release\RigorMortis.dll`. It installs to `Data\SKSE\Plugins\`, together with `RigorMortis.ini`. This repository has only the source: the textures, the meshes and `Rigor Mortis.esp` come with the download on Nexus Mods. The scripts in `tools` are the ones used to make them.

The project was first called Stages of Death, and some names in the code still say so.

## Credits

A.V.G.V.S (author), Claude (code), CommonLibSSE NG and spdlog (MIT). License: MIT.

The dried bodies and skeletons of Khajiit and Argonians in the download were adapted from these mods. The MIT license doesn't cover them:
- [Undead FX](https://www.nexusmods.com/skyrimspecialedition/mods/5197) by WDog367
- [Beast Skeletons](https://www.nexusmods.com/skyrim/mods/28957) by Prometheus (Issgard)
