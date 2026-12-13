"""Recompose eight original game medals from previously approved A-style artwork.

Only the original award *picture* is replaced, not its native index, unlock,
gameplay effect, or saved bit. Use existing authored HD cloth and embossed
pendants from the twenty approved Federation War portraits. All pixel work
is deterministically done at packaging time; no proprietary game asset is
opened or shipped. The game renderer retains its native-atlas fallback.
"""
from pathlib import Path
from PIL import Image

SOURCE_PAIRS=(
    ("V00_BadgeOfValorKlendathu","06_KlendathuService","00_SealOfReturn"),
    ("V01_BadgeOfValorMars","03_CopperBreach","06_KlendathuService"),
    ("V02_BadgeOfValorSirius","02_WatchOrbit","14_LivingLegend"),
    ("V03_ClawOfCourage","01_FlintNeedle","10_ArachnidReaper"),
    ("V04_BronzeEagle","04_BlackMeridian","19_FederationParagon"),
    ("V05_SilverBolt","09_SectionLeader","17_Stormbreaker"),
    ("V06_SilverCross","07_AssaultQualified","18_SteelGuardian"),
    ("V07_BronzeCross","00_SealOfReturn","11_ExterminationCross"),
)

def fabric_end(im):
    if im.size!=(128,256) or im.mode!="RGBA":
        raise ValueError("Classic Faithful source must be opaque 128x256 RGBA")
    if im.getchannel("A").getextrema()!=(255,255):
        raise ValueError("Classic Faithful source must be opaque")
    last=0
    for y in range(14,150):
        bg=im.getpixel((2,y))
        wide=sum(1 for x in range(16,112)
                 if sum(abs(im.getpixel((x,y))[k]-bg[k]) for k in range(3))>60)
        if wide>=65:last=y
    if not 96<=last<=138:
        raise ValueError(f"Unrecognized A-style ribbon: {last}")
    return last

def build(source_dir,output_dir):
    output_dir.mkdir(parents=True,exist_ok=True)
    records=[]
    for name,ribbon,pendant in SOURCE_PAIRS:
        fabric=Image.open(source_dir/(ribbon+"_hd.png")).convert("RGBA")
        medal=Image.open(source_dir/(pendant+"_hd.png")).convert("RGBA")
        fabric_cut=fabric_end(fabric)
        medal_cut=fabric_end(medal)
        # Exact approved HD embossed pendant + native blue-black backdrop.
        # Only the fabric ribbon is exchanged, preserving the original cloth
        # texture and quiet colour palette of the approved A portraits.
        band=fabric.crop((0,0,128,fabric_cut+1)).resize(
            (128,medal_cut+1),Image.Resampling.LANCZOS)
        medal.paste(band,(0,0))
        data=b"P7\n128 256\n255\n"+medal.tobytes()
        if len(data)!=131087:
            raise AssertionError(f"{name}: invalid native texture")
        for suffix in ("","_l"):
            (output_dir/(name+"_hd"+suffix+".ppm")).write_bytes(data)
        medal.save(output_dir/(name+"_hd.png"),optimize=True)
        records.append((name,medal_cut,medal))
    return records
