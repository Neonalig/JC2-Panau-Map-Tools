# Install

Requires the Steam Win32 version of Just Cause 2. Copy the archive's `dropzone` folder into the game folder. Remove `dropzone/PanauMapTools` to uninstall.

To change map settings, edit `PanauMapTools.ini` and rebuild with Python 3.10 or later. Install the resulting PDA bundle with the game closed.

```powershell
python Build-MapTools.py "<game folder>" build/dropzone/PanauMapTools/gui/pda.blz
```

- `EdgePan` pans near the screen edge.
- `InvertWheel` reverses mouse wheel zoom.
- `CloserZoom` extends the maximum zoom.

Only one loose `pda.blz` should be installed. Pass `--source "<other mod's pda.blz>"` to apply map controls to an existing PDA bundle, such as the Black Market Weapon Icons package.

## Preview Test

- Pan at each screen edge on the PDA and beacon drop maps.
- Drag from empty space near a waypoint or drop target. Check that the cursor can still select those targets.
- Set `InvertWheel=yes`, rebuild, and check mouse-wheel zoom. Check gamepad zoom separately.
- Set `CloserZoom=yes`, rebuild, and zoom all the way in.
