"""Synthetic data only. Exercise the app vault against the host OpenSSL library."""
from pathlib import Path
import sys,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
qt=root.parent/'bb10-tools/qt-4.8.7'
inc=root.parent/'bb10-tools/sdk/target_10_3_1_995/qnx6/usr/include/openssl'
lib=Path(sys.base_prefix)/'lib'
flags=next(l for l in (qt/'Makefile.moc').read_text().splitlines() if '@clang++' in l)
defs=[s for s in flags.split() if s.startswith('-D') and s not in
      ('-DQT_NO_CAST_FROM_ASCII','-DQT_NO_CAST_TO_ASCII','-DNDEBUG')]
with tempfile.TemporaryDirectory() as d:
    folder=Path(d)
    (folder/'sys').mkdir()
    (folder/'sys/srcversion.h').write_text('#define __SRCVERSION(x)\n')
    (folder/'openssl').symlink_to(inc,target_is_directory=True)
    (folder/'test.cpp').write_text(r'''
#include "Vault.h"
#include <assert.h>
int main(){
    QByteArray input("test-only-data\nnot-a-session\nmock"),password("local test phrase");
    QByteArray sealed=vault::transform(true,input,password);
    assert(!sealed.contains(input)&&sealed.size()==input.size()+44);
    assert(vault::transform(false,sealed,password)==input);
    assert(vault::transform(false,sealed,"different test phrase").isEmpty());
    assert(vault::transform(false,sealed.left(33),password).isEmpty());
    assert(vault::transform(true,input,"short").isEmpty());
    sealed[30]=char(sealed.at(30)^1);
    assert(vault::transform(false,sealed,password).isEmpty());
}
''')
    subprocess.run(['clang++','-w','-std=c++17','-DQT_NO_KEYWORDS',*defs,'-I'+d,'-I'+str(root/'src'),'-I'+str(qt/'include'),
        '-I'+str(qt/'include/QtCore'),'test.cpp',*sorted(qt.glob('q*.o')),'-framework','Foundation','-lz',
        str(lib/'libcrypto.dylib'),'-Wl,-rpath,'+str(lib),'-o','test'],cwd=d,check=True)
    subprocess.run(['./test'],cwd=d,check=True)
    print('PASS synthetic login vault round trip, wrong password, short input, corrupted record')
