# Federation War v0.1.14 — Operation Swarm Control

Federation War expands the **Starship Troopers: Terran Ascendancy** campaign on [re-stta 0.3.2](https://github.com/maluramichael/re-stta/releases/tag/v0.3.2).
Lead up to four squads and follow each trooper from their first deployment to command.
Specialist roles, equipment research and individual awards carry across missions.
You need your own game data and a working Windows installation of re-stta.

## Field Guide

[**Federation War Field Dossier (English PDF)**](docs/Federation_War_Field_Dossier_EN_v0.1.14.pdf) · v0.1.14, build #164

See what changed from the original *Terran Ascendancy*, with a guide to campaign and combat systems and an illustrated catalogue of medals, service ribbons, qualifications, and rank bonuses.

## Changes since v0.1.13

- **Operation Hell Razor** has smaller waves. Alerted nests now aim for 64 insects each, down from 76. The reinforcement limit for this mission drops from 602 to 480. Nearby nests send their first reinforcements in smaller groups.
- **Campaign swarms** still detect the platoon at the same range and respond just as quickly. The maximum number of enemies allowed by automatic reinforcement drops from 1,000 to 800. Scripted encounters can exceed that limit.
- **Large battles** reuse shadow buffers and skip redundant population checks at full nests. The renderer has more room for groups of models to prevent drawing failures in crowded scenes.

## Install build 164

1. Close the game, launcher and renderer. Start with a working **re-stta 0.3.2** installation. Running the upstream installer afterwards replaces the mod DLLs.
2. Keep **FW Updater 3.4.0** if you already have it. For a first installation or an older updater, [download FW Updater 3.4.0](https://github.com/Dottorpelli/federation-war/releases/latest/download/FW-Updater.exe).
3. Open the updater online and choose **v0.1.14 — Operation Swarm Control**. If the list is stale, click **REFRESH LIST**. Choose **VERIFY SELECTED**, then **INSTALL SELECTED**. The updater backs up changed files and campaign saves.
4. Choose **START RE-STTA**, then **Play**. Look for **Federation War G8.16 #164** in the main menu. Start the mission from the briefing to apply the new nest limits.

The [complete game ZIP](https://github.com/Dottorpelli/federation-war/releases/download/v0.1.14/Federation-War-v0.1.14.zip) is also available for [manual installation](https://github.com/Dottorpelli/federation-war/blob/v0.1.14/INSTALL.md#manual-installation). Keep a separate campaign checkpoint before downgrading. Older builds can discard ribbon history and Sky Marshal progress when saving.

The game package includes the x64 D3D11 renderer and NVIDIA DLSS / NGX components for compatible NVIDIA systems. Review the [NVIDIA RTX SDKs license](https://github.com/NVIDIA/DLSS/blob/9981c6350dc58c0ce21f024fd65e31e851c31689/LICENSE.txt) before installing. The enclosed NVIDIA components are subject to those terms and may only be used with this application. See `FederationWar/Renderer/NOTICE.txt` for credits.

## Documentation

- [Release notes](RELEASE_NOTES.md) cover player-visible changes.
- [Build instructions](BUILDING.md) cover both the core and renderer.
- [Source inventory](SOURCE.md) and [technical details](TECHNICAL_NOTES.md) identify these files.
- [Maintainer guide](MAINTAINING.md) describes the draft and Windows validation process.

This independent mod includes work by Michael Malura. See [NOTICE](NOTICE),
[LICENSE](LICENSE), [artwork terms](ARTWORK.md) and the separate Go notices.
Original game assets, saves, NVIDIA SDK files and trademarks remain with their owners.
