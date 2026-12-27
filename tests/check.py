"""Local-only M3 checks. Accepts optional first-segment protobuf files."""
from pathlib import Path
import hashlib,os,sys,subprocess,tempfile,zipfile
root=Path(__file__).resolve().parent.parent
os.chdir(root)
sys.path.insert(0,str(root/'tools'))
from stage_ota import stage

if not __debug__:raise SystemExit('Assertions required')
bar=root/'build/M3/BiliBerry10-1.0.0.1-M3.bar'
note='较内测0.9.0.1 升级兼容、播放恢复与账号隔离'
with tempfile.TemporaryDirectory(dir=root/'build') as d:
    dest=Path(d)
    staged=stage(bar,dest,note)
    meta=dest/'latest.txt'
    lines=meta.read_text().splitlines()
    assert lines[:3]==['BiliBerry10/1','app.biliberry.passportlab','1.0.0.1']
    assert lines[5]==note and staged.name=='BiliBerry10-1.0.0.1.bar'
    def valid(b):
        return b.startswith(b'PK\x03\x04') and len(b)==int(lines[3]) and hashlib.sha256(b).hexdigest()==lines[4]
    blob=staged.read_bytes()
    assert valid(blob) and not valid(blob[:-1]) and not valid(blob[:-1]+bytes([blob[-1]^1]))
    for bad in ('','a\nb','字'*49):
        try:stage(bar,dest,bad)
        except ValueError:pass
        else:raise AssertionError('Bad note accepted')
    with zipfile.ZipFile(bar) as z:
        app=z.read('native/BiliBerry10')
        assert b'raw.githubusercontent.com/ZhouYou528/BiliBerry10/ota/' in app
        assert b'com.tbbx.barinstaller.pps.openbar' in app and b'application/vnd.blackberry.bar' in app
        assert b'1.0.0.1' in app
        assert b'isrg-root-x1.crt' in app
        assert b'TranslateTransition' in app and b'setStatusInterval' in app
        assert b'ignoreSslErrors' not in app
        assert all(item in app for item in [b'EVP_aes_256_gcm',b'PKCS5_PBKDF2_HMAC',b'QrCodeView',b'passport.bilibili.com'])
        assert b'sslErrorsIgnored' not in app
        assert b'libcurl.so.2' in app and b'ECDHE-RSA-AES128-GCM-SHA256' in app
    print('PASS staged BAR, SHA-256, size, corruption, update text and BB10 target',flush=True)
    exe=dest/'host'
    subprocess.run(['clang++','-std=c++98','-Isrc','-O1','-fsanitize=address,undefined',
                    'tests/host.cpp','-lz','-o',exe],check=True)
    subprocess.run([exe,meta,*sys.argv[1:]],check=True)

    net=dest/'github'
    subprocess.run(['clang++','-std=c++98','-Wno-deprecated-declarations','-DAPP_VERSION="1.0.0.1"',
                    '-Isrc','tests/github.cpp','-lcurl','-o',net],check=True)
    subprocess.run([net],check=True)
