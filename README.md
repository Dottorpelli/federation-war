# Federation War v0.1.13 — Operation Hive Surge

Federation War expands the **Starship Troopers: Terran Ascendancy** campaign on [re-stta 0.3.2](https://github.com/maluramichael/re-stta/releases/tag/v0.3.2).
Lead up to four squads and follow each trooper from their first deployment to command.
Specialist roles, equipment research and individual awards carry across missions.
You need your own game data and a working Windows installation of re-stta.

## Changes since v0.1.12

- **Warriors** retry the target search when nearby allies crowd out other contacts. They can pursue an eligible trooper even when every available trooper already has six attackers. Scripted orders keep their existing behavior.
- **Movement and animation** now have more space for animation events in large swarms. During a normal march, an unconfirmed contact no longer starts the engagement pose. Re-enter the mission from the briefing after updating.
- **Animation stability** fixes a crash when the game reads an invalid animation track, as reported after a hit on a Plasma Bug in Operation Hell Razor.
- **Duplicate equipment** now has two independently selectable icons when the same model occupies two separate slots. Resupply restores both copies to full capacity. A paired mount still counts as a single item.
- **Physical nests** detect the platoon farther away and call reinforcements more quickly. Across the campaign the minimum detection radius scales from 360 to 450 units for fixed nests and from 240 to 300 for mobile nests. The combat interval falls from 625 to 325 ms and the alert target grows from 36 to 112 insects per nest. The campaign allowance still tops out at 1,000. Scripted spawn points retain their previous behavior.
- **FW Updater 3.4.0** refreshes the public list on startup. It checks each new compatible release against the metadata in its source tag. You choose when to download and install a version.

## Install build 162

1. Close the game, launcher and renderer. Start with a working **re-stta 0.3.2** installation. Running the upstream installer afterwards replaces the mod DLLs.
2. If you have 3.3.0 or earlier, replace it once with [FW Updater 3.4.0](https://github.com/Dottorpelli/federation-war/releases/latest/download/FW-Updater.exe). You can keep this executable for future releases using the same package and save format.
3. Select the game folder and **v0.1.13 — Operation Hive Surge**. Choose **VERIFY SELECTED**, then **INSTALL SELECTED**. The updater backs up changed files and campaign saves.
4. Choose **START RE-STTA**, then **Play**. Look for **Federation War G8.14 #162** in the main menu.

For offline installation use **OPEN LOCAL ZIP** with the [complete game ZIP](https://github.com/Dottorpelli/federation-war/releases/download/v0.1.13/Federation-War-v0.1.13.zip). Keep a separate campaign checkpoint before downgrading. Older builds can discard ribbon history and Sky Marshal progress when saving.

The game package includes the x64 D3D11 renderer and NVIDIA DLSS / NGX components for compatible NVIDIA systems. Review the [NVIDIA RTX SDKs license](https://github.com/NVIDIA/DLSS/blob/9981c6350dc58c0ce21f024fd65e31e851c31689/LICENSE.txt) before installing. The enclosed NVIDIA components are subject to those terms and may only be used with this application. See `FederationWar/Renderer/NOTICE.txt` for credits.

## Documentation

- [Release notes](RELEASE_NOTES.md) cover player-visible changes.
- [Build instructions](BUILDING.md) cover both the core and renderer.
- [Source inventory](SOURCE.md) and [technical details](TECHNICAL_NOTES.md) identify these files.
- [Maintainer guide](MAINTAINING.md) describes the draft and Windows validation process.

This independent mod includes work by Michael Malura. See [NOTICE](NOTICE),
[LICENSE](LICENSE), [artwork terms](ARTWORK.md) and the separate Go notices.
Original game assets, saves, NVIDIA SDK files and trademarks remain with their owners.
