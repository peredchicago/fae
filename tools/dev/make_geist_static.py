# Static Geist 400 / 500 / 600 from the variable Geist.ttf (GDI edit fields and custom DirectWrite collections pick a
# weight by file). Needs fontTools:  py -3.10 tools/dev/make_geist_static.py
from pathlib import Path
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
root = Path(__file__).resolve().parents[2] / "assets" / "fonts"
for name, weight in (("Regular", 400), ("Medium", 500), ("SemiBold", 600)):
    f = instantiateVariableFont(TTFont(root / "Geist.ttf"), {"wght": weight}, inplace=False)
    n = f["name"]
    for i in (16, 17, 21, 22, 25):
        n.removeNames(nameID=i)
    regular = weight == 400
    for i, v in ((1, "Geist" if regular else f"Geist {name}"), (2, "Regular"), (3, f"Fae;Geist-{name}"), (4, f"Geist {name}"), (6, f"Geist-{name}")):
        n.setName(v, i, 3, 1, 0x409)
    if not regular:
        n.setName("Geist", 16, 3, 1, 0x409); n.setName(name, 17, 3, 1, 0x409)
    f["OS/2"].usWeightClass = weight
    for t in ("STAT", "avar"):
        if t in f: del f[t]
    f.save(root / f"Geist-{name}.ttf")
    print(name, (root / f"Geist-{name}.ttf").stat().st_size, len(f.getGlyphOrder()), [x.FeatureTag for x in f["GSUB"].table.FeatureList.FeatureRecord if x.FeatureTag in ("tnum", "cv01")][:2])
