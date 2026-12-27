"""Build and inspect a native Passport test BAR with the local 10.3.1 SDK."""
from pathlib import Path
from subprocess import run, check_output
import sys, os, re, shutil, zipfile, hashlib
root=Path(__file__).resolve().parent
os.chdir(root)
tools=(root.parent/'bb10-tools').resolve()
target=tools/'sdk/target_10_3_1_995'
sdk=target/'qnx6'
host=tools/'sdk/host_10_3_1_12/win32/x86/usr'
ld=tools/'bin-build/ld/ld-new'
reader=tools/'bin-build/binutils/readelf'
moc=tools/'qt-4.8.7/bin/moc'
lib=sdk/'armle-v7/lib'
usr=sdk/'armle-v7/usr/lib'
qt=usr/'qt4/lib'
inc=sdk/'usr/include'
libgcc=host/'lib/gcc/arm-unknown-nto-qnx8.0.0eabi/4.6.3/libgcc.a'
os.environ['PATH']=str(root.parent/'toolchain/jdk8/Contents/Home/bin')+':'+os.environ['PATH']

def execute(*args, cwd=root):
    run(list(map(str,args)),check=True,cwd=cwd)

def build(which):
    assert which in ('A','B','M3')
    online=which=='M3'
    media=which!='A'
    out=root/'build'/which
    assets=out/'assets'
    assets.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(root/'assets/icon.png',assets/'icon.png')
    if media:
        shutil.copyfile(root/'assets/beat.mp4',assets/'beat.mp4')
    version='0.9.0' if online else '0.1.0'
    build_id=2 if which=='B' else 1
    package='BiliBerry10-'+version+'.'+str(build_id)+'-'+which+'.bar'
    descriptor=(root/'bar-descriptor.xml').read_text().replace('@BUILD@',str(build_id)).replace('@VERSION@',version)
    descriptor=descriptor.replace('@MEDIA@','<asset path="assets/beat.mp4">assets/beat.mp4</asset>' if media else '')
    descriptor=descriptor.replace('@NET@','<permission>access_internet</permission>' if media else '')
    if online:
        cert='isrg-root-x1.crt'
        shutil.copyfile(root/'assets'/cert,assets/cert)
        descriptor=descriptor.replace('</qnx>','    <asset path="assets/isrg-root-x1.crt">assets/isrg-root-x1.crt</asset>\n</qnx>')
        descriptor=descriptor.replace('<autoOrients>false','<autoOrients>true')
        descriptor=descriptor.replace('</qnx>','    <permission>access_shared</permission>\n</qnx>')
    (out/'bar-descriptor.xml').write_text(descriptor)
    opts=['--target=armv7-none-eabi','-fPIC','-marm','-mcpu=cortex-a9','-mfpu=vfpv3-d16',
          '-mfloat-abi=softfp','-mno-unaligned-access','-D__ARM__','-Wno-pragma-pack',
          '-fstack-protector','-nostdinc','-D__QNX__','-D__QNXNTO__','-D__unix__',
          '-D__unix','-D__LITTLEENDIAN__','-D_QNX_SOURCE','-std=gnu++98','-fno-exceptions',
          '-fno-rtti','-DQT_NO_EXCEPTIONS','-DQT_NO_DEBUG','-Os','-Wall','-Wextra',
          '-DMEDIA_TEST='+str(int(media)),'-I'+str(root/'src')]
    resource=Path(check_output(['clang','-print-resource-dir'],text=True).strip())
    for path in (resource/'include',target/'target-override/usr/include',inc/'cpp',inc/'cpp/c',inc,
                 inc/'qt4',inc/'qt4/QtCore',inc/'qt4/QtNetwork',inc/'qt4/QtDeclarative'):
        opts+=['-isystem',path]
    units=['Player','Engine','Catalog','Stream','Updater','Browser','Caption','Account','Community','Downloads','Preferences','Diagnostics'] if online else ['Probe']
    opts+=['-DBB10_TEST_FEED='+('0' if os.environ.get('BILIBERRY_CHANNEL')=='stable' else '1')]
    opts+=['-DAPP_VERSION="'+version+'.'+str(build_id)+'"']
    sources=[root/'src'/(unit+'.cpp') for unit in units] if online else [root/'src/main.cpp']
    if online:sources.extend([root/'src/ArmRuntime.cpp',root/'src/Discovery.cpp'])
    if which=='B':sources.append(root/'src/Media.cpp')
    for unit in units:
        generated=out/('moc_'+unit+'.cpp')
        execute(moc,'-DMEDIA_TEST='+str(int(media)),root/'src'/(unit+'.h'),'-o',generated)
        sources.append(generated)
    objs=[]
    for src in sources:
        obj=out/(src.stem+'.o')
        flags=['-fno-builtin'] if src.stem=='ArmRuntime' else []
        execute('clang++',*opts,*flags,'-c',src,'-o',obj)
        objs.append(obj)
    libraries=['-lbbcascades','-lbbdevice','-lbbplatform','-lbb']
    if online:libraries+=['-lcrypto','-lbbcascadesmultimedia']
    if media:
        libraries+=['-lbbmultimedia','-lbbdata','-lQtNetwork','-lsocket']
    if online:libraries+=['-lbbsystem','-lcrypto','-lcurl','-lz']
    paths=[]
    for d in [lib,lib/'gcc/4.6.3',usr,qt]:
        paths.extend(['-rpath-link',d,'-L'+str(d)])
    exe=out/'BiliBerry10'
    execute(ld,'-m','armnto','--dynamic-linker','/usr/lib/ldqnx.so.2','--hash-style=sysv',
            '-z','noexecstack','-s',*paths,'-o',exe,lib/'crt1.o',lib/'crti.o',*objs,*libraries,
            '-lQtCore','-lcpp','-lm','-lbps','-lc',libgcc,lib/'crtn.o')
    report=check_output([reader,'-h','-l','-d','-A','-W',exe],text=True)
    (out/'elf.txt').write_text(report)
    assert 'ELF32' in report and 'ARM' in report and '/usr/lib/ldqnx.so.2' in report
    assert 'libbbcascades.so' in report and ('libbbmultimedia.so' in report)==media
    execute('sh',host/'bin/blackberry-nativepackager','-devMode','-package',package,
            'bar-descriptor.xml','-configuration','Device-Debug',cwd=out)
    with zipfile.ZipFile(out/package) as z:
        assert z.testzip() is None
        assert z.read('native/BiliBerry10')==exe.read_bytes()
        assert ('native/assets/beat.mp4' in z.namelist())==media
        manifest=z.read('META-INF/MANIFEST.MF').decode().replace('\r\n','\n')
        (out/'manifest.txt').write_text(manifest)
        print(package,hashlib.sha256((out/package).read_bytes()).hexdigest())

if __name__=='__main__':
    for stage in sys.argv[1:] or ['A','B','M3']:
        build(stage)
