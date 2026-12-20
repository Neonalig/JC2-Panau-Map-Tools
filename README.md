# Panau Map Tools

![Panau Map Tools](artwork/cover.png)

Pan at the screen edges and drag empty space on the PDA and beacon drop maps. Scroll to zoom toward the cursor and find remaining settlement resources, destruction targets, faction items, pickups and targets outside settlements, Bridge Limbos and mission objectives. Configure the mod in JC2's Mods menu.

[Install and test](INSTALL.md)

| Dot | Meaning |
| --- | --- |
| Red | Destruction target |
| Green | Resource or pickup |
| Purple | SAM site |
| Cyan | Faction item |
| Yellow | Mission objective |
| Pink | Bridge Limbo, a bridge not yet flown under |

Enable Radar Dots to show nearby targets on the minimap. Requires JC2 Asset Composition 0.11.0 or later.

3D GPS arrows ahead of you turn red when you travel against them and show further ahead at speed.

## Build

Use Python 3.10 or later, PowerShell 7.4 or later, CMake and Visual Studio with Win32 C++ support. Keep Asset Composition and Vortex Extension beside this project.

```powershell
& "../Vortex Extension/build-fomods.ps1" -Project "Panau Map Tools" -Configuration Release -GamePath "<game folder>"
```

For a loose PDA bundle, edit `PanauMapTools.ini` or pass `--ini "<settings file>"`. Use `--source "<existing pda.blz>"` to compose with a modified PDA. Completion dots also require the ASI and catalog.

```powershell
python Build-MapTools.py "<game folder>" build/dropzone/PanauMapTools/gui/pda.blz
```

## Settlement data

CMake generates `settlements.csv` from [JC2MapViewer](https://github.com/KarboniteKream/JC2MapViewer/tree/2829f03820fef5a613d9edb61419704f4c6d75a6/JC2Save) data in `data/JC2MapViewer`. Run `python data/catalog.py build/settlements.csv` to regenerate separately. The XML files and derived catalog use the [LGPL 2.1](data/JC2MapViewer/License.txt). See [data credits](data/NOTICE.txt).

Just Cause 2 © 2010 Square Enix Ltd. Developed by Avalanche Studios. All game assets, trademarks and other third-party materials belong to their respective owners. This unofficial project is not affiliated with or endorsed by Square Enix or Avalanche Studios.
