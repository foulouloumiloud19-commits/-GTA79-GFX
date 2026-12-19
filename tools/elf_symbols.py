import sys,json,struct,zipfile,io,hashlib
def audit(b):
    if b[:6]!=b'\x7fELF\x02\x01': raise ValueError('Expected ELF64 little endian')
    h=struct.unpack_from('<16sHHIQQQIHHHHHH',b)
    off,ent,num=h[6],h[11],h[12]
    sections=[struct.unpack_from('<IIQQQQIIQQ',b,off+i*ent) for i in range(num)]
    def data(s): return b[s[4]:s[4]+s[5]]
    def string(t,i): return t[i:t.find(b'\0',i)].decode('utf8','replace') if i<len(t) else ''
    imports=[]; exports=[]; needed=[]
    for s in sections:
        if s[1] not in (6,11): continue
        t=data(sections[s[6]])
        if s[1]==11:
            for i in range(s[4],s[4]+s[5],s[9] or 24):
                name,info,other,idx,val,size=struct.unpack_from('<IBBHQQ',b,i)
                n=string(t,name)
                if n: (imports if idx==0 else exports).append(n)
        else:
            for i in range(s[4],s[4]+s[5],16):
                tag,val=struct.unpack_from('<qQ',b,i)
                if tag==1: needed.append(string(t,val))
    return dict(machine=h[2],sha256=hashlib.sha256(b).hexdigest(),needed=needed,imports=sorted(set(imports)),exports=sorted(set(exports)),section_count=num)
def scan(z):
    for n in z.namelist():
        if n.endswith('.apk'):
            with zipfile.ZipFile(io.BytesIO(z.read(n))) as sub: yield from scan(sub)
        elif n.endswith('.so') and 'arm64' in n:
            try: yield dict(path=n,**audit(z.read(n)))
            except (ValueError,struct.error,IndexError) as e: yield dict(path=n,error=str(e))
if __name__=='__main__':
    with zipfile.ZipFile(sys.argv[1]) as z: result=list(scan(z))
    with open('GTA79_SYMBOLS.json','w') as f: json.dump(result,f,indent=2)
    print('GTA79_SYMBOLS.json',len(result),'libraries; no APK modifications')
