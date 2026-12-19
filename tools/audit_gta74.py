"""Run locally: python audit_gta74.py /path/to/GTA74.apks
No game bytes are uploaded or modified. Standard library only.
"""
import sys, zipfile, io, struct, hashlib, json
def inspect(z, label):
    for n in z.namelist():
        if n.endswith('.apk'):
            with zipfile.ZipFile(io.BytesIO(z.read(n))) as sub:
                yield from inspect(sub, label+'/'+n)
        elif n.endswith('.so'):
            b=z.read(n)
            if b[:4]!=b'\x7fELF': continue
            yield dict(path=label+'/'+n, elf_class=b[4], machine=int.from_bytes(b[18:20], 'little' if b[5]==1 else 'big'), sha256=hashlib.sha256(b).hexdigest(), size=len(b), markers=[s.decode() for s in (b'libGame.so',b'libmodloader.so',b'libAML.so',b'eglSwapBuffers',b'glShaderSource',b'glLinkProgram',b'CWeather',b'CShadows',b'RwCamera') if s in b])
if __name__=='__main__':
    with zipfile.ZipFile(sys.argv[1]) as z:
        print(json.dumps(list(inspect(z,'package')),indent=2))
