"""Offline source-parser and BAR compatibility check against a local OTA checkout."""
from pathlib import Path
from subprocess import check_output, run
import hashlib, re, sys, tempfile, zipfile

if not __debug__: raise SystemExit('Assertions required')
root=Path(__file__).resolve().parents[1]
def git(*args):
    return check_output(['git',*args],cwd=root)
def package(path):
    with zipfile.ZipFile(path) as z:
        assert not z.testzip()
        fields=dict(re.findall(r'^([\w-]+): (.+)$',z.read('META-INF/MANIFEST.MF').decode().replace('\r',''),re.M))
        return fields['Package-Version'],tuple(fields[k] for k in
            ('Package-Id','Package-Author-Id','Application-Id','Package-Name','Package-Architecture'))
def numbers(v):
    return tuple(int(d) for d in v.split('.'))
def check(ota,meta):
    data=meta.read_bytes()
    _,_,version,size,sha,note=data.decode().splitlines()
    assert len(note.encode('utf-16-le'))//2<=48
    bar=meta.parent/('v'+version)/('BiliBerry10-'+version+'.bar')
    package_version,identity=package(bar)
    assert package_version==version and int(size)==bar.stat().st_size and hashlib.sha256(bar.read_bytes()).hexdigest()==sha
    previous={}
    for commit in git('log','--format=%H','--','build.py').decode().split():
        config=git('show',commit+':build.py').decode()
        v=re.search(r"version='([\d.]+)' if online",config)
        if v:
            n=re.search(r'build_id=(\d+) if (?:which==.M3.|online)',config)
            previous.setdefault(v[1]+'.'+(n[1] if n else '2' if "build_id=1 if which=='A' else 2" in config else '1'),commit)
    count=0
    with tempfile.TemporaryDirectory() as d:
        folder=Path(d)
        for old in sorted(ota.glob('v*/BiliBerry10-*.bar')):
            prior,old_identity=package(old)
            if numbers(prior)>=numbers(version):continue
            assert identity==old_identity,prior
            commit=previous[prior]
            for header in ('UpdateInfo.h','Wire.h'):
                (folder/header).write_bytes(git('show',commit+':src/'+header))
            (folder/'reader.cpp').write_text('''
#include "UpdateInfo.h"
#include <stdio.h>
#include <assert.h>
int main(int argc,char **argv){
    char b[513];int n=fread(b,1,sizeof b,stdin);ota::Version installed;ota::Info info;
    assert(installed.parse(argv[1])&&info.parse(b,n)&&info.next.compare(installed)>0);
    assert(!strcmp(argv[2],info.version)&&!strcmp(argv[3],info.hash)&&!strcmp(argv[4],info.note));
    printf("%d",info.bytes);
}
''')
            run(['clang++','-std=c++98','reader.cpp','-o','reader'],cwd=d,check=True)
            assert check_output(['./reader',prior,version,sha,note],cwd=d,input=data).decode()==size
            print('PASS',prior,'->',version,commit[:8])
            count+=1
    assert count>0
    print('PASS',count,'prior BAR identities, source readers, version order, sizes, hashes and notes')
if __name__=='__main__':
    check(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve())
