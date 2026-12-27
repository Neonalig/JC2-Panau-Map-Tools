# Panau Map Tools

Requires Steam Win32 Just Cause 2 and [Asset Composition](https://github.com/Neonalig/JC2-Asset-Composition) 1.32.0 or later.

1. Exit JC2. Disable older standalone and combined PDA packs. Move loose copies of `pda.blz` out of dropzone.
2. Install Asset Composition and Panau Map Tools and deploy.
3. Install [Black Market Improvements](https://github.com/Neonalig/JC2-Black-Market-Improvements) separately if wanted.

To uninstall, disable Panau Map Tools and redeploy.

**Fast Travel** appears in discovered settlement details after you unlock extraction, during free roam with no heat.

## Settings

Open **Mods > Panau Map Tools** in the main or pause menu. Change options with Left and Right and accept the changes. Restore Defaults resets the mod's settings. Map Markers, Map Controls, Travel and Diagnostics settings apply when you resume, except Fog of War. Restart JC2 to apply Fog of War and the Map Zoom settings, Frame Rate Fix, Edge Pan and Drag Over Icons.

Previous INIs are imported when a profile has no saved settings. The game saves new settings under `AssetComposition/config/<profile>/jc2.panau-map-tools.ini`.

```ini
[Map]
EdgePan=1
DragOverIcons=1
InvertWheel=1
CursorZoom=1
ShrinkIcons=2
AllRemaining=0
SettlementTargets=3
ShowSAMs=1
FactionItems=4
FactionSignal=1
OutsideItems=4
OutsideTargets=4
BridgeLimbos=4
ObjectiveMarkers=1
RadarDots=1
MapMarkers=2
RadarMarkers=2
FastTravel=1
RooftopMarkers=1
WrongWayArrows=1
ClearOnArrival=75
GpsLookAhead=6
SnapToDots=1
PreciseHover=1
FrameRateFix=1
CloserZoom=1
FogOfWar=1
```

- `EdgePan` pans near the screen edges.
- `InvertWheel` reverses mouse wheel zoom.
- `DragOverIcons` lets you start a drag on an icon. Click and release to open the icon. Set to 0 to open on press.
- `CursorZoom` keeps the map point under the mouse while scrolling until the map reaches an edge. Set to 0 for the original center zoom. Gamepad and right-button drag zoom stay centered.
- `FrameRateFix` uses elapsed time for panning and held controls. Wheel ticks and mouse drag distances use a fixed 60 FPS reference. Turn off to restore original timing.
- `AllRemaining=1` shows all remaining completion markers at every zoom. This overrides category filters and Fog of War. Radar Dots and mission objectives keep their own settings.
- `SettlementTargets` controls targets inside settlements. Choose 0 to hide, 1 for discovered, 2 for always, 3 for Fog of War or 4 for optional targets after the completion checkmark. Always works at every zoom for each category.
- `ShowSAMs=1` adds purple dots for SAM sites. A dot clears within a second of destroying the SAM.
- `FactionItems` controls the cyan markers for black boxes, drug drops and skulls. Map Tools reads their positions and state from the game and uses the nearest settlement's live progress. Choose 0 for Never, 1 for Discovered, 2 for Always, 3 to fade with settlement targets or 4 to reveal items at 100% completion. 100% means the PDA shows the settlement's completed checkmark, even when optional targets such as SAM sites or faction items remain. The stock radar icons for these items follow the same setting.
- `OutsideItems` controls green dots for weapon, armor and vehicle parts and cash outside every settlement. It uses the `FactionItems` choices and the nearest settlement's live progress.
- `OutsideTargets` controls red and purple dots for destructibles and SAM sites outside every settlement, such as Baby Panay statues, mobile radars, gas pumps and broadcast towers. It uses the `FactionItems` choices.
- `BridgeLimbos` controls blue dots for bridges you have not flown under yet. It uses the `FactionItems` choices.
- `ObjectiveMarkers=1` adds yellow dots on the PDA and beacon map for mission objectives the radar shows. They stay visible at every zoom level.
- `FactionSignal=1` makes the stock collectible signal bars on the radar also rise near faction items that `FactionItems` shows.
- `MapMarkers` and `RadarMarkers` each accept 0 for glossy dots, 1 for icons or 2 for Adaptive. Icons identify each part type, cash, chaos objects and colonels. Map icons appear beyond the original zoom limit and reach full opacity at maximum zoom. Adaptive keeps crowded markers as dots. Radar icons also fade near the player and the rim. Both settings apply on resume.
- `RadarDots=1` adds nearby dots to the gameplay radar. Uses the same Fog of War, faction and SAM settings.
- `PreciseHover=1` prefers the icon closest to the mouse when icons overlap.
- `SnapToDots=1` snaps GPS markers to the visible dot under the pointer between map icons, with the mouse or a controller. Faint dots are skipped. A snapped marker clears when its target is collected or destroyed.
- `FastTravel=1` enables extraction from eligible settlement details.
- `RooftopMarkers=1` places GPS markers on top of static scenery and updates distant markers as scenery loads.
- `ClearOnArrival=75` removes the GPS marker once Rico comes within 75 m of it after being further away. Use 0, 30, 75 or 150.
- `WrongWayArrows=1` turns the 3D GPS arrows ahead of you red while you travel against them at 11 km/h or more. Arrows behind you stay orange and the green destination arrow stays green.
- `GpsLookAhead` shows extra 3D GPS arrows at the stock 75 m spacing up to the distance covered in that many seconds, at least 120 m and at most 750 m. Choose 0 for the stock two arrows, 4, 6 or 10.
- `ShrinkIcons` only applies past the original zoom limit. At full zoom, markers target 70% of their on-screen size at that limit. Choose 0 for None, 1 for Player or 2 for Everything, including dots and waypoints.
- `CloserZoom` lets you zoom in three times as far as the original map. Fog of War always enables Closer Zoom.
- `FogOfWar` reveals remaining targets above 50% location completion. Dots reach full brightness at 85%. Zoom in to fade the location icon and see the targets at their map positions.
- With `FogOfWar=0`, discovered settlements show remaining targets even at 0% completion. With `CloserZoom=0`, zoom through the last 20% of the original range to reveal dots.

Green collectible dots brighten faster than red destructible dots. Only locations with visible settlement targets fade. Missions and races keep their icons. Enable Diagnostic Logging in the Mods menu and resume to collect `PanauMapTools.log` and `AssetComposition.log` for troubleshooting. A `Chained to it` line names a hook another mod placed first. Both mods keep running.

## Mods Menu Checks

- Open Mods from the main menu and pause menu. Check mouse, keyboard and controller navigation.
- Turn Fog of War off. Closer Zoom should appear. Choose a setting, leave the page and discard changes.
- Reopen Panau Map Tools, change Cursor Zoom and accept it. Restart JC2 and check the PDA.
- Restore Defaults, exit the page and discard. Repeat and accept. Restart and check the defaults.
- With [Vortex Extension](https://github.com/Neonalig/JC2-Vortex-Extension), deploy another profile and check its settings are independent.

## Gameplay Checks

- Check coastlines and faction borders stay aligned while panning and zooming. Drag empty space and check that waypoints remain selectable.
- Drag from a settlement and a mission on the PDA. Release over the same icon after dragging back. Neither should open. Check a plain click still opens each icon. Repeat on the extraction map.
- Point at an off-center road junction. Scroll in and out, then drag from the junction. Check the junction stays under the cursor until you reach a map boundary.
- Enable Show SAMs and Radar Dots. Destroy a SAM site, for example at Kem Kapitan Luk Ya Sian. Check the purple dot leaves the radar within a second and is gone from the PDA.
- Zoom past the original limit. Check icons, waypoints and dots shrink and return to normal when zooming out. Repeat with `ShrinkIcons=0` for stock sizes and `ShrinkIcons=1` for the player arrow only.
- Zoom in on nearby collectibles and destructibles. Check the green collectible dots brighten faster than the red dots.
- Check Panau City Residential District before and after 100% completion with `FactionItems=4`. Cyan dots for that district should appear after completion. Collect an item, reopen the PDA and check the dot disappears.
- With `FactionItems=1`, check dots appear at discovery. With `FactionItems=3` and Fog of War on, check cyan dots stay hidden through 50% and fade in with destructibles and resources above 50%.
- Hover each icon where a race overlaps a settlement. Check the name follows the pointer and clicking opens the matching location.
- Enable Snap To Dots and place a GPS marker just beside a visible dot. Repeat with a controller, on empty ground and over a settlement icon.
- Zoom fully in on a cluster of dots near the screen edge. Click each dot in turn and check the marker lands on the dot under the pointer. Repeat while dots are still fading in and check faint dots are not picked.
- Snap a GPS marker to a pickup, a destructible and a faction item. Collect or destroy each and check the marker clears within a second.
- Place a GPS marker over a nearby roof and compare its height with a marker on open ground. Repeat with a distant roof and travel to it.
- Open settlement details before and after unlocking extraction. With the button available, check that it starts stock Black Market extraction to the selected settlement. Check that heat, an active mission and a race details panel hide the button.
- Set `FactionItems=0` to hide cyan dots and the stock radar icons for faction items. Set `FactionItems=2` to check cyan dots near undiscovered settlements.
- With `FactionItems=4`, drive near a faction item in an unfinished settlement. Check the stock radar icon stays hidden until the settlement reaches 100%.
- With `FactionItems=4` and Kem Kapitan Luk Ya Sian completed on the PDA, drive to the skulls 200 m from the base. Check cyan dots and the stock radar icons show and the signal bars rise, even with a SAM site left. With Diagnostic Logging on, send the "Faction item at" and "Settlement" lines. They show each settlement's required count and checkmark.
- With `OutsideTargets=2`, find a Baby Panay statue or mobile radar outside a settlement. Check a red dot marks it on the PDA and radar. Destroy it and check the dot clears within a second. Repeat with `OutsideTargets=4` and check the dot appears only once the nearest settlement reaches 100%.
- With `BridgeLimbos=2`, check blue dots mark bridges. Fly under one, reopen the PDA and send the "Bridge Limbos remain" log count before and after.
- With `FactionItems=2`, approach a faction item away from other collectibles. Check the radar signal bars appear and rise as you get closer. Turn Faction Item Signal off in the pause menu, resume and check the bars disappear.
- Start a mission with an objective on the radar. Open the PDA and check a yellow dot marks it at full zoom out and when zoomed in. Complete the objective and check the dot moves or clears within a second. Turn Objective Markers off, resume and check the dot is gone.
- With Diagnostic Logging on, open the PDA during a mission and send the "Radar-only map icons" lines from `PanauMapTools.log`, especially if an objective has no dot or a dot is not an objective.
- With `OutsideItems=1`, find a pickup outside a settlement near a discovered settlement. Check a green dot appears there and the settlement icon does not fade because of it. Collect it, reopen the PDA and check the dot is gone. With `OutsideItems=4`, check the dot appears only once the nearest settlement reaches 100%.
- Change Faction Items in the pause menu and resume. Check the PDA dots and stock radar icons follow the new setting without a restart.
- Turn Radar Dots off in the pause menu and resume. Check the dots leave the minimap within a second. Turn it back on and check they return.
- Turn Show SAM Sites off in the pause menu and resume. Open the PDA and check the purple dots are gone. Turn it back on and check they return.
- Turn Snap to Dots, Precise Hover, Fast Travel and Rooftop Markers off in the pause menu and resume. Check GPS markers no longer snap or sit on roofs, overlapping icons use stock selection and the Fast Travel button is hidden. Turn them back on and check each again.
- Turn Diagnostic Logging on in the pause menu and resume. Check `PanauMapTools.log` gains an "Applied saved settings" line and new entries. Turn it off and check the log stops growing.
- Raise your heat. Check radar dots hide during the heat animation and return afterwards.
- Enable Radar Dots. Compare a nearby target with the PDA. Rotate the camera and drive past the target. Check that dots stay aligned, disappear at the rim and hide when you pause. Check again after a resolution change. Collect the item and check the dot clears within a second.
- Zoom in on a settlement above 85% completion. Check the settlement icon fades out and dots appear. Collect a resource or destroy a marked target. Reopen the PDA and check that dot is gone.
- Compare wheel ticks and hold edge pan for one second at 60 FPS and high FPS. Check an industrial site near a race. Only the site should fade.
- Compare a settlement below 50% with one at 100%. Both settlement icons should remain visible at maximum zoom.
- Repeat on the beacon drop map. Check the Black Market opens.
- Place a GPS marker 2 km away along a road. Drive toward it at 50 km/h and check two or three arrows show ahead. Speed up past 150 km/h and check more arrows appear further ahead, 75 m apart, and fade in before you reach them. Slow down and check the far arrows fade out.
- Drive past a turn on the GPS route, then turn around and drive back. Check the arrows ahead turn clearly red, glow included, within a second of heading against them. Check the arrows behind you stay orange and each red arrow turns orange once you pass it. Turn back or stop and check every arrow is orange again. Check the green destination arrow stays green. If an arrow has the wrong colour, send the "GPS travel" and "GPS arrow at" log lines.
- Drive to within 300 m of the marker and check no extra arrows stack past the green destination arrow. Circle the marker and check the arrows do not flicker. With Diagnostic Logging on, send any "GPS route order" lines after the first.
- With Diagnostic Logging on, send the "GPS arrows:" and "GPS arrow chain" lines from `PanauMapTools.log` if arrows are missing, flicker or appear behind you.
- Set GPS Look-Ahead to Stock and Wrong Way Arrows off in the pause menu and resume. Check only the stock two orange arrows show and they never turn red. Remove the GPS marker and check every arrow fades out.
- Exit JC2. Set `CursorZoom=0`, `CloserZoom=0`, `InvertWheel=0`, `FrameRateFix=0` and `FogOfWar=0`. Restart and check centered zoom, the original zoom limit, timing and direction, and dots at a discovered settlement with 0% completion.

Clear GPS on Arrival: with logging on, place a GPS marker on a settlement 1 km away and travel there. Check the marker and route disappear within 75 m and the log shows "Cleared the GPS marker ... on arrival". Place a marker next to Rico and check it stays until you leave and come back. Set Off and check the marker stays.
