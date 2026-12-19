import argparse, zipfile, json, re, hashlib, os, shutil
from pathlib import Path, PurePosixPath

def digest(z, name):
    h = hashlib.sha256()
    with z.open(name) as f:
        for chunk in iter(lambda: f.read(1024*1024), b""):
            h.update(chunk)
    return h.hexdigest()

def index(z):
    out = {}
    for n in z.namelist():
        k = n.lower()
        if k in out:
            raise ValueError("Duplicate archive path: "+n)
        out[k] = n
    return out

def eligible(n):
    p = PurePosixPath(n.lower())
    if any(re.search(r"voice|wardrobe|clothes|vehicle|menu|plugin|cleo|script|player|quickgta", x) for x in p.parts):
        return False
    return p.suffix in {".png", ".dds", ".tga"} and bool(re.fullmatch(r"(rain|water|puddle|ripple|splash|foam|wake|wetroad|roadwet|cloud|shadow)[a-z0-9_-]*", p.stem))

def signature(z,n):
    with z.open(n) as f:
        b=f.read(128)
    ext=PurePosixPath(n.lower()).suffix
    if ext==".png" and b[:8]==b"\x89PNG\r\n\x1a\n" and b[12:16]==b"IHDR":
        return (ext,b[24:29])
    if ext==".dds" and b[:4]==b"DDS " and len(b)>=128 and b[4:8]==b"\x7c\x00\x00\x00":
        if b[84:88]==b"DX10": return None
        return (ext,b[80:108],b[112:116])
    if ext==".tga" and len(b)>=18 and b[2] in (2,10):
        return (ext,b[1:3],b[16:18])
    return None

def main():
    p=argparse.ArgumentParser()
    p.add_argument("base")
    p.add_argument("donor")
    p.add_argument("--output")
    p.add_argument("--approve", action="append", default=[], help="Exact base archive path approved as an original graphics asset")
    a=p.parse_args()
    if a.output and (Path(a.output).exists() or Path(a.output).resolve() in {Path(a.base).resolve(),Path(a.donor).resolve()}):
        raise ValueError("Output must be a new file")
    with zipfile.ZipFile(a.base) as b, zipfile.ZipFile(a.donor) as d:
        for z in (b,d):
            bad=z.testzip()
            if bad: raise ValueError("CRC failure: "+bad)
        bi,di=index(b),index(d)
        if any(n.endswith((".apk",".apks")) for n in bi):
            raise ValueError("Use the inner asset archive, not the split APK bundle")
        candidates={}
        for k,n in bi.items():
            if k in di and eligible(n):
                s=signature(b,n)
                if s is not None and s==signature(d,di[k]) and digest(b,n)!=digest(d,di[k]):
                    candidates[n]=di[k]
        approved=set(a.approve)
        if approved-set(candidates): raise ValueError("Unverified approval: "+str(sorted(approved-set(candidates))))
        print(json.dumps({"candidates":candidates,"approved":sorted(approved),"mode":"merge" if a.output else "audit"},indent=2))
        if not a.output: return
        if not approved: raise ValueError("No approved replacements")
        tmp=a.output+".partial"
        try:
            with open(tmp,"xb") as raw:
                with zipfile.ZipFile(raw,"w",allowZip64=True) as o:
                    for info in b.infolist():
                        source=d if info.filename in approved else b
                        name=candidates[info.filename] if info.filename in approved else info.filename
                        with source.open(name) as src,o.open(info,"w",force_zip64=info.file_size>=2**31) as dst:
                            shutil.copyfileobj(src,dst,1024*1024)
            with zipfile.ZipFile(tmp) as o:
                if o.testzip() or o.namelist()!=b.namelist(): raise ValueError("Output integrity failure")
                for n in b.namelist():
                    source=d if n in approved else b
                    if digest(o,n)!=digest(source,candidates[n] if n in approved else n):
                        raise ValueError("Payload mismatch: "+n)
            os.rename(tmp,a.output)
        except Exception:
            if os.path.exists(tmp): os.unlink(tmp)
            raise
        print("VERIFIED ASSET ARCHIVE",a.output)
if __name__=="__main__":
    main()
