# Technical changes and validation — v0.1.7 Veteran Honors

10 December 2026. Cumulative modification for the **re-stta 0.3.1 rebuild**.

Veteran Honors publishes the runtime accepted by the owner at commit
`384504793c45826e14791a06531e8275a18766d8`. It includes the classic medal artwork,
ten additional veteran awards, Fleet Commlink, Combat Harness Mk II and the
briefing precision work, together with the preceding career, platoon, graphics
and stability changes. The upstream engine remains re-stta 0.3.1.

## Release identity and contents

| Item | Accepted identity or count |
| --- | --- |
| Runtime revision | `384504793c45826e14791a06531e8275a18766d8` |
| Runtime source tree | `cd3e6ce08e684d61eafadf8612576501024f5cba` |
| Pinned upstream | `86b09fb9666b5cdabc0cf05d503260a80d25c5e6` |
| Accepted Windows workflow | Run `48431699770`, attempt **2**, job `148767951916` |
| Native test programs passed | **48** |
| Installed payload | **139 files**, plus `fw-update.json`: **140 ZIP entries** |
| Project artwork | **120 files**: 60 rank files and 60 medal files |
| Exported cumulative runtime source | **175 inputs** |
| Compatible public updater supplied | **3.1.1** |

The public runtime ZIP preserves the bytes of the accepted Windows package.
The separately distributed debug symbols come from that same build; both DLLs'
CodeView identities match their PDBs. `release.json`, `release-audit.json` and
`fw-stable.json` record the exact package, manifest, DLL and symbol hashes and
sizes. `SHA256SUMS.txt` covers the final release assets.

The source export contains all required Python modules, C/C++ sources, tests,
default configurations and production medal masters. It includes
`overlay/test_equipment_extensions_native_editor.inc`, which the equipment
editor regression generator consumes. Every one of the 175 inputs is bound to
its original Git blob, SHA-256 and size in `source-inputs.json`.

Original game executables, extracted graphics, fonts, models, missions, voices,
saves, portraits, account data and private development history are excluded.
Rebuilding the mod uses the pinned public upstream source and does not require
a private repository or the image-generation service. See [SOURCE.md](SOURCE.md),
[BUILDING.md](BUILDING.md) and [ARTWORK.md](ARTWORK.md).

## Classic medals and veteran progression

The catalogue contains **28 entries**: eight original medals, ten earlier
Federation War additions and ten new veteran decorations. **Field Endurance
remains reserved**, with no active award condition, so 27 entries have an award
route. The artwork pass does not activate that reserved medal.

The first ten extension medals have been redrawn in the approved classic style:
rectangular cloth ribbons, compact pendants, restrained metal relief and a dark
navy background. The ten new medals use the same style. There are twenty
128×256 opaque RGBA production PNGs and forty native P7 texture variants.
Packaging copies the PNGs and RGBA pixels without palette conversion,
quantization, sharpening or further resizing. The original eight medal images
continue to come from the player's installed native atlas.

The dossier retains the native three visible medal slots and scrolling
controls, extended to all 28 entries. Missing extension artwork has a text
abbreviation fallback. Original award fields and native award conditions remain
intact.

### Ten new decorations

The following are the shipped defaults. Percentages modify the named attribute;
they are not direct percentages of weapon damage or hit probability. Existing
custom entries in the preserved `FederationWar/medals.ini` take precedence.

| Medal | Requirement | Default effect |
| --- | --- | --- |
| Arachnid Reaper | **501 cumulative personal kills**, strictly more than 500 | **HP +15%, ACC +10%** |
| Extermination Cross | **1,000 cumulative personal kills** | **ARM +20%, ACC +15%** |
| Veteran Star | **20,000 total career XP** | **HP +20%, SPD +5%** |
| Master of Arms | **30,000 total career XP** | **ARM +15%, RANGE +15%** |
| Living Legend | **45,000 total career XP** | **HP +35%, PSI +20%** |
| Iron Vanguard | **10 surviving campaign victories** | **HP +20%, ARM +15%** |
| Campaign Laureate | **15 surviving campaign victories** | **RANGE +15%, SPD +5%** |
| Stormbreaker | **50 personal kills in one successful mission**, and survive | **HP +15%, SPD +10%** |
| Steel Guardian | **20 surviving campaign victories** | **HP +25%, ARM +25%** |
| Federation Paragon | **1,500 kills, 30,000 XP and 15 surviving victories**, all required | **HP +25%, ARM +15%, SPD +5%** |

Awards are checked after a successful surviving campaign debrief commits the
mission's kills, experience and completed-mission count. Training and failed
missions do not award these decorations. Veterans who already meet cumulative
thresholds receive the corresponding awards at their next qualifying debrief;
opening a profile or loading a save alone does not grant them. Stormbreaker
requires a newly completed qualifying sortie. XP thresholds are total career
experience, independent of officer quotas that can delay promotion.

Each decoration is awarded once. Higher kill or mission milestones retain the
earlier medals instead of replacing them. Federation War percentages from
grades, original-medal additions and extension medals are summed by attribute
and applied once. Reopening the profile or reloading a campaign does not
compound these modifiers.

`RANGE` changes sight/perception; grade `FireRange` is the separate weapon
engagement-distance setting. `ARM` scales the existing consumable armour pool
and is not damage reduction; a percentage alone does not create armour from a
zero pool. `PSI` increases an existing psychic reserve without unlocking a class
or ability. `STR` is not a blanket weapon-damage multiplier. The normal native
accuracy roll saturates at 60 effective ACC, while range, angle, obstruction and
other firing checks remain separate. The new rewards consequently combine
accuracy with health or armour and also reward mobility and perception.

For non-armour attributes, the effective value is:

`(native soldier value + native equipment value) × (1 + summed FW bonuses / 100)`

Armour includes an equipped Harness Mk II increment before this multiplier,
then adds configured flat grade and original-medal armour points. Permanent
native changes made by original medals already belong to the native soldier
value; they must not be added arithmetically to later percentage modifiers.
The complete shipped configuration is in
[`overlay/config/medals.ini`](overlay/config/medals.ini), and the cumulative
runtime's `README-CAREER.md` contains the complete 28-entry catalogue.

## Fleet Commlink

Fleet Commlink uses one of the four device slots. It can be equipped only by
the **current strike-team commander, Third Lieutenant or higher**. Another
higher-ranking officer is not eligible merely because of rank. Changing the
commander releases the previous commander's radio. The live checks also require
the commander to be alive and present in the mission.

The radio grants **two additional airstrikes and two additional Medevac
recoveries**, gated independently by the mission's originally authored support
allowances. An original airstrike allowance of zero remains ineligible for the
airstrike bonus; an original Medevac allowance of zero remains ineligible for
the radio's recovery bonus. A separate native medal or scripted recovery grant
does not make an otherwise unsupported mission eligible. Existing scripted
support locks and the final extraction command retain their native behavior.

Spent uses remain spent when equipment or command eligibility changes. There
is no periodic regeneration or extra grant from reopening the briefing. Native
Silver Bolt recovery bonuses and later scripted grants remain separate. The
mission equipment icon is passive and does not consume a device charge.

The radio uses the player's installed `common/textures/comm1.ppm`. Its original
image is not redistributed. The implementation uses a reserved extension word
for device-slot ownership; the native item type remains `-1`, and the UI-only
radio token is intercepted before native catalog and stock lookups. The native
catalog retains its 214 entries.

## Combat Harness Mk II

Combat Harness Mk II is a **70 Upgrade Point purchase once per platoon**, in the
native post-mission upgrade screen. It upgrades standard harness equipment,
including already assigned harnesses. A purchase can be undone for all 70
points while still pending in the same upgrade screen; a previously committed
upgrade cannot be sold repeatedly.

For compatible weapons, Mk II provides **50% more ammunition than the final
standard-harness capacity**, after the cumulative mod's existing ammunition
adjustment. Half-magazine ties round upward: 13 magazines become 20, and 10
become 15. The multiplier applies only where the original harness allowance
exceeds the ordinary allowance. Native nuclear/sniper exclusions, weapon slots,
weapon damage, fire rate, reload behavior and supply costs retain their rules.
Deployment grants, reload/refill logic and HUD capacity use the same allowance.
The Mk II deployment path activates native harness mode before the first weapon
assignment so the initial ammunition grant uses the upgraded capacity.

The added armour equals half the smallest positive suit armour increment in
the loaded native catalog. With original game data, the Third Class Scout suit
adds 25 ARM, so Mk II adds **12.5 ARM before grade and medal modifiers**. This is
a flat equipment increment to the consumable native armour pool. It grants no
extra health, speed, accuracy or suit-only weapon privilege, and cannot be
combined with a suit.

Mk II retains native Combat Harness type 203 and its persisted
`UPGRADES[203]` flag. It uses the installed `common/textures/harness2.ppm` image;
that original asset is not included in this package.

## Save formats, migration and returning to older builds

### Career awards

`[FWCareerV2]` persists twenty extension award bits while retaining the original
eight medal fields and the native soldier record size. Existing V1 award words
remain readable and retain the first ten awards and recorded theatre count.
Unknown nonzero tail values are not interpreted as medals or overwritten.

The save also writes a `[FWCareerV1]` projection for the first ten extension
medals. A prior ten-medal build can retain those ten awards, but **saving again
with that older build discards the ten new awards**. After returning to Veteran
Honors, cumulative kill, XP and mission thresholds can award the corresponding
medals again at the next successful surviving debrief. Stormbreaker requires
another winning 50-kill sortie. Keep a copy of the newer save before playing
and saving in an older runtime.

### Communications equipment

`[FWCommV1]` stores communications equipment for the 64 roster positions.
Campaigns without the section load with no radio equipped. Before first
replacing an older campaign file, the mod retains a `.pre-comm-v1.bak` copy.
Version, structure and occupied-slot conflicts are validated before extension
state is applied, and the native campaign checksum includes the new section.
The Harness Mk II ownership flag uses the existing native serializer.

Fleet support consumption is mission runtime state initialized by normal
mission startup. The campaign serializer is not an in-progress mission
snapshot, and this release does not add in-mission snapshot saves.

The updater preserves current saves and takes campaign snapshots, but rollback
or choosing an older release does not translate save formats. Use a compatible
checkpoint when returning to a runtime predating COMM or the expanded platoon.

## Briefing precision and retained visual features

This runtime includes the accepted additional treatment for **Strike Team** and
**Trooper Equip** labels. It reconstructs supported BigItalic glyph coverage
from authenticated installed bitmap cells while retaining the typeface,
advances, baseline, tint and rotation. Unsupported or modified source glyphs
retain the earlier treatment. Decorative lettering is not replaced with Arial,
and no font file is supplied.

The precision pass also applies bounded contrast to recognized 32-pixel unit
and equipment pictures and the installed gold Federation badge. Source colour,
alpha and sprite-cell boundaries remain authoritative; this does not invent
missing weapon or face details. `BriefingPrecision=0` restores the preceding
source treatment without changing scene resolution, HUD size, ranks or world
settings. The relevant configuration remains in preserved `ui.ini`.

The cumulative rendering features remain: an optional full-resolution mission
target, higher-density front-end, compact 100% HUD default, source-aware UI
filtering, rank-v6 density cells, 4× top-level world texture reconstruction,
bounded curved-edge refinement, longer draw LOD and terrain detail. Supported
HD targets are capped at 8,294,400 pixels and 450% density; optional world
texture and HUD picture budgets remain bounded at 256 MiB and 128 MiB.
Resource failures and unsupported paths retain lower-density or native fallbacks.

Camera and input coordinates, model poses and attachments, collision geometry,
original terrain heights and native simulation remain unchanged by these
visual controls. Classic settings remain available. Full technical history for
the inherited graphics and crowd fixes is preserved in the
[v0.1.6 technical notes](https://github.com/Dottorpelli/federation-war/blob/v0.1.6/TECHNICAL_NOTES.md);
its historical build identities and counts describe that earlier release.

The cumulative package also retains the four-squad, 28-deployed-trooper layout,
four device slots, extended grades, campaign balance, briefing selection and
keyboard-order fixes, ammunition improvements, senior-officer equipment access
and the bounded crowd/render/path-search corrections. These fixes retain native
success-path behavior and do not imply unlimited actor or command capacity.
The native 2,000-record unit pool and broader route/command-pool recovery
contracts remain known limits.

## Updater compatibility and preservation

The ten additional medal families add **30 new installed artwork paths**. The
public release therefore supplies **FW Updater 3.1.1**, whose explicit policy
admits the current 139-file payload while retaining the older reviewed rank
and medal paths. Public clients predating this compatible policy reject the
new paths; replace the updater executable once before installing this public
release. The updater is distributed separately and does not replace itself.

The public client offers named stable versions, local ZIP verification and the
Federation header emblem. Public discovery remains anonymous and separate from
the owner's private Actions updater. Selecting an older release does not
silently substitute the latest version. Its rollback notices distinguish newer
COMM and career metadata from older compatible checkpoints.

Both runtime DLLs are installed together. `ranks.ini` and `progression.ini`
replace the previous defaults after backup. `medals.ini`, `ui.ini`, `enemies.ini`
and `visuals.ini` remain preserve-if-present, so existing custom values take
precedence; missing defaults are installed. Saves, portraits and launcher
settings are preserved. No program from the update archive is executed.
See [INSTALL.md](INSTALL.md) and [the updater guide](updater/README.md).

## Validation and acceptance

The accepted runtime run and job listed above built both DLLs for Windows x86
under the existing compiler warning gate. **All 48 native test programs passed,
with zero compiler warnings or errors.** The artifact inventory, every payload
hash, both PE32/x86 DLL identities and their matching PDB signatures were
verified. The test target list and recorded results are in `release.json`.

The added regression coverage includes commander/rank admission, occupied
slots and radio replacement, campaign migration, support eligibility and
consumption, upgrade purchase/refund, initial weapon grants and ammunition
capacity, native damage consumption, twenty-bit medal persistence, old-format
projection, threshold boundaries and the production medal-profile drawing and
scrolling paths. Existing career, platoon, briefing, graphics, formation and
crowd tests remain part of the same suite.

Public source preparation has separately applied all 175 exported inputs to
the exact upstream pin. Regenerated artwork matched the accepted package:
all 60 medal files and 30 native rank texture files matched byte for byte;
the 30 rank PNGs matched decoded RGBA pixels, with compression differences
between platforms. The public release retains the accepted artifact bytes.

The manual public publication workflow verifies the staged hashes and source
snapshot, rebuilds both DLLs, runs all 48 native programs, exercises the actual
candidate package through the updater's installation/preservation/rollback
checks, and reproduces the separate updater executable before promotion.
A successful rebuild validates source correspondence; it does not replace or
relabel the owner's accepted runtime package.

### What has and has not been playtested

After installing the current private update, the owner reported:
**“Versione soddisfacente. Pubblica.”** This is user-reported acceptance of the
runtime and explicit authorization for public release. The assistant has not
independently played a mission on the owner's Windows installation;
`interactive_gameplay_tested: false` records that distinction.

Asset-free tests and the owner's acceptance do not establish coverage of every
mission, graphics driver, display mode or 4K performance configuration. Native
tests use controlled engine/COM endpoints where required; the upstream suite's
unavailable DirectDraw device-loss scenario is not an interactive device test.

If a later failure needs diagnosis, retain the game logs before restarting. For
a freeze, capture the actual game process's dump while it is unresponsive and
before terminating it, and record the installed build shown by the updater.
Private diagnostic inputs are not public release assets.

## Attribution

re-stta is developed by Michael Malura: [malura.de](https://malura.de) and the
[upstream project](https://github.com/maluramichael/re-stta).
Retain the Apache-2.0 license and NOTICE accompanying the release. Federation
War is an independent modification; original game data and third-party
trademarks remain with their respective owners. Artwork has the separate scope
described in [ARTWORK.md](ARTWORK.md).
