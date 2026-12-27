"""Run the real Qt discovery model on public guest responses, on the macOS build host."""
from pathlib import Path
from urllib.parse import quote
import argparse, json, os, subprocess
root=Path(__file__).resolve().parents[1]
os.chdir(root)
here=root/'build/guest'
qt=root.parent/'bb10-tools/qt-4.8.7'
args=argparse.ArgumentParser()
args.add_argument('--fetch',action='store_true',help='refresh public JSON snapshots (no account required)')
options=args.parse_args()
if options.fetch:
    here.mkdir(parents=True,exist_ok=True)
    curl=['curl','-fsS','--compressed','--max-time','16','--max-filesize','2097152',
          '-A','BiliBerry/1.8.1','-e','https://www.bilibili.com/']
    cookies=subprocess.check_output(curl+['-c','-','-o',os.devnull,'https://www.bilibili.com/'])
    routes={
        'hot':'web-interface/popular?pn=1&ps=18',
        'rank':'web-interface/ranking/v2?rid=0&type=all',
        'trends':'web-interface/search/square?limit=10',
        'zone':'web-interface/newlist?rid=188&pn=1&ps=18',
        'search':'web-interface/search/type?search_type=video&page=1&page_size=20&keyword=BlackBerry',
        'search2':'web-interface/search/type?search_type=video&page=1&page_size=20&keyword='+quote('黑莓')+'&order=click',
        'user':'web-interface/search/type?search_type=bili_user&page=1&page_size=20&keyword=BlackBerry',
        'comments':'v2/reply?type=1&sort=2&pn=1&ps=10&oid=117856385699722',
        'thread':'v2/reply/reply?type=1&pn=1&ps=10&oid=117856385699722&root=324370330321',
        'more':'web-interface/popular?pn=2&ps=18',
        'view':'web-interface/view?bvid=BV1b7411N7P2',
        'related':'web-interface/archive/related?bvid=BV1b7411N7P2',
        'space':'web-interface/card?mid=946974&photo=0',
        'uploads':'space/arc/search?mid=946974&order=pubdate&pn=1&ps=18',
        'library':'polymer/web-space/seasons_series_list?mid=946974&page_num=1&page_size=18',
        'season':'polymer/web-space/seasons_archives_list?mid=946974&season_id=2046621&page_num=1&page_size=18'}
    for name,path in routes.items():
        body=subprocess.check_output(curl+['-b','-','https://api.bilibili.com/x/'+path],input=cookies)
        if json.loads(body)['code']!=0:raise SystemExit('Unavailable sample '+name)
        (here/(name+'.json')).write_bytes(body)
if not (here/'hot.json').exists():raise SystemExit('Run with --fetch to collect guest samples first')
# Use the Qt 4 host objects already built for moc. Never link the ARM SDK into the host test.
line=next(s for s in (qt/'Makefile.moc').read_text().splitlines() if '@clang++' in s)
defs=[s for s in line.split() if s.startswith('-D') and s not in
      ('-DQT_NO_CAST_FROM_ASCII','-DQT_NO_CAST_TO_ASCII','-DNDEBUG')]
subprocess.run(['clang++','-w','-std=c++17','-DQT_NO_KEYWORDS',*defs,'-Isrc','-I'+str(qt/'include'),
    '-I'+str(qt/'include/QtCore'),'tests/discovery.mm','src/Discovery.cpp',*sorted(qt.glob('q*.o')),
    '-framework','Foundation','-lz','-o','build/testdiscovery'],check=True)
subprocess.run(['build/testdiscovery',here],check=True)
