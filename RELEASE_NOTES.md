# Federation War v0.1.7 — Veteran Honors

## Decorations that grow with your veterans

Twenty expansion medals now use detailed, classic military artwork, closer to
the original game's style. Ten new decorations reward demanding kill, experience
and service milestones, including the Arachnid Reaper at **501 personal kills**,
the Extermination Cross at 1,000 kills and the Living Legend at 45,000 XP.
The original profile medal slots now scroll through the expanded catalogue.

Awards grant substantial bonuses to existing soldier attributes. The complete
requirements and effects are included in `README-CAREER.md` inside the game ZIP.
The catalogue contains the eight original medals and twenty expansion entries;
Field Endurance remains reserved, so 27 entries are currently obtainable.
Eligible existing veterans receive cumulative awards after their next surviving
successful mission debrief.

## Commander equipment

**Fleet Commlink** is reserved for the current strike-team commander at Third
Lieutenant or higher. It provides **+2 airstrikes and +2 Medevac recoveries**.
Each bonus requires the mission to allow that support type originally; mission
support locks and final extraction retain their existing rules.

**Combat Harness Mk II** is purchased for **70 Upgrade Points once per platoon**.
It carries **50% more compatible ammunition than the standard harness** and adds
half the lightest suit's armour increment: **12.5 ARM with the original data**,
before rank and medal bonuses. It keeps the harness weapon slots and exclusions.

## Briefing, display and cumulative fixes

Original-style briefing labels, equipment thumbnails and the Federation insignia
receive the precision pass developed after v0.1.6. HD ranks and interface art,
full-resolution mission rendering in supported Auto configurations, the compact
HUD, world texture and geometry improvements, expanded platoon and equipment
slots, and previous stability fixes remain included.

## Updating

Download [FW-Updater.exe 3.1.1](https://github.com/Dottorpelli/federation-war/releases/download/v0.1.7/FW-Updater.exe)
once, replacing an older public updater. Earlier public clients do not accept
the new medal paths. The updater now provides the named version selector and
Federation eagle, while retaining verification, backups and rollback.

Select your existing game folder, choose **REFRESH LIST**, select
**v0.1.7 — Veteran Honors**, then **VERIFY SELECTED** and **INSTALL SELECTED** with
the game and launcher closed. The cumulative manual package is
`Federation-War-v0.1.7.zip`.

Existing saves and portraits are preserved. Personal UI, visual, enemy and medal
settings are kept, while rank and progression defaults update after backup. Missing new
medal settings use runtime defaults. Keep a compatible earlier campaign
checkpoint for downgrades: saving with an older runtime can discard the ten new
medals and cannot retain all COMM/Harness state.

This release publishes the exact owner-approved runtime **3845047**. Its accepted
Windows build passed all **48 native test programs**; the public publication
workflow additionally rebuilds the exported source and checks the real update
package through updater 3.1.1 before publication. Owner-reported play acceptance
is separate from automated test coverage.

Requires an existing **re-stta 0.3.1** installation and your own original game.
See [installation and rollback](https://github.com/Dottorpelli/federation-war/blob/v0.1.7/INSTALL.md)
and [technical details](https://github.com/Dottorpelli/federation-war/blob/v0.1.7/TECHNICAL_NOTES.md).
