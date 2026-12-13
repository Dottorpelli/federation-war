# Federation War v0.1.9 — Operation Clear Sight

**G7.3 · Build #134** brings the campaign additions since Veteran Honors together with a clearer trooper profile, a fullscreen mouse fix and a lighter shadow renderer.

## Trooper profiles

- Switch between **Stats**, **Bonus** and **Skills**. The tab frames leave the lettering uncovered, and a blue underline marks the active page.
- Hover over a medal to see what the soldier earned and which bonus it grants. Move away to dismiss the tooltip.
- Review 39 medal entries, including the expanded support awards. Field Endurance remains reserved.
- Inspect individual stat contributions and skill progress alongside the original profile.

## Campaign and controls

- The cumulative update includes the Arsenal & Doctrine equipment, research and qualification changes, plus improved rank artwork.
- Fullscreen menus now use relative mouse movement to reach every corner, even when Windows confines the pointer to a smaller rectangle. Switching back with Alt+Tab discards stale clicks.
- The main menu displays **Federation War G7.3 #134** alongside the original game version.

## Rendering

- Terrain shadows avoid repeated preparation and skip clipping for patches entirely inside the camera view.
- The optional renderer can now draw the world directly at the reconstruction input resolution on native and SceneHD targets. The HUD stays at output resolution.
- The renderer handles the first HUD draw after the opening sequence and reports successful and skipped frames in the renderer log. Color and depth conversion use fewer CPU operations.
- The public game ZIP works with the native renderer. The optional x64 host is supplied as [source with build instructions](https://github.com/Dottorpelli/federation-war/blob/v0.1.9/BUILDING.md). The public updater does not install NVIDIA binaries.

## Update

Close the game and launcher. Open **FW Updater 3.1.3**, select the existing re-stta 0.3.1 installation and choose v0.1.9. For a local installation use **OPEN LOCAL ZIP** with `Federation-War-v0.1.9.zip`. Verify and install, then launch as usual.

The updater preserves campaign saves, portraits, launcher settings and existing UI, medal, visual and enemy preferences. Keep a campaign checkpoint before returning to an older version.

[Installation guide](https://github.com/Dottorpelli/federation-war/blob/v0.1.9/INSTALL.md) · [Previous release](https://github.com/Dottorpelli/federation-war/releases/tag/v0.1.7)
