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
| Pink | Bridge Limbo, a bridge not yet flown under |

**Fast Travel** appears in discovered settlement details once you unlock extraction. It works in free roam without heat. GPS arrows turn red when you travel against them and show further ahead at speed. Clear GPS on Arrival defaults to 75 m.

You can use [Black Market Improvements](https://github.com/Neonalig/JC2-Black-Market-Improvements) alongside Panau Map Tools. Remove older combined PDA packs and loose copies of `pda.blz` first.

## Installation

Requires Steam Just Cause 2, a Win32 ASI loader and [Asset Composition](https://github.com/Neonalig/JC2-Asset-Composition). Install and deploy the ZIP through Vortex. Open **Mods > Panau Map Tools** in the main or pause menu. Restart after changing Fog of War, Map Zoom, Frame Rate Fix, Edge Pan or Drag Over Icons.

- [Installation and testing](INSTALL.md)
- [Find Just Cause 2 mods on Nexus Mods](https://www.nexusmods.com/games/justcause2/mods)
- [Download Vortex](https://www.nexusmods.com/site/mods/1)
- [MIT license](LICENSE)

## Build

Keep [Asset Composition](https://github.com/Neonalig/JC2-Asset-Composition) and [Vortex Extension](https://github.com/Neonalig/JC2-Vortex-Extension) beside this repository. Run from the parent folder with PowerShell 7.4+, Node.js, CMake and Visual Studio's Win32 C++ tools plus Python 3.10+.

```powershell
& './Vortex Extension/build-fomods.ps1' -Project 'Panau Map Tools' -GamePath "<game folder>"
```

The ZIP goes in `releases/`.

For a loose PDA bundle, edit `PanauMapTools.ini` or pass `--ini "<settings file>"`. Use `--source "<existing pda.blz>"` to compose with a modified PDA. Completion dots also require the ASI and catalog.

```powershell
python Build-MapTools.py "<game folder>" build/dropzone/PanauMapTools/gui/pda.blz
```

## Settlement data

CMake generates `settlements.csv` from [JC2MapViewer](https://github.com/KarboniteKream/JC2MapViewer/tree/2829f03820fef5a613d9edb61419704f4c6d75a6/JC2Save) data in `data/JC2MapViewer`. Run `python data/catalog.py build/settlements.csv` to regenerate separately. The XML files and derived catalog use the [LGPL 2.1](data/JC2MapViewer/License.txt). See [data credits](data/NOTICE.txt).

Just Cause 2 © 2010 Square Enix Ltd. Developed by Avalanche Studios. All game assets, trademarks and other third-party materials belong to their respective owners. This unofficial project is not affiliated with or endorsed by Square Enix or Avalanche Studios.
