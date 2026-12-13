# Artwork provenance and redistribution

The runtime package contains **165 project artwork files**, comprising 60 rank files, 93 medal files and
12 module files. They are separate from the original game's graphics. Original UI
atlases, unit portraits, models, textures, audio, mission assets and font files
are not included in this repository or release payload.

## Rank devices

The fifteen grades are drawn from the polygon definitions in
`overlay/build-rank-art.py`. The generator creates 256×256 RGBA masters and
512×512 runtime atlases with separately sampled tiles for every physical size
from 10 through 48 pixels, plus 64, 96, 128 and 160 pixel cells. Each grade produces two PNGs and two identical native
P7 texture variants, for 60 distributed files.

The source records these as original project polygons extending the project's
lightning/bar system, with no game texture, film still, third-party image or
font sampled. Earlier visual references were the
[Starship Troopers rank-insignia reference](https://starshiptroopers.fandom.com/wiki/Rank_Insignia)
and [Uniform Insignia's fictional-rank reference](https://www.uniforminsignia.net/fictional/starship-troopers/).
The fifteen-grade set is a custom adaptation. Those references are attribution
of design context, not a transfer of third-party intellectual-property rights.

## Medal portraits

The twenty 128×256 RGBA PNGs in `overlay/artwork/hd/` are the committed
production masters for Veteran Honors. They were prepared using OpenAI image
generation with the owner-approved classic medal style, then uniformly
resampled from opaque 1:2 portraits to the production dimensions with Lanczos.
The first ten replace the previous extension portraits; the next ten are new
career decorations. The original eight game medals continue to use the
player's installed native artwork, which is not included in this release.

The style uses restrained cloth ribbons, modest metal pendants, subdued relief
and a navy scanline background. The project keeps the production PNGs and their
exact hashes; a rebuild does not require the image-generation service, the
private concept boards, earlier master files or original-game artwork.

`overlay/build-medal-art.py` verifies each production PNG against
`overlay/artwork/hd/sha256.json`, then generates eleven additional portraits and normalizes the matte.
Each of the 31 expansion medals has one PNG and two identical native P7
variants. The production files are generated with the pinned Pillow release.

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
`source-inputs.json` and `release.json`. The v0.1.10 runtime ZIP preserves
the exact accepted `f523bc0121303c6ccb3ce4c0d1f6ee855a580d62` artifact bytes.
Source preparation and publication do not repaint or re-encode that package.

## Arsenal & Doctrine artwork

All eight original medals are drawn directly from the installed original atlas. Only the 31 expansion medals are packaged in classic-v3 (31 PNGs and 62 P7 aliases). The original committed masters are retained, and deterministic generators normalize mattes and author four module icons (12 files). No original game artwork is redistributed.
