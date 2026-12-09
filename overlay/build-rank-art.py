"""Build the original Career rank devices as deterministic vector-style artwork.

Provenance: these polygons extend this repository's UCF-inspired lightning/bar
icon system. No film still, game texture, third-party image or font is sampled.
The fifteen Career grades retain their established symbol counts and order;
PFC, SrCpl, GySgt, 3rd Lt and Col retain their custom gold diamond variants.

Version 6 preserves the accepted version 3/4/5 artwork exactly: a separate opaque
navy tab, a restrained border and broad silver devices. A 1024px drawing is
sampled to a 256px RGBA master. Runtime textures contain every physical size
from 10 through 48px, plus 64/96/128/160px cells, in the same 512px atlas. The
accepted 10px mission and 12px menu sizes remain logical dimensions;
fw_rank_render.h selects source density for the actual render target. At 150%,
a 10px badge uses a fresh 15px raster. At 450%, a 12px badge selects the 64px
cell for linear sampling into 54 screen pixels. Every cell comes from the same
master, and large transparent gutters isolate all cells. Increasing source
density alone does not increase a native 640x480 menu render target.
Normal and low-detail aliases contain identical full-colour atlas bytes.
"""
import argparse
import hashlib
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont

N = 256
GRID = 128
S = 8
D = GRID * S
VERSION = "v6"
ATLAS_N = 512
HEADER = b"P7\n512 512\n255\n"
# Keep these coordinates in sync with fw_rank_layout.h. The gaps isolate each
# prefiltered tile from its neighbours under both POINT and LINEAR sampling.
RUNTIME_TILES = {size: (((size-10) % 8)*64+(64-size)//2,
                        ((size-10) // 8)*64+(64-size)//2)
                 for size in range(10, 49)}
RUNTIME_TILES.update({64: (440, 328), 96: (328, 328),
                      128: (184, 328), 160: (8, 328)})

# (label, bolts, horizontal bars, extra pip, officer crossing bars)
GRADES = [
    ("Pvt", 1, 0, 0, -1), ("PFC", 1, 0, 1, -1),
    ("LCpl", 2, 0, 0, -1), ("Cpl", 2, 1, 0, -1),
    ("SrCpl", 2, 1, 1, -1), ("Sgt", 3, 0, 0, -1),
    ("SSgt", 3, 1, 0, -1), ("GySgt", 3, 1, 1, -1),
    ("MSgt", 3, 2, 0, -1), ("SgtMaj", 3, 3, 0, -1),
    ("3rd Lt", 1, 0, 1, 0), ("2nd Lt", 1, 0, 0, 0),
    ("1st Lt", 1, 0, 0, 1), ("Maj", 1, 0, 0, 3),
    ("Col", 1, 0, 1, 3),
]


def scaled(points):
    return [(round(x * S), round(y * S)) for x, y in points]


def tab():
    """An opaque backing separates every device from bright/busy portraits."""
    im = Image.new("RGBA", (D, D))
    draw = ImageDraw.Draw(im)
    draw.rounded_rectangle((3*S, 3*S, 125*S, 125*S), radius=9*S,
                           fill=(2, 5, 10, 255))
    draw.rounded_rectangle((5*S, 5*S, 123*S, 123*S), radius=7*S,
                           fill=(100, 126, 151, 255))
    draw.rounded_rectangle((7*S, 7*S, 121*S, 121*S), radius=5*S,
                           fill=(10, 20, 33, 255))
    # Broad, low-amplitude highlight: no scanlines or tiny metallic noise.
    draw.line((13*S, 8*S, 115*S, 8*S), fill=(164, 185, 204, 255), width=S)
    return im


def metal(im, points, gold=False):
    p = scaled(points)
    mask = Image.new("L", (D, D))
    ImageDraw.Draw(mask).polygon(p, fill=255)
    shadow = Image.new("RGBA", (D, D))
    sd = ImageDraw.Draw(shadow)
    sd.polygon([(x+S, y+S) for x, y in p], fill=(0, 4, 9, 255))
    sd.line(p+[p[0]], fill=(0, 4, 9, 255), width=3*S, joint="curve")
    im.alpha_composite(shadow)
    fill = Image.new("RGBA", (D, D))
    fd = ImageDraw.Draw(fill)
    top, bottom = ((255, 227, 144), (232, 179, 78)) if gold else (
        (251, 253, 255), (207, 223, 239))
    for y in range(D):
        t = y / (D-1)
        col = tuple(round(a+(b-a)*t) for a, b in zip(top, bottom))
        fd.line((0, y, D-1, y), fill=(*col, 255))
    fill.putalpha(mask)
    im.alpha_composite(fill)


def lightning(x, y, w, h):
    # Broad zigzag rather than needle-thin tapered tips. Each of three devices
    # keeps a clear dark gap from its neighbours at an 18px logical size.
    return [(x+w*.48, y), (x+w, y), (x+w*.62, y+h*.39),
            (x+w*.97, y+h*.39), (x+w*.24, y+h),
            (x+w*.41, y+h*.58), (x, y+h*.58)]


def bar(im, x, y, w, h):
    metal(im, [(x, y), (x+w, y), (x+w, y+h), (x, y+h)])


def pip(im, x, y):
    # A 24-grid-unit diamond survives even the 12px physical fallback tile.
    metal(im, [(x, y-12), (x+12, y), (x, y+12), (x-12, y)], True)


def make_badge(spec):
    _, count, bars, dot, cross = spec
    im = tab()
    if cross < 0:
        width = {1: 47, 2: 35, 3: 25}[count]
        gap = 7
        start = (GRID-(count*width+(count-1)*gap))/2
        # Reserving space for three service bars prevents the Sergeant Major
        # from being scaled down relative to the other grades.
        y, h = (17, 64) if bars else (19, 88)
        for b in range(count):
            metal(im, lightning(start+b*(width+gap), y, width, h))
        for b in range(bars):
            bar(im, 27, 86+b*11, 74, 7)
        if dot:
            # Keep the gold diamond clear of the right-hand lightning. A pip
            # on its upper tip disappeared into the third bolt at HUD size.
            pip(im, 108, 108)
    else:
        # Officer bars remain visibly vertical above and below the diagonal
        # bolt. Their larger widths survive the intended tiny HUD footprint.
        for b in range(cross):
            x = 36+b*22 if cross > 1 else 58
            bar(im, x, 20, 12, 88)
        metal(im, [(18, 24), (72, 49), (72, 36),
                   (109, 105), (55, 79), (55, 92)])
        if dot:
            pip(im, 105, 23)
    return im.resize((N, N), Image.Resampling.LANCZOS)


def validate_badges(badges):
    """Check the high-resolution masters before making the runtime atlas."""
    if len(badges) != 15:
        raise ValueError("exactly fifteen rank devices are required")
    hashes = set()
    for spec, im in zip(GRADES, badges):
        name = spec[0]
        if im.mode != "RGBA" or im.size != (256, 256):
            raise ValueError(f"{name}: expected full-colour 256px RGBA")
        a = im.getchannel("A")
        if a.getextrema() != (0, 255):
            raise ValueError(f"{name}: missing opaque body or transparent edge")
        # Any portrait pixel under the inset tab must be fully hidden.
        if a.crop((24, 24, 232, 232)).getextrema() != (255, 255):
            raise ValueError(f"{name}: portrait can bleed through the tab")
        if a.getpixel((0, 0)) or a.getpixel((255, 255)):
            raise ValueError(f"{name}: outer corners are not transparent")
        bright = im.convert("L").point(lambda v: 255 if v >= 170 else 0)
        bounds = bright.getbbox()
        if not bounds or min(bounds[0], bounds[1]) < 12 or max(bounds[2], bounds[3]) > 244:
            raise ValueError(f"{name}: bright artwork clips its margin")
        digest = hashlib.sha256(im.tobytes()).hexdigest()
        if digest in hashes:
            raise ValueError(f"{name}: duplicate rank texture")
        hashes.add(digest)
    return hashes


def make_atlas(master):
    """Bake each physical screen size from the unchanged 256px source master."""
    atlas = Image.new("RGBA", (ATLAS_N, ATLAS_N))
    for size, (x, y) in RUNTIME_TILES.items():
        tile = master.resize((size, size), Image.Resampling.LANCZOS)
        # No mask here: masking would multiply edge alpha a second time.
        atlas.paste(tile, (x, y))
    return atlas


def extract_tile(atlas, size):
    x, y = RUNTIME_TILES[size]
    return atlas.crop((x, y, x+size, y+size))


def sample_tile_point(atlas, size):
    """Reference native nearest sampling at the selected quad's pixel centres."""
    x, y = RUNTIME_TILES[size]
    u, v, du, dv = x/ATLAS_N, y/ATLAS_N, size/ATLAS_N, size/ATLAS_N
    result = Image.new("RGBA", (size, size))
    src, dst = atlas.load(), result.load()
    for row in range(size):
        sy = int((v+(row+.5)*dv/size)*ATLAS_N)
        for col in range(size):
            sx = int((u+(col+.5)*du/size)*ATLAS_N)
            dst[col, row] = src[sx, sy]
    return result


def validate_atlases(masters, atlases):
    """Check the exported atlas pixels and the exact native POINT sampling."""
    used = Image.new("L", (ATLAS_N, ATLAS_N))
    guarded = Image.new("L", (ATLAS_N, ATLAS_N))
    for size, (x, y) in RUNTIME_TILES.items():
        box = (x, y, x+size, y+size)
        guard = (x-8, y-8, x+size+8, y+size+8)
        if guard[0] < 0 or guard[1] < 0 or guard[2] > ATLAS_N or guard[3] > ATLAS_N:
            raise ValueError(f"{size}px atlas tile lacks its eight-pixel gutter")
        if guarded.crop(guard).getbbox():
            raise ValueError(f"{size}px atlas tile gutter overlaps another tile")
        if used.crop(box).getbbox():
            raise ValueError(f"{size}px atlas tile overlaps another tile")
        used.paste(255, box)
        guarded.paste(255, guard)
    for spec, master, atlas in zip(GRADES, masters, atlases):
        name = spec[0]
        if atlas.mode != "RGBA" or atlas.size != (ATLAS_N, ATLAS_N):
            raise ValueError(f"{name}: expected full-colour 512px RGBA atlas")
        if ImageChops.multiply(atlas.getchannel("A"), ImageChops.invert(used)).getbbox():
            raise ValueError(f"{name}: atlas gutters must be transparent")
        for size in RUNTIME_TILES:
            expected = master.resize((size, size), Image.Resampling.LANCZOS)
            actual = extract_tile(atlas, size)
            if actual.tobytes() != expected.tobytes():
                raise ValueError(f"{name}: {size}px tile changed during packing")
            if sample_tile_point(atlas, size).tobytes() != actual.tobytes():
                raise ValueError(f"{name}: {size}px tile is not sampled 1:1 by POINT")
            inset = max(3, (size*24+255)//256)
            if actual.getchannel("A").crop((inset, inset, size-inset, size-inset)).getextrema() != (255, 255):
                raise ValueError(f"{name}: {size}px tile loses its opaque interior")
    # High-resolution uniqueness alone misses emblems whose dots/bars vanish
    # on screen. Use the actual runtime atlas, not an unrelated preview resize.
    # Every pair must have distinct bright silhouettes at 12px and above.
    # At 10px a gold diamond includes partially covered pixels: check visible
    # colour separation on dark and bright backgrounds instead of discarding
    # those pixels with a binary luminance threshold.
    for size in RUNTIME_TILES:
        if size < 12:
            for background in ((23, 30, 40, 255), (190, 165, 136, 255)):
                tiles = [Image.alpha_composite(Image.new("RGBA", (size, size), background),
                         extract_tile(im, size)).convert("RGB") for im in atlases]
                for i, tile in enumerate(tiles):
                    for j in range(i):
                        diff = ImageChops.difference(tile, tiles[j]).tobytes()
                        changed = sum(max(diff[p:p+3]) >= 48 for p in range(0, len(diff), 3))
                        if changed < 2:
                            raise ValueError(f"{GRADES[i][0]}/{GRADES[j][0]}: indistinct colour at {size}px ({changed} pixels)")
            continue
        masks = [extract_tile(im, size).convert("L")
                 .point(lambda v: 255 if v >= 125 else 0) for im in atlases]
        for i, mask in enumerate(masks):
            for j in range(i):
                diff = ImageChops.difference(mask, masks[j])
                changed = sum(v != 0 for v in diff.tobytes())
                if changed < 3:
                    raise ValueError(f"{GRADES[i][0]}/{GRADES[j][0]}: indistinct at {size}px ({changed} pixels)")
    return True


def preview(badges, atlases, path):
    """Review source artwork and exact runtime atlas cells, not gameplay."""
    canvas = Image.new("RGB", (1000, 1060), (23, 30, 40))
    draw = ImageDraw.Draw(canvas)
    font = ImageFont.load_default(size=16)
    small = ImageFont.load_default(size=12)
    draw.text((20, 14), "CAREER RANKS v6 | source density follows the render target", font=font, fill=(233, 241, 252))
    draw.text((20, 39), "Code-generated asset preview; this is not an in-game screenshot", font=small, fill=(158, 177, 197))
    for i, (spec, badge, atlas) in enumerate(zip(GRADES, badges, atlases)):
        x, y = 20+(i % 5)*198, 75+(i // 5)*270
        draw.text((x, y), f"{i:02}  {spec[0]}", font=font, fill=(230, 238, 248))
        shown = badge.resize((96, 96), Image.Resampling.LANCZOS)
        canvas.paste(shown, (x, y+26), shown)
        draw.text((x, y+128), "256px master", font=small, fill=(180, 193, 212))
        for row, size in enumerate((10, 12, 15, 18, 20, 24)):
            tiny = sample_tile_point(atlas, size)
            xx, yy = x+108, y+29+row*26
            draw.text((xx, yy+2), f"{size}px", font=small, fill=(180, 193, 212))
            canvas.paste(tiny, (xx+46, yy), tiny)
        # Inspect actual runtime pixels at an integer 4x zoom: no smoothing.
        for offset, size in ((0, 10), (48, 12)):
            tiny = sample_tile_point(atlas, size)
            zoom = tiny.resize((size*4, size*4), Image.Resampling.NEAREST)
            canvas.paste(zoom, (x+offset, y+160), zoom)
        draw.text((x, y+217), "10px / 12px, 4x NEAREST", font=small, fill=(180, 193, 212))
    draw.text((20, 891), "Badge proportion in a 32px portrait (schematic; 2x pixel zoom)",
              font=font, fill=(233, 241, 252))
    for x, label, size in ((20, "Menu v3", 20), (265, "Menu v4", 12),
                           (510, "Mission v3", 18), (755, "Mission v4", 10)):
        draw.text((x, 922), f"{label}: {size}/32 = {size/32:.1%}", font=small, fill=(180, 193, 212))
        draw.rectangle((x, 946, x+63, 1009), fill=(53, 65, 78), outline=(148, 166, 186), width=2)
        tile = sample_tile_point(atlases[6], size).resize((size*2, size*2), Image.Resampling.NEAREST)
        canvas.paste(tile, (x+(32-size-2)*2, 950), tile)
        draw.text((x+74, 965), "2px inset", font=small, fill=(180, 193, 212))
    path.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--preview", type=Path)
    args = parser.parse_args()
    out = args.destination / "FederationWar" / "ranks"
    out.mkdir(parents=True, exist_ok=True)
    badges = [make_badge(spec) for spec in GRADES]
    validate_badges(badges)
    atlases = [make_atlas(master) for master in badges]
    validate_atlases(badges, atlases)
    for i, (spec, image, master) in enumerate(zip(GRADES, atlases, badges)):
        raw = image.tobytes()
        ppm = HEADER + raw
        if len(ppm) != 1048591:
            raise ValueError("native P7 RGBA payload has the wrong size")
        for suffix in ("", "_l"):
            (out/f"grade{i:02}_{VERSION}{suffix}.ppm").write_bytes(ppm)
        image.save(out/f"grade{i:02}_{VERSION}.png")
        master.save(out/f"grade{i:02}_{VERSION}_hd.png")
        digest = hashlib.sha256(raw).hexdigest()
        print(f"{i:02} {spec[0]}: 256px master + 512px density atlas, tiny-size checks passed, {digest[:12]}")
    if args.preview:
        preview(badges, atlases, args.preview)
    print("15 distinct rank tabs validated at 10..48px and 64/96/128/160px; 512px atlas footprint retained")


if __name__ == "__main__":
    main()
