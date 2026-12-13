# Install Federation War

Use **FW Updater 3.4.0** for G8.16. Replace version 3.3.0 or earlier once. Future compatible releases use the same executable.
For v0.1.14, choose **VERIFY SELECTED** online first. To use a downloaded
ZIP, keep the same updater session open and choose **OPEN LOCAL ZIP**.
For offline setup, follow [Manual installation](#manual-installation).
Start the mission from the briefing to apply the new nest limits.
The game package includes the x64 D3D11 renderer and NVIDIA DLSS / NGX components for compatible NVIDIA systems. Review the [NVIDIA RTX SDKs license](https://github.com/NVIDIA/DLSS/blob/9981c6350dc58c0ce21f024fd65e31e851c31689/LICENSE.txt) before installing. The enclosed NVIDIA components are subject to those terms and may only be used with this application. See `FederationWar/Renderer/NOTICE.txt` for credits.

The renderer starts with the game on x64 Windows. At 2560×1440 the default
is DLAA on a supported RTX GPU. Look in `FederationWar/renderer.log` after
starting a mission for `G8 D3D11 world | DLAA 2560x1440 -> 2560x1440`.
A sustained performance limit or an unsupported mode can switch to DLSS
Quality or the original rendering path. Releases before v0.1.11 did not install
the matching host. To go back to those versions, use **ROLLBACK** first.

The updater preserves existing `FederationWar/visuals.ini` settings.
Under [Renderer], DLAA=2 selects automatic mode, DLAA=1 requests full
resolution at any size and DLAA=0 requests Quality. DLSS=0 disables the
host. WorldD3D11=0 keeps the older rendering path. Restart after changes.

## Campaigns and upgrades

Install [re-stta 0.3.2](https://github.com/maluramichael/re-stta/releases/tag/v0.3.2) first. Running its installer after Federation War replaces both mod DLLs. Reapply the complete mod update if this happens. Close the game, launcher and renderer before updating.

Keep a copy of your campaign before upgrading or rolling back. Older builds can lose personal mission history and the Sky Marshal tally when saving. The first save over an older career keeps a backup for each missing record. Previous saves may lack exact mission and kill histories.

## Requirements

- Your own installed copy of **Starship Troopers: Terran Ascendancy**.
- A working **re-stta 0.3.2 rebuild** installation. Its upstream target is the
  English game with the Nvidia patch. Use the upstream installer appropriate to
  your game installation before installing this mod.
- The game and launcher closed while their files are updated.

The mod supplies Windows x86 DLLs. The public updater is intended for current
Windows installations; support for older Windows versions has not been
established by this release. The mod does not supply the retail executable,
`D3D_orig.dll`, `stta-d3d-image.bin`, a launcher or the game's data archives.

## Recommended: public updater

1. Download `FW-Updater.exe` 3.4.0 from the
   [latest stable release](https://github.com/Dottorpelli/federation-war/releases/latest),
   replacing your older public updater executable.
2. Use **BROWSE** to select your existing re-stta game installation.
3. The list refreshes on startup. Choose **v0.1.14 — Operation Swarm Control**. Its runtime
   revision is **d295b9d**.
4. Use **VERIFY SELECTED** to download and validate that exact package.
5. Close the game and launcher, review the changes and use **INSTALL SELECTED**.
   The updater backs up changed files and snapshots current campaign saves.
6. Choose **START RE-STTA**, select your resolution and UI scale, then press
   **Play**. Look for **Federation War G8.16 #164** in the main menu.

On a standard installation this opens the installed re-stta settings window.
If the button still reads **LAUNCH STTA**, replace the old updater and check
the shortcut you opened. Manual installations without the settings window
retain the direct launch path. The activity log names the executable used.

## Display settings

With a valid saved launcher profile, re-stta controls the game resolution.
Changing the original in-game resolution no longer overrides that choice.
Full screen uses a borderless window at the Windows desktop resolution.
For 4K, set the desktop and launcher to 3840×2160. The menu keeps its 4:3
layout within 2880×2160 and widescreen missions can use the full display.
Window mode keeps its usual resize behavior. To restore legacy mode switching,
set `StableDisplay=0` under `[HUD]` in `FederationWar/ui.ini` and restart.
The legacy path also applies with `Detail=0` or an invalid launcher profile.
The display entries in `FederationWar/renderer.log` distinguish logical size,
raster, monitor and visible image dimensions.

Refreshing the list, choosing a version and verifying a package do not install
files. Changing the folder or selected version clears the prepared install.
The public updater requires no GitHub login or private repository access.

## Settings and files

| Path | Update policy |
| --- | --- |
| `stta-re.dll`, `D3D.dll` | Replace together, after backup. |
| `FederationWar/ranks.ini` | Replace after backup to deliver the release's career balance. |
| `FederationWar/progression.ini` | Replace after backup to deliver the release's mission-XP setting. |
| `FederationWar/medals.ini` | Keep an existing file; install the default if absent. |
| `FederationWar/ui.ini` | Keep an existing file; install the default if absent. |
| `FederationWar/enemies.ini` | Keep an existing file; install the default if absent. |
| `FederationWar/visuals.ini` | Keep an existing file; install the default if absent. |
| Rank, medal and module artwork and release documentation | Replace with the matching release files. |

Campaign saves, `sessione`, `portraits`, `launcher.ini`, original executables,
original renderer files and existing unrelated game assets are outside the
update payload. The updater does not execute programs or scripts from the game
package.

Useful settings, applied after restarting the game:

- `FederationWar/ui.ini`: `[HUD] ScalePercent=100`, `150`, `200` or `0` for
  automatic sizing. The compact default is `100`; small windows retain sufficient
  logical UI space. `Compact=1` also treats an earlier shipped value of `150` as
  `100`. Set `Compact=0` to keep that literal 150% size.
- In the same `[HUD]` section, `SceneHD=1` enables the higher-resolution mission
  target and `FrontendHD=1` enables the HD briefing/profile target. Set either
  key to `0` to use its earlier native target. `Detail=0` restores original HUD
  sampling; `DetailQuality=0` retains the previous bitmap filter. Supported
  windowed/borderless and native letterboxed paths use the available display
  area; unsupported modes or resource limits retain the native fallback.
- `FederationWar/visuals.ini`: `[Visuals] Enabled=0` selects the Classic visual
  presentation for world textures and geometry. `QualityPreset=1` promotes the
  earlier shipped texture/geometry defaults without rewriting the file. Set
  `QualityPreset=0` to use literal individual values: `[Textures] Scale=2` and
  `[Geometry] CurvedSurfacePasses=1`, `LODDistancePercent=100`,
  `TerrainDetailPercent=150` reproduce the earlier quality choices.
- `FederationWar/enemies.ini`: `[Enemies] HivePressure=0` restores native/current
  nest parameters on the next fresh mission load. Re-enter the mission from its
  briefing when comparing this setting. Set both HivePressure and ProgressivePressure to 1 for the new campaign scaling.

## Manual installation

1. Download `Federation-War-v0.1.14.zip` and `SHA256SUMS.txt` from the same release
   page. Compare the package's SHA-256 with its entry in that checksum file.
   Windows PowerShell can calculate it with:

   ```powershell
   Get-FileHash .\Federation-War-v0.1.14.zip -Algorithm SHA256
   ```

2. Back up the existing `stta-re.dll`, `D3D.dll`, `FederationWar` folder and
   campaign saves before copying anything.
3. Extract the package into a temporary directory. Copy both DLLs and the
   release's artwork/documentation to the game directory.
4. Apply the INI policy in the table above: keep existing `medals.ini`, `ui.ini`,
   `enemies.ini` and `visuals.ini`; replace `ranks.ini` and `progression.ini`
   only after retaining their backups. File Explorer's blanket overwrite option
   does not implement these preservation rules for you.
5. Launch through the existing re-stta launcher.

Keep both DLLs and the entire FederationWar/Renderer folder together. The ZIP is a cumulative update,
so earlier Federation War releases do not need to be installed in sequence.

## Saves and rollback

The runtime creates a `.pre-platoon28.bak` checkpoint before overwriting an old
platoon save, and a `.pre-equipment4.bak` checkpoint before overwriting an older
equipment save. These are compatibility checkpoints made by the game runtime;
they are separate from the updater's file backup.

For a rollback, close the game and restore a matched pair of earlier DLLs and
their corresponding mod files. Use **ROLLBACK** for files replaced by a completed
update, or **RECOVER** if an installation was interrupted. **OPEN BACKUPS** opens
the backup location. To return to an earlier save format, also restore the matching
earlier campaign save/checkpoint. Keep a separate copy of the current expanded
save before doing so.

### Returning to earlier equipment or medal versions

Fleet Commlink adds `[FWCommV1]` campaign metadata; Harness Mk II uses the native upgrade flag. The runtime
keeps a `.pre-comm-v1.bak` checkpoint before the first migration. Returning to a
pre-COMM build requires a suitable earlier checkpoint to retain compatible state.

Veteran Honors records twenty expansion medal flags and writes a legacy
projection for the first ten. Saving in an older runtime can discard the ten
new awards. Cumulative achievements can be awarded again at a later successful
surviving debrief; Stormbreaker requires another qualifying 50-kill victory.
The updater warns about these transitions and keeps campaign snapshots, but
does not translate campaign formats. Retain the matching earlier checkpoint.

Existing `medals.ini` files are preserved. Missing new medal sections use the
runtime's defaults, so obtaining the new awards does not require replacing
personal settings. Existing eligible veterans receive cumulative awards after
their next surviving successful mission debrief, not merely by opening a profile.

## First launch and troubleshooting

In preparation, assign and replace an item in each of the four device slots.
Check that the normal and gold frames cover the entire row, the four squad
labels read 1–4, and the map/Xenograph remains clear of the deployment header.
Select a soldier other than the lieutenant and confirm that normal briefing
refreshes retain that selection. Enter a fresh mission and verify that squad
labels remain beside their rows and the carried ammunition matches the new
allowance. For a common weapon with a native five-magazine allowance, the new
allowance is seven; a native ten-magazine allowance becomes thirteen.

The ammunition increase is part of the runtime and needs no new INI setting.
It changes the allowance, not rounds per magazine, damage or firing speed.
Loading an existing save preserves its current ammunition; normal deployment
and resupply use the new allowance. Native armor and harness benefits remain,
and the game keeps its existing distinction between loaded and reserve clips.

If the updater rejects a folder, select the actual existing re-stta installation
and check that the upstream game starts before retrying. Do not copy original
renderer files from another installation to bypass this check.

If a later package reports a file outside the supported stable payload, download
the latest `FW-Updater.exe` from that release and retry. The updater's explicit
file policy must be updated before a release can add new installation paths or
change configuration preservation rules.

After a game crash, save `stta-re.log`, `stta-d3d.log` and `btlog.log` before
restarting. Include the mod version, mission, enemy/HUD/visual settings and steps
to reproduce the issue in a report.
