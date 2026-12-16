# Install

Requires Steam Win32 Just Cause 2 and JC2 Asset Composition 0.5.0 or later.

1. Exit JC2. Disable older standalone and combined PDA packs. Move loose copies of `pda.blz` out of dropzone.
2. Install JC2 Asset Composition and Panau Map Tools in Vortex. Deploy both mods.
3. Install Black Market Weapon Icons separately if wanted.

To uninstall, disable Panau Map Tools and redeploy. Check `JC2AssetComposition.log` for PDA conflicts.

## Preview Test

- Open the PDA. Check coastlines and faction borders stay aligned while panning and zooming.
- Zoom from the overview to maximum. Icons should stay hidden through 50% zoom and fade to full strength by 85%.
- Pan at all four edges, then drag empty space. Check that waypoints remain selectable.
- Repeat on the beacon drop map. Check the Black Market opens.
- Repeat with Black Market Weapon Icons enabled.

## Build

Edit `PanauMapTools.ini` and rebuild from this folder with Python 3.10 or later and PowerShell 7.4 or later.

```powershell
& "../Vortex Extension/build-fomods.ps1" -Project "Panau Map Tools" -Configuration Release -GamePath "<game folder>"
```

- `EdgePan` pans near the screen edge.
- `InvertWheel` reverses mouse wheel zoom.
- `CloserZoom` extends the maximum zoom.

For a standalone test, build a loose bundle and disable other PDA mods. Delete the loose bundle after testing.

```powershell
python Build-MapTools.py "<game folder>" build/dropzone/PanauMapTools/gui/pda.blz
```

Pass `--source "<other mod's pda.blz>"` to test against an existing bundle.
