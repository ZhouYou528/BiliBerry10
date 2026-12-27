"""Prepare files locally only. Never publish a branch or a release."""
from pathlib import Path
import argparse, hashlib, re, zipfile, base64

MAX_BYTES=16*1024*1024
def stage(bar, dest, note):
    if not (0 < len(note.encode('utf-16-le'))//2 <= 48) or any(ord(c)<32 for c in note):
        raise ValueError('Expected one update line up to 48 UTF-16 units')
    blob=bar.read_bytes()
    if not 1024<=len(blob)<=MAX_BYTES:raise ValueError('BAR size')
    with zipfile.ZipFile(bar) as z:
        manifest=z.read('META-INF/MANIFEST.MF').decode().replace('\r','')
        fields=dict(re.findall(r'^([\w-]+): (.+)$',manifest,re.M))
        version=fields['Package-Version']
        if not re.fullmatch(r'(?:0|[1-9][0-9]{0,4})(?:\.(?:0|[1-9][0-9]{0,4})){3}',version) or max(map(int,version.split('.')))>65535:
            raise ValueError('Invalid four-part version')
        identity={'Package-Name':'app.biliberry.passportlab','Package-Id':'testDev_passportlaba7aa55d2',
                  'Application-Id':'testDev_passportlaba7aa55d2','Package-Author-Id':'testQmlsaUJlcnJ5IExhYiAgICA',
                  'Application-Version':version,'Entry-Point-Type':'Qnx/Elf','Package-Architecture':'armle-v7',
                  'Entry-Point-System-Actions':'run_native','Application-Development-Mode':'true'}
        if not all(fields.get(k)==v for k,v in identity.items()):raise ValueError('Unexpected BAR identity')
        entries=re.findall(r'Archive-Asset-Name: (.+)\nArchive-Asset-SHA-512-Digest: (.+)',manifest)
        if sorted(z.namelist())!=sorted(['META-INF/MANIFEST.MF']+[k for k,_ in entries]):raise ValueError('File set')
        for path,digest in entries:
            if base64.urlsafe_b64encode(hashlib.sha512(z.read(path)).digest()).decode().strip('=')!=digest:
                raise ValueError('Failed asset integrity check')
    target=dest/('v'+version)/('BiliBerry10-'+version+'.bar')
    target.parent.mkdir(parents=True,exist_ok=True)
    if target.exists() and target.read_bytes()!=blob:raise ValueError('Existing BAR differs. Do not replace published builds.')
    target.write_bytes(blob)
    manifest='\n'.join(['BiliBerry10/1',identity['Package-Name'],version,str(len(blob)),hashlib.sha256(blob).hexdigest(),note,''])
    (dest/'latest.txt').write_bytes(manifest.encode('utf8'))
    return target

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('bar',type=Path)
    parser.add_argument('note')
    parser.add_argument('--dest',type=Path,default=Path('build/ota'))
    args=parser.parse_args()
    print(stage(args.bar,args.dest,args.note))
