# Panau Map Tools

Requires Steam Win32 Just Cause 2 and JC2 Asset Composition 0.7.0 or later.

1. Exit JC2. Disable older standalone and combined PDA packs. Move loose copies of `pda.blz` out of dropzone.
2. Install JC2 Asset Composition and Panau Map Tools in Vortex. Choose map settings and deploy both mods.
3. Install Black Market Weapon Icons separately if wanted.

To uninstall, disable Panau Map Tools and redeploy.

## Settings

Edit `JC2PanauMapTools.ini` beside `JustCause2.exe` with the game closed. Use 1 for on and 0 for off. Restart JC2 to apply changes.

```ini
[Map]
EdgePan=1
InvertWheel=1
ZoomSensitivity=400
CloserZoom=1
FogOfWar=1
```

- `EdgePan` pans near the screen edges.
- `InvertWheel` reverses mouse wheel zoom.
- `ZoomSensitivity` accepts 25, 50, 100, 200, 400, 800 or 1600 percent. At 100, a wheel tick uses the original 60 FPS zoom step. Drag and gamepad zoom keep their original speed and direction.
- `CloserZoom` extends the zoom range. Fog of War always enables Closer Zoom.
- `FogOfWar` fades map icons in from 50% to 85% zoom. Zoom in further to see remaining resources and destruction targets. Dots appear above 50% settlement completion and reach full brightness at 85%.
- With `FogOfWar=0`, discovered settlements show remaining targets even at 0% completion. With `CloserZoom=0`, zoom through the last 20% of the original range to reveal dots.

The map shows up to 128 nearby dots at once. Completed and undiscovered settlements have no dots. Preview builds always log. Release builds log only with `Logging=1`. Keep `JC2PanauMapTools.log` and `JC2AssetComposition.log` for troubleshooting.

## Preview Test

- Check coastlines and faction borders stay aligned while panning and zooming. Drag empty space and check that waypoints remain selectable.
- Zoom in on a settlement above 85% completion. Check the settlement icon fades out and dots appear. Collect a resource or destroy a marked target. Reopen the PDA and check that dot is gone.
- Compare a settlement below 50% with one at 100%. Both settlement icons should remain visible at maximum zoom.
- Repeat on the beacon drop map. Check the Black Market opens.
- Exit JC2. Set `CloserZoom=0`, `InvertWheel=0`, `ZoomSensitivity=1600` and `FogOfWar=0`. Restart and check the original zoom limit, faster zoom in the original wheel direction and dots at a discovered settlement with 0% completion.
