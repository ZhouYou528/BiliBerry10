"""Offline package, ABI, upgrade and AV checks. No claim of device execution."""
from build import root,tools,reader,lib,usr,qt
from pathlib import Path
from subprocess import check_output
import array, base64, hashlib, re, zipfile, sys
if not __debug__: raise SystemExit('Assertions required')
def elf_symbols(path,imported):
    symbols=set()
    for line in check_output([reader,'--dyn-syms','-W',path],text=True).splitlines():
        # BB10 libc labels its indirect functions (e.g. strcmp) as OS-specific.
        f=line.replace('<OS specific>: 10','IFUNC').split()
        if len(f)<8 or f[4] not in ('WEAK','GLOBAL'):continue
        if imported and f[4]=='WEAK':continue
        if (f[6]=='UND')==imported:symbols.add(f[7].split('@')[0])
    return symbols
def verify(which):
    out=Path('build')/which
    version={'A':'0.1.0.1','B':'0.1.0.2','M3':'0.4.1.1'}[which]
    bar=out/('BiliBerry10-'+version+'-'+which+'.bar')
    with zipfile.ZipFile(bar) as z:
        assert z.testzip() is None
        s=z.read('META-INF/MANIFEST.MF').decode().replace('\r','')
        m=dict(re.findall(r'^([\w-]+): (.+)$',s,re.M))
        entries=re.findall(r'Archive-Asset-Name: (.+)\nArchive-Asset-SHA-512-Digest: (.+)',s)
        files={'native/BiliBerry10','native/bar-descriptor.xml','native/assets/icon.png','native/assets/.assets.index'}
        if which!='A':files.add('native/assets/beat.mp4')
        if which=='M3':
            import ssl
            files.add('native/assets/isrg-root-x1.crt')
            pem=z.read('native/assets/isrg-root-x1.crt').decode('ascii')
            assert hashlib.sha256(ssl.PEM_cert_to_DER_cert(pem)).hexdigest()=='96bcec06264976f37460779acf28c5a7cfe8a3c0aae11a8ffcee05c0bddf08c6'
        assert files==set(p for p,d in entries)
        assert sorted(files|{'META-INF/MANIFEST.MF'})==sorted(z.namelist())
        for p,d in entries:
            digest=base64.urlsafe_b64encode(hashlib.sha512(z.read(p)).digest()).decode().strip('=')
            assert digest==d, p
        assert m['Package-Architecture']=='armle-v7' and m['Entry-Point-Type']=='Qnx/Elf'
        assert m['Entry-Point-System-Actions']=='run_native' and m['Application-Development-Mode']=='true'
        permissions=set(re.findall('access_[a-z_]+',m.get('Entry-Point-User-Actions','')))
        assert permissions=={'A':set(),'B':{'access_internet'},'M3':{'access_internet','access_shared'}}[which]
        assert z.read('native/BiliBerry10')==(out/'BiliBerry10').read_bytes()
        if which!='A':assert z.read('native/assets/beat.mp4')==Path('assets/beat.mp4').read_bytes()
        if which=='M3':assert b'<autoOrients>true</autoOrients>' in z.read('native/bar-descriptor.xml')
    report=check_output([reader,'-d','-h','-l','-W',out/'BiliBerry10'],text=True)
    assert all(t in report for t in ('ELF32','ARM','/usr/lib/ldqnx.so.2','soft-float ABI','libbbcascades.so.1'))
    assert 'TEXTREL' not in report
    imports=elf_symbols(out/'BiliBerry10',True)
    avail=set()
    for name in re.findall(r'\(NEEDED\).*?\[(.+?)\]',report):
        candidates=[d/name for d in (lib,usr,qt) if (d/name).exists()]
        assert candidates,name
        avail.update(elf_symbols(candidates[0],False))
    assert not imports-avail,imports-avail
    print('PASS',which,len(files),'asset digests,',len(imports),'imports resolved against SDK')
    return m
a,b,c=map(verify,['A','B','M3'])
assert all(a[k]==b[k]==c[k] for k in ('Package-Id','Package-Author-Id','Package-Name','Application-Id'))
assert (a['Package-Version'],b['Package-Version'],c['Package-Version'])==('0.1.0.1','0.1.0.2','0.4.1.1')
print('PASS same app and author identity, increasing version')
ff=next((root.parent/'toolchain/media/imageio_ffmpeg/binaries').glob('ffmpeg-macos-*'))
def decode(*params):
    return check_output([ff,'-v','error','-xerror','-i','assets/beat.mp4',*params,'pipe:1'])
pcm=array.array('h',decode('-vn','-ac','1','-ar','44100','-f','s16le'))
if sys.byteorder!='little':pcm.byteswap()
assert 440000<len(pcm)<443000
starts=[]
active=False
for i in range(0,len(pcm),441):
    on=max(map(abs,pcm[i:i+441]))>1500
    if on and not active:starts.append(i/44100)
    active=on
# Sample the top of the pulse disc, clear of the central digits and GO/OK text.
frames=decode('-an','-vf','crop=4:4:320:120','-pix_fmt','gray','-f','rawvideo')
assert len(frames)==250*16
lit=[i for i in range(250) if frames[i*16]>140]
assert len(starts)==4 and lit==[25*s+i for s in [1,3,5,7] for i in range(5)],(starts,lit)
assert all(abs(starts[i]-lit[5*i]/25)<0.04 for i in range(4))
print('PASS decoded 250 frames and 4 synchronized signals at',starts)
