"""Reproducible Fluent PNG conversion and lossless legacy-resource compression.
Run: python -B tools/prepare_ui_assets.py (resvg-py under build/tooling).
"""
from pathlib import Path
import concurrent.futures, hashlib, io, json, re, struct, sys, urllib.request
from PIL import Image
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'build/tooling'))
import resvg_py
BASE = 'https://raw.githubusercontent.com/microsoft/fluentui-system-icons/main/'
ICONS = [('Subtract','subtract'),('Dismiss','dismiss'),('Image','image'),
 ('Settings','settings'),('Info','info'),('Grid','grid'),
 ('FullScreenMaximize','full_screen_maximize'),('Star','star'),
 ('StarFilled','star'),('ChevronLeft','chevron_left'),('ChevronRight','chevron_right'),
 ('Pause','pause'),('PlayFilled','play'),('Play','play'),('Window','window'),('Globe','globe'),('ArrowSync','arrow_sync'),
 ('ArrowShuffle','arrow_shuffle'),('ArrowShuffleOff','arrow_shuffle_off'),('ArrowDownload','arrow_download'),
 ('Checkmark','checkmark'),('ChevronDown','chevron_down'),('CalendarToday','calendar_today'),
 ('Library','library'),('Desktop','desktop'),('Delete','delete'),
 ('ArrowExportUp','arrow_export_up'),('PaintBrush','paint_brush'),('Folder','folder'),
 ('Broom','broom'),('Phone','phone'),('SignOut','sign_out'),('PlugConnected','plug_connected'),('Copy','copy'),('CalendarWeekStart','calendar_week_start')]
def download(url):
    return urllib.request.urlopen(url,timeout=40).read()
def icon(pair):
    name,slug=pair
    folder = {'StarFilled':'Star','PlayFilled':'Play'}.get(name,name)
    style='filled' if name.endswith('Filled') else 'regular'
    folder=re.sub(r'(?<=[a-z])(?=[A-Z])',' ',folder).replace(' ','%20')
    url=BASE+f'assets/{folder}/SVG/ic_fluent_{slug}_24_{style}.svg'
    svg=download(url).decode('utf-8')
    svg=re.sub(r'fill="[^"]+"', 'fill="#ffffff"',svg)
    png=resvg_py.svg_to_bytes(svg_string=svg,width=64,height=64)
    out=ROOT/'resources/icons';out.mkdir(exist_ok=True)
    (out/(name+'.svg')).write_text(svg,encoding='utf-8')
    im=Image.open(io.BytesIO(png)).convert('RGBA')
    white=Image.new('RGBA',im.size,(255,255,255,0));white.putalpha(im.getchannel('A'))
    white.save(out/(name+'.png'),optimize=True,compress_level=9)
    return {'name':name,'url':url,'bytes':(out/(name+'.png')).stat().st_size,
            'sha256':hashlib.sha256((out/(name+'.png')).read_bytes()).hexdigest()}
def main():
    rc=ROOT/'resources/product-assets.rc'
    original=rc.read_text(encoding='utf-8')
    # This section is idempotent: keep the legacy-name manifest stable.
    legacy=re.findall(r'^"([^"]+)" RCDATA "([^"]+)"',original,re.M)[:9]
    out=ROOT/'resources/product';out.mkdir(exist_ok=True)
    lines=['#pragma code_page(65001)'];stats=[]
    for n,(rid,rel) in enumerate(legacy):
        src=ROOT/'resources'/rel
        raw=src.read_bytes();im=Image.open(io.BytesIO(raw))
        if im.format=='ICO':
            frames=[]
            for size in sorted(im.ico.sizes(),reverse=True):
                frame=im.ico.getimage(size).convert('RGBA');b=io.BytesIO();frame.save(b,format='PNG',optimize=True,compress_level=9);frames.append((size,b.getvalue()))
            offset=6+16*len(frames);buf=struct.pack('<HHH',0,1,len(frames));payload=b''
            for (w,h),data in frames:
                buf+=struct.pack('<BBBBHHII',w%256,h%256,0,0,1,32,len(data),offset);payload+=data;offset+=len(data)
            encoded=buf+payload;filename='legacy-icon.ico'
            check=Image.open(io.BytesIO(encoded))
            for size in im.ico.sizes():
                assert im.ico.getimage(size).convert('RGBA').tobytes()==check.ico.getimage(size).convert('RGBA').tobytes()
        else:
            b=io.BytesIO();im.convert('RGBA').save(b,format='PNG',optimize=True,compress_level=9);encoded=b.getvalue()
            if im.format=='PNG' and len(raw)<len(encoded):encoded=raw
            filename=f'legacy-{n}.png'
            assert im.convert('RGBA').tobytes()==Image.open(io.BytesIO(encoded)).convert('RGBA').tobytes()
        (out/filename).write_bytes(encoded)
        lines.append(f'"{rid}" RCDATA "product/{filename}"')
        stats.append({'id':rid,'original':len(raw),'compressed':len(encoded),'file':filename})
    with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:
        icons=list(pool.map(icon,ICONS))
    for name,_ in ICONS:lines.append(f'"ICON/{name}" RCDATA "icons/{name}.png"')
    (ROOT/'resources/icons/LICENSE-MIT.txt').write_bytes(download(BASE+'LICENSE'))
    (ROOT/'resources/icons/manifest.json').write_text(json.dumps(icons,indent=2),encoding='utf-8')
    rc.write_text('\n'.join(lines)+'\n',encoding='utf-8')
    # The executable's shell icon keeps all nine losslessly encoded sizes.
    (ROOT/'resources/app.ico').write_bytes((out/'legacy-icon.ico').read_bytes())
    print(json.dumps({'legacy':stats,'icons':len(icons),'raw_total':sum(x['compressed'] for x in stats)+sum(x['bytes'] for x in icons)},ensure_ascii=False,indent=2))
if __name__=='__main__':main()
