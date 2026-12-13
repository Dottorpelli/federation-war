# Federation War v0.1.12 — Operation Service Record

Federation War expands the **Starship Troopers: Terran Ascendancy** campaign on [re-stta 0.3.2](https://github.com/maluramichael/re-stta/releases/tag/v0.3.2).
Lead up to four squads and follow each trooper from their first deployment to command.
Specialist roles, equipment research and individual awards carry across missions.
You need your own game data and a working Windows installation of re-stta.

## What's new since Clear Horizon

- **Trooper profiles** show four service ribbons at a time, with arrows and hover text for missions, campaigns and qualifications. Reopening a decorated trooper’s profile now reconnects the controls and handles delayed tooltips. The Leader view explains squad bonuses.
- **Sky Marshal Commendation** honors the original lieutenant once the campaign reaches both 20 victories and 10,000 platoon bug kills. Existing careers start from the records still available in the save.
- **Larger swarms** grow from a 160-bug allowance to 1,000 across the campaign. Autonomous combat bugs search up to 1.8× their usual radius and pursue up to 2×. Scripted encounters retain their orders.
- **Field orders and logistics** let ordinary moves pause for targets and resume. Command credit counts squads with three survivors including the leader. Supply drops reach twice as far and refill partially used magazines. Eligible ranged equipment gains 25% reach, or 30% for the Chaincannon.
- **Display and graphics** use the updated ultrawide launcher settings and refine surfaces and shadow detail. With the D3D11 renderer active, press **Ctrl+F11** during a mission to save a HUD-free PNG in `FederationWar/Screenshots`.

## Install build 158

1. Close the game, launcher and renderer. Install or update re-stta to **0.3.2 first**. Running its installer afterwards replaces the mod DLLs.
2. Download [FW Updater 3.3.0](https://github.com/Dottorpelli/federation-war/releases/download/v0.1.12/FW-Updater.exe) and select the game folder. Choose **REFRESH LIST → v0.1.12 → VERIFY SELECTED → INSTALL SELECTED**.
3. Choose **START RE-STTA**, then **Play**. The main menu should show **Federation War G8.10 #158**.

For offline installation use **OPEN LOCAL ZIP** with the [complete game ZIP](https://github.com/Dottorpelli/federation-war/releases/download/v0.1.12/Federation-War-v0.1.12.zip). Keep a separate campaign checkpoint before downgrading. Older builds can discard ribbon history and Sky Marshal progress when saving.

The game package includes the x64 D3D11 renderer and NVIDIA DLSS / NGX components for compatible NVIDIA systems. Review the [NVIDIA RTX SDKs license](https://github.com/NVIDIA/DLSS/blob/9981c6350dc58c0ce21f024fd65e31e851c31689/LICENSE.txt) before installing. The enclosed NVIDIA components are subject to those terms and may only be used with this application. See `FederationWar/Renderer/NOTICE.txt` for credits.

## Documentation

- [Release notes](RELEASE_NOTES.md) cover player-visible changes.
- [Build instructions](BUILDING.md) cover both the core and renderer.
- [Source inventory](SOURCE.md) and [technical details](TECHNICAL_NOTES.md) identify these files.
- [Maintainer guide](MAINTAINING.md) describes the draft and Windows validation process.

This independent mod includes work by Michael Malura. See [NOTICE](NOTICE),
[LICENSE](LICENSE), [artwork terms](ARTWORK.md) and the separate Go notices.
Original game assets, saves, NVIDIA SDK files and trademarks remain with their owners.
