# Federation War v0.1.11 — Operation Clear Horizon

Federation War expands the **Starship Troopers: Terran Ascendancy** campaign on
[re-stta 0.3.1](https://github.com/maluramichael/re-stta/releases/tag/v0.3.1).
Lead up to four squads, develop your troopers across missions and unlock
specialist roles, equipment and awards. You need the original game data and
a working re-stta 0.3.1 installation on Windows.

## What changed

- **New renderer enabled by default.** Mission geometry now runs through Direct3D 11 on compatible RTX systems. At 2560×1440, DLAA uses the full pixel grid. At 4K the default is DLSS Quality. Menus and HUD remain separate. The game can fall back to its original rendering path.
- **Sharper terrain and uniforms.** Opaque surfaces can use up to 16× anisotropic filtering. The detail filter adapts to motion and depth changes to protect silhouettes.
- **Engineer update.** A standard use of Lay Mines now places ten mines. The base cooldown is 2.5 seconds and placement reach and spread increase by 50%. Existing campaign progress carries over.
- **FW Updater 3.2.0** installs and backs up the paired renderer and game files in the same transaction.

The game package includes the x64 D3D11 renderer and NVIDIA DLSS / NGX components for compatible NVIDIA systems. Review the [NVIDIA RTX SDKs license](https://github.com/NVIDIA/DLSS/blob/9981c6350dc58c0ce21f024fd65e31e851c31689/LICENSE.txt) before installing. The enclosed NVIDIA components are subject to those terms and may only be used with this application. See `FederationWar/Renderer/NOTICE.txt` for credits.

### How to install

Close the game, launcher and renderer. Replace the old updater with
[FW Updater 3.2.0](https://github.com/Dottorpelli/federation-war/releases/download/v0.1.11/FW-Updater.exe).
Older updaters cannot install the new renderer files.

1. Browse to your existing re-stta 0.3.1 folder.
2. Choose **REFRESH LIST → v0.1.11 → VERIFY SELECTED → INSTALL SELECTED**.
3. Choose **START RE-STTA**, set your display preferences, and press **Play**.
   The main menu shows **Federation War G8.2 #141**.

For offline use, open the [complete game ZIP](https://github.com/Dottorpelli/federation-war/releases/download/v0.1.11/Federation-War-v0.1.11.zip) with **OPEN LOCAL ZIP**.
Keep the archive intact. Your existing graphics switches, saves, portraits and launcher settings are preserved.

## Documentation

- [Release notes](RELEASE_NOTES.md) cover player-visible changes.
- [Build instructions](BUILDING.md) cover both the core and renderer.
- [Source inventory](SOURCE.md) and [technical details](TECHNICAL_NOTES.md) identify these files.
- [Maintainer guide](MAINTAINING.md) describes the draft and Windows validation process.

This independent mod includes work by Michael Malura. See [NOTICE](NOTICE),
[LICENSE](LICENSE), [artwork terms](ARTWORK.md) and the separate Go notices.
Original game assets, saves, NVIDIA SDK files and trademarks remain with their owners.
