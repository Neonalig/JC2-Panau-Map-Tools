# Panau Map Tools

![Panau Map Tools](artwork/cover.png)

Scroll to zoom towards the cursor. Drag to pan, even over an icon, or move the pointer to the edge of the PDA or beacon drop map. **Radar Dots** puts nearby targets on the minimap.

| Dot | Meaning |
| --- | --- |
| Red | Destruction target |
| Green | Resource or pickup |
| Purple | SAM site |
| Cyan | Faction item |
| Yellow | Mission objective |
| Blue | Bridge Limbo, a bridge not yet flown under |

Enable **All Remaining** to see uncollected items, destructibles, SAM sites and Bridge Limbos across Panau at every zoom. The map updates from live progress. Leave it off to set each category separately.

**Map Markers** and **Radar Markers** each offer Dots, Icons and Adaptive. Zoom past the original map limit to reveal HUD icons for parts, cash, chaos objects and colonels. Adaptive keeps overlapping targets as dots. Radar icons stay clear of the player arrow.

**Fast Travel** appears in discovered settlement details once you unlock extraction. It works in free roam without heat. GPS arrows turn red when you travel against them and show further ahead at speed. Clear GPS on Arrival defaults to 75 m.

You can use [Black Market Improvements](https://github.com/Neonalig/JC2-Black-Market-Improvements) alongside Panau Map Tools. Remove older combined PDA packs and loose copies of `pda.blz` first.

## Installation

Requires Steam Just Cause 2, a Win32 ASI loader and [Asset Composition](https://github.com/Neonalig/JC2-Asset-Composition) 1.32.0 or later. Install and deploy the ZIP through Vortex. Open **Mods > Panau Map Tools** in the main or pause menu. Restart after changing Fog of War, Map Zoom, Frame Rate Fix, Edge Pan or Drag Over Icons.

- [Installation and testing](INSTALL.md)
- [Find Just Cause 2 mods on Nexus Mods](https://www.nexusmods.com/games/justcause2/mods)
- [Download Vortex](https://www.nexusmods.com/site/mods/1)
- [MIT license](LICENSE)

## Build

Keep [Asset Composition](https://github.com/Neonalig/JC2-Asset-Composition) and [Vortex Extension](https://github.com/Neonalig/JC2-Vortex-Extension) beside this repository. Set `VCPKG_ROOT` for zlib. Run from the parent folder with PowerShell 7.4+, Node.js, CMake, Visual Studio's Win32 C++ tools, vcpkg with zlib and Python 3.10+ and Pillow 11.2.1 or later.

```powershell
& './Vortex Extension/build-fomods.ps1' -Project 'Panau Map Tools' -GamePath "<game folder>"
```

The ZIP goes in `releases/`.

For a loose PDA bundle, edit `PanauMapTools.ini` or pass `--ini "<settings file>"`. Use `--source "<existing pda.blz>"` to compose with a modified PDA. Completion dots also require the ASI.

```powershell
python Build-MapTools.py "<game folder>" build/dropzone/PanauMapTools/gui/pda.blz
```

## Settlement data

At startup, Panau Map Tools reads settlements and completion targets from the installed game. The first launch builds `AssetComposition/generated-cache/world-objects-v2.bin`. The cache rebuilds when the archives change. Discovery and completion progress come from the active game.

Just Cause 2 © 2010 Square Enix Ltd. Developed by Avalanche Studios. All game assets, trademarks and other third-party materials belong to their respective owners. This unofficial project is not affiliated with or endorsed by Square Enix or Avalanche Studios.
