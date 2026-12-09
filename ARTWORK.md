# Artwork provenance and redistribution

The runtime package contains **90 project artwork files**: 60 rank files and 30
medal files. They are separate from the original game's graphics. Original UI
atlases, unit portraits, models, textures, audio, mission assets and font files
are not included in this repository or release payload.

## Rank devices

The fifteen grades are drawn from the polygon definitions in
`overlay/build-rank-art.py`. The generator creates 256×256 RGBA masters and
512×512 runtime atlases with separately sampled tiles for every physical size
from 10 through 48 pixels. Each grade produces two PNGs and two identical native
P7 texture variants, for 60 distributed files.

The source records these as original project polygons extending the project's
lightning/bar system, with no game texture, film still, third-party image or
font sampled. Earlier visual references were the
[Starship Troopers rank-insignia reference](https://starshiptroopers.fandom.com/wiki/Rank_Insignia)
and [Uniform Insignia's fictional-rank reference](https://www.uniforminsignia.net/fictional/starship-troopers/).
The fifteen-grade set is a custom adaptation. Those references are attribution
of design context, not a transfer of third-party intellectual-property rights.

## Medal portraits

The ten 128×256 RGBA PNGs in `overlay/artwork/hd/` are the committed production
masters for this release. Existing project records describe them as portraits
prepared from earlier authored/generated 1254×1254 masters. The production
PNGs carry no embedded creator metadata; this release does not invent an
individual creator attribution or claim that the earlier masters are present.

`overlay/build-medal-art.py` verifies each production PNG against
`overlay/artwork/hd/sha256.json`, then copies the PNG unchanged and writes its
RGBA pixels into two byte-identical native P7 texture variants. Packaging adds
no palette, dithering, resizing or colour quantization. These three files per
medal make 30 distributed files. The committed PNGs are sufficient to recreate
the shipped medal textures exactly.

## Interface and text treatment

The mod's interface-layout fixes change native drawing geometry and sampling at
runtime using the player's installed game assets. The release includes the
geometry code, not extracted interface art. Supported HUD fonts are rerasterized
from the player's installed Windows font through GDI; no font file is supplied.
Diagnostic reconstructions made with original game graphics are not public
source or release assets.

## Permission scope

The Apache-2.0 code license applies to the source code and project documentation;
it does not relicense the original game, third-party trademarks or the artwork
as a separate asset collection. The project-authored artwork is supplied for
installing and rebuilding Federation War and may be redistributed unchanged
with this mod and its notices. No broader waiver of artwork or third-party
rights is made here.

The release's asset hashes and build-input identities are recorded in
`source-inputs.json` and `release.json`. Runtime revision `79a7e8f` retains all
90 artwork files byte for byte from the preceding `de726a1` runtime. The public
v0.1.2 game ZIP preserves those exact tested artifact bytes.
