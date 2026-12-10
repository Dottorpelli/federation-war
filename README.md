# Federation War — Veteran Honors

**v0.1.7** is a cumulative mod update for **Starship Troopers: Terran Ascendancy**,
built on **Michael Malura's re-stta 0.3.1 rebuild**.

Command an expanded platoon, equip soldiers for longer battles and reward their
service through the campaign. Veteran Honors adds classic military medal art,
ten late-career decorations, the commander Fleet Commlink and Combat Harness Mk II.

## What's new in v0.1.7

- **Classic-style medals:** twenty expansion medal artworks rebuilt as detailed
  128×256 masters, with matching native textures. The original eight medal
  artworks retain their native presentation.
- **Ten new decorations** reward demanding personal-kill, experience and mission
  milestones, including **501+ kills**, 1,000 kills and 20,000–45,000 XP. The
  profile scrolls through the expanded catalogue using the original medal slots.
- **Fleet Commlink:** only the current commander, at Third Lieutenant or above,
  can equip it. It adds **two airstrikes and two Medevac recoveries**, each only
  where that support type is already allowed by the mission.
- **Combat Harness Mk II:** a **70 Upgrade Point platoon upgrade**, with **50%
  more compatible ammunition than the standard harness** and **12.5 additional
  ARM** with the original equipment data, before rank and medal bonuses. Weapon
  slots and special-weapon exclusions remain those of the harness.
- **Briefing precision:** clearer original-style labels, equipment thumbnails
  and Federation insignia, alongside the cumulative HD interface and compact HUD.

The earlier four-squad platoon, four device slots, expanded careers and ranks,
1440p mission rendering, texture and geometry improvements, crowded-battle
stability fixes, ammunition changes and mission shortcuts are included.
See the [release notes](RELEASE_NOTES.md) and [technical details](TECHNICAL_NOTES.md).

## Download and play

Download **FW-Updater.exe 3.1.1** from the
[latest stable release](https://github.com/Dottorpelli/federation-war/releases/latest).
Replace an older public updater once: versions 3.0.1 and 3.1.0 do not recognise
all of the new medal files, and the updater does not replace its own executable.

1. Select the existing game folder with **BROWSE**.
2. Use **REFRESH LIST** and choose **v0.1.7 — Veteran Honors**.
3. Use **VERIFY SELECTED**, close the game and launcher, then **INSTALL SELECTED**.

The public updater requires no GitHub account. It includes a named version
selector, local ZIP import and the Federation eagle in its header and icon.
Changed files and current campaign saves receive backups before installation.

You need your own installed game and a working
[re-stta 0.3.1 rebuild](https://github.com/maluramichael/re-stta/releases/tag/v0.3.1).
The manual update is `Federation-War-v0.1.7.zip`; it contains the exact accepted
runtime revision **3845047**. Earlier mod releases need not be installed in sequence.

Read the [installation guide](INSTALL.md) for settings, backup and rollback.
Keep a compatible earlier campaign checkpoint when returning to an older build:
older runtimes do not preserve all of the new equipment and medal save data.

## Documentation and feedback

- [Release notes](RELEASE_NOTES.md)
- [Installation and settings](INSTALL.md)
- [Technical changes, validation and known limits](TECHNICAL_NOTES.md)
- [Build instructions](BUILDING.md) and [source overview](SOURCE.md)
- [Updater version catalogue](updater/VERSION-CATALOG.md)

[Report an issue](https://github.com/Dottorpelli/federation-war/issues) with the
mod version, mission and steps needed to reproduce it. Keep `stta-re.log`,
`stta-d3d.log` and `btlog.log` immediately after a failure, before restarting.

## Credits and sharing

**re-stta is developed by Michael Malura** —
[maluramichael/re-stta](https://github.com/maluramichael/re-stta).
Federation War is an independent modification maintained by Dottorpelli.
Source code uses [Apache-2.0](LICENSE); retain the included [NOTICE](NOTICE).
Artwork provenance and sharing terms are in [ARTWORK.md](ARTWORK.md). The
updater's Go component notices are in [GO-LICENSE.txt](GO-LICENSE.txt) and
[GO-PATENTS.txt](GO-PATENTS.txt).

The original game, data and trademarks belong to their respective owners.
This project supplies neither the retail game nor its original assets.
