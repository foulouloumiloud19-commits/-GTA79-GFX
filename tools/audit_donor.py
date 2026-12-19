import argparse, zipfile, json, re
p=argparse.ArgumentParser()
p.add_argument("base")
p.add_argument("donor")
a=p.parse_args()
def manifest(z):
    bad=z.testzip()
    if bad: raise ValueError("CRC failure: "+bad)
    names=z.namelist()
    def read(suffix):
        matches=[n for n in names if n.lower().endswith(suffix)]
        if len(matches)!=1: raise ValueError("Ambiguous or missing "+suffix)
        return z.read(matches[0]).decode("latin1")
    txd=read("/txd.txt")
    fx=read("/effects.fxp")
    weather=read("/timecyc.dat")
    return {"texture_candidates":[l.strip() for l in txd.splitlines() if re.search(r"rain|water|puddle|ripple|splash|foam|wake",l,re.I)],"effect_candidates":[l.strip() for l in fx.splitlines() if re.search(r"rain|water|puddle|ripple|splash|foam|wake",l,re.I)],"weather_column_counts":sorted({len(l.split()) for l in weather.splitlines() if re.match(r"^\s*[-+]?\d",l)})}
with zipfile.ZipFile(a.base) as b, zipfile.ZipFile(a.donor) as d:
    print(json.dumps({"base":manifest(b),"donor":manifest(d),"mode":"audit only; no replacement or upload"},indent=2))
