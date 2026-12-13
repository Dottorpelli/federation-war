"""Eleven native-compatible Classic Faithful decorations from approved authored art.

The eleven crests retain the subdued original Federation War ribbon,
copper/pewter relief, dark navy backdrop and 128x256 full-colour P7 format.
"""
from pathlib import Path
from PIL import Image,ImageDraw
NAMES=(
("20_ScourgeOfHive","10_ArachnidReaper","11_ExterminationCross"),
("21_EternalWatch","02_WatchOrbit","14_LivingLegend"),
("22_BastionTerra","15_IronVanguard","18_SteelGuardian"),
("23_Spearhead","03_CopperBreach","17_Stormbreaker"),
("24_KlendathuCross","06_KlendathuService","11_ExterminationCross"),
("25_FieldEngineer","05_BughouseI","13_MasterOfArms"),
("26_CombatMedic","07_AssaultQualified","18_SteelGuardian"),
("27_FieldEngineerII","05_BughouseI","13_MasterOfArms"),
("28_CombatMedicII","07_AssaultQualified","18_SteelGuardian"),
("29_FieldEngineerIII","05_BughouseI","13_MasterOfArms"),
("30_CombatMedicIII","07_AssaultQualified","18_SteelGuardian"),
)
def cut(im):
    last=0
    for y in range(14,150):
        bg=im.getpixel((2,y))
        wide=sum(1 for x in range(16,112)
                 if sum(abs(im.getpixel((x,y))[k]-bg[k]) for k in range(3))>60)
        if wide>=65:last=y
    if not 96<=last<=138:raise ValueError(f"Unrecognized A-style ribbon: {last}")
    return last

def icon(im,kind):
    # Small embossed class glyph on top of approved metallic relief. Avoid
    # bright achievement icon colours and keep the original medal edge.
    d=ImageDraw.Draw(im)
    role=kind.split("_",1)[1]
    if role.startswith("FieldEngineer"):
        d.ellipse((48,165,80,197),outline=(150,133,98),width=3)
        for a,b in [((54,170),(74,192)),((73,169),(54,193))]:
            d.line((a,b),fill=(191,181,145),width=4)
        d.ellipse((50,165,60,175),outline=(96,83,60),width=2)
    if role.startswith("CombatMedic"):
        d.rectangle((59,169,69,199),fill=(159,170,174),outline=(59,74,79),width=2)
        d.rectangle((48,179,80,189),fill=(159,170,174),outline=(59,74,79),width=2)
        d.ellipse((61,179,67,185),fill=(211,219,218))
    # Embossed ribbon bars distinguish tier I/II/III, even at native UI size.
    # Shared fabric and pendant identify the support class across all tiers.
    if role.startswith(("FieldEngineer","CombatMedic")):
        tier=3 if role.endswith("III") else 2 if role.endswith("II") else 1
        color=(189,162,100) if role.startswith("FieldEngineer") else (182,196,200)
        for i in range(tier):
            y=84-12*i
            d.rounded_rectangle((40,y,88,y+7),radius=2,fill=(48,43,38),outline=(72,66,55))
            d.line((43,y+2,85,y+2),fill=color,width=3)
            d.line((43,y+5,85,y+5),fill=(115,103,87),width=1)
def build(src,dst):
    output=[]
    for name,ribbon,pendant in NAMES:
        fabric=Image.open(src/(ribbon+"_hd.png")).convert("RGBA")
        medal=Image.open(src/(pendant+"_hd.png")).convert("RGBA")
        if fabric.size!=(128,256) or medal.size!=(128,256) or \
           fabric.getchannel("A").getextrema()!=(255,255) or \
           medal.getchannel("A").getextrema()!=(255,255):
            raise ValueError(name)
        c=cut(medal);f=cut(fabric)
        band=fabric.crop((0,0,128,f+1)).resize((128,c+1),Image.Resampling.LANCZOS)
        medal.paste(band,(0,0))
        icon(medal,name)
        img=medal.tobytes();data=b"P7\n128 256\n255\n"+img
        if len(data)!=131087:raise AssertionError(name)
        for suffix in ("","_l"):
            (dst/(name+"_hd"+suffix+".ppm")).write_bytes(data)
        medal.save(dst/(name+"_hd.png"),optimize=True)
        output.append(name)
    return output
