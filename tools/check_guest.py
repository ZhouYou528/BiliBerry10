"""Opt-in smoke check. Fetch public metadata, MP4 header bytes and one DM segment only."""
import gzip, json, re, subprocess, sys
from pathlib import Path
from urllib.parse import urlsplit

def fetch(url, span=None):
    json_api=url.startswith(api) and 'seg.so' not in url
    args=['curl','-fsS','--max-time','18','-H','User-Agent: BiliBerry/1.8.1',
          '-H','Referer: https://www.bilibili.com/video/'+bv+'/', '-H','Accept-Encoding: '+('gzip' if json_api else 'identity')]
    if span:
        args+=['--range',span,'--max-filesize','65536','--write-out','%{response_code}']
    p=subprocess.run(args+[url],capture_output=True)
    if p.returncode: raise RuntimeError('curl %d'%p.returncode)
    if json_api and p.stdout.startswith(b'\x1f\x8b'):
        body=gzip.decompress(p.stdout)
        print('gzip JSON',len(p.stdout),'/',len(body),'bytes')
        return body
    return p.stdout

api='https://api.bilibili.com/x/'
def data(path):
    root=json.loads(fetch(api+path))
    if root.get('code')!=0: raise RuntimeError('API '+str(root.get('code')))
    return root['data']

for spec in sys.argv[1:]:
    bv,part=spec.split('/')
    assert re.fullmatch('BV[A-Za-z0-9]{10}',bv) and re.fullmatch('[1-9][0-9]{0,3}',part)
    try:
        page=data('web-interface/view?bvid='+bv)['pages'][int(part)-1]
        cid=str(int(page['cid']))
        info=data('player/playurl?bvid='+bv+'&cid='+cid+'&qn=16&fnval=1&fnver=0&fourk=0')
        assert info['format']=='mp4' and len(info['durl'])==1 and not info.get('is_preview')
        item=info['durl'][0]
        url=item['url']
        u=urlsplit(url)
        assert u.scheme=='https' and re.fullmatch(r'upos-[a-z0-9-]+\.bilivideo\.com|upos-hz-mirrorakam\.akamaized\.net',u.netloc)
        print(spec, page['duration'], 's, qn',info['quality'],'codec',info['video_codecid'],'bytes',item['size'],flush=True)
        h=fetch(url,'0-65535')
        assert len(h)==65539 and h[-3:]==b'206' and h[4:8]==b'ftyp'
        i=h.find(b'avc1',96)
        print('MP4 206, avc1', (int.from_bytes(h[i+28:i+30],'big'), int.from_bytes(h[i+30:i+32],'big')) if i>0 else 'not in header')
        dm=fetch(api+'v2/dm/web/seg.so?type=1&oid='+cid+'&segment_index=1')
        print('segment',len(dm),'bytes')
        Path('build').mkdir(exist_ok=True)
        Path('build/'+bv+'-'+part+'.dm').write_bytes(dm)
    except (RuntimeError, AssertionError, ValueError, KeyError, IndexError) as exc:
        print('Failed',spec,type(exc).__name__, str(exc) if isinstance(exc,RuntimeError) else '')
        sys.exit(1)
