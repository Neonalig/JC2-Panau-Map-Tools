# Install

Requires Steam Win32 Just Cause 2 and JC2 Asset Composition 0.6.0 or later.

1. Exit JC2. Disable older standalone and combined PDA packs. Move loose copies of `pda.blz` out of dropzone.
2. Install JC2 Asset Composition and Panau Map Tools in Vortex. Choose map settings and deploy both mods.
3. Install Black Market Weapon Icons separately if wanted.

To uninstall, disable Panau Map Tools and redeploy.

## Settings

Edit `JC2PanauMapTools.ini` beside `JustCause2.exe` with the game closed. Use 1 for on and 0 for off. Restart JC2 to apply changes.

```ini
[Map]
EdgePan=1
InvertWheel=0
CloserZoom=1
FogOfWar=1
Logging=1
```

- `EdgePan` pans near the screen edges.
- `InvertWheel` reverses map wheel zoom. Drag zoom and gamepad zoom keep their direction.
- `CloserZoom` allows about 1.76 times the stock maximum magnification.
- `FogOfWar` fades icons in from 50% to 85% zoom. Turn this off to see discovered settlements at any zoom, including settlements at 0% completion.
- `Logging` records diagnostics in `JC2AssetComposition.log`.

## Preview Test

- Open the PDA. Check coastlines and faction borders stay aligned while panning and zooming.
- Pan at all four edges, then drag empty space. Check that waypoints remain selectable.
- Zoom in on a discovered settlement at 0% completion. Check the icon fade and maximum zoom.
- Repeat on the beacon drop map. Check the Black Market opens.
- Exit JC2. Set `CloserZoom=0`, `InvertWheel=1` and `FogOfWar=0`. Restart and repeat. Check for stock maximum zoom, reversed wheel direction and a visible settlement icon at minimum zoom.

## Build

From this folder, use Python 3.10 or later and PowerShell 7.4 or later.

```powershell
& "../Vortex Extension/build-fomods.ps1" -Project "Panau Map Tools" -Configuration Release -GamePath "<game folder>"
```

For a standalone test, disable other PDA mods and build a loose bundle. Edit `PanauMapTools.ini` before building or pass `--ini "<settings file>"`. Delete the loose bundle after testing.

```powershell
python Build-MapTools.py "<game folder>" build/dropzone/PanauMapTools/gui/pda.blz
```

Pass `--source "<other mod's pda.blz>"` to test against an existing bundle.
