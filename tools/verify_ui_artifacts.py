"""Read-only verification of the built UI, resources and isolated screenshots."""
import argparse
import csv
import hashlib
import io
import json
import re
import subprocess
from pathlib import Path
from PIL import Image, ImageStat
from audit_product_pe import inspect

ROOT = Path(__file__).resolve().parents[1]
BASELINE = 'a5754dc05652047501de944083e2dfa5e923ab40'


def git_bytes(path):
    return subprocess.check_output(['git', 'show', BASELINE + ':' + path], cwd=ROOT)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def verify(runtime, run, allow_backend_changes=False, allow_network_changes=False):
    checks = []

    def check(ok, name):
        checks.append({'name': name, 'passed': bool(ok)})

    old_rc = git_bytes('resources/product-assets.rc').decode('utf-8-sig')
    new_rc = (ROOT / 'resources/product-assets.rc').read_text(encoding='utf-8-sig')
    pattern = r'^"([^"]+)" RCDATA "([^"]+)"'
    old = dict(re.findall(pattern, old_rc, re.M))
    new = dict(re.findall(pattern, new_rc, re.M))
    resources = []
    for resource, source in old.items():
        before = git_bytes('resources/' + source)
        path = ROOT / 'resources' / new[resource]
        after = path.read_bytes()
        a, b = Image.open(io.BytesIO(before)), Image.open(io.BytesIO(after))
        if a.format == 'ICO':
            same = a.ico.sizes() == b.ico.sizes() and all(
                a.ico.getimage(size).convert('RGBA').tobytes() ==
                b.ico.getimage(size).convert('RGBA').tobytes() for size in a.ico.sizes())
        else:
            same = a.size == b.size and a.convert('RGBA').tobytes() == b.convert('RGBA').tobytes()
        check(same, 'lossless_resource:' + resource)
        resources.append(dict(id=resource, old_file=source, file=new[resource],
                              old_bytes=len(before), bytes=len(after), size=list(b.size),
                              format=b.format, rgba_equal=same))
    icons = json.loads((ROOT / 'resources/icons/manifest.json').read_text(encoding='utf-8'))
    for icon in icons:
        data = (ROOT / 'resources/icons' / (icon['name'] + '.png')).read_bytes()
        im = Image.open(io.BytesIO(data)).convert('RGBA')
        check(im.size == (64, 64) and im.getextrema()[:3] == ((255, 255),) * 3
              and im.getextrema()[3] == (0, 255) and sha(data) == icon['sha256'],
              'white_alpha_icon:' + icon['name'])
    check(len(icons) in (30, 32, 33, 34, 35) and len(new) == 9 + len(icons), 'resource_count_9_plus_icons')
    check((runtime / 'assets.dll').stat().st_size < 400 * 1024, 'assets_below_400_KiB')
    pe = [inspect(runtime / name) for name in
          ['StoutWall.exe', 'assets.dll', 'gallery.dll', '7za.exe', 'cabarc.exe']]
    check(all(item['passed'] for item in pe), 'pe_x86_win7_static_crt')
    gallery_hash = sha((ROOT / 'dependencies/gallery.dll').read_bytes())
    check(gallery_hash == sha((runtime / 'gallery.dll').read_bytes()), 'gallery_dll_byte_identical')
    core = {}
    for name in ['ProductBackend.cpp', 'Library.cpp', 'Network.cpp', 'Platform.cpp', 'Version.h']:
        data = (ROOT / 'src' / name).read_bytes()
        same = data.replace(b'\r\n', b'\n') == git_bytes('src/' + name).replace(b'\r\n', b'\n')
        if not allow_backend_changes or name == 'Version.h' or (name == 'Network.cpp' and not allow_network_changes):
            check(same, 'core_unchanged:' + name)
        core[name] = dict(sha256=sha(data), unchanged=same)
    expected = {
        'home-dark': (560, 620), 'home-light': (560, 620), 'home-sage': (560, 620),
        'settings-top': (560, 620), 'settings-bottom': (560, 620), 'about': (560, 620),
        'main-dpi-125': (700, 775), 'main-dpi-150': (840, 930), 'main-dpi-200': (1120, 1240),
        'workbench-dark': (1040, 660), 'workbench-light': (1040, 660),
        'workbench-dpi-150': (1560, 990), 'theme-modern': (540, 540),
        'theme-compatible': (540, 540), 'theme-dpi-150': (810, 810),
        'gallery-location': (480, 390), 'gallery-migration': (480, 390), 'ios-shortcuts': (480, 390),
        'delete-step1': (420, 210), 'delete-step2': (420, 210),
        'clear-step1': (420, 210), 'clear-step2': (420, 210),
    }
    screenshots = []
    geometry = {}
    trace = run / 'capture-geometry.csv'
    if trace.exists():
        for row in csv.reader(trace.read_text(encoding='utf-8').splitlines()):
            if len(row) == 11:
                geometry[row[0]] = tuple(float(n) for n in row[1:])
    check(bool(geometry), 'capture_geometry_trace_present')
    log = (run / 'ui-results.log').read_text(encoding='utf-8')
    constrained_dpi = 'LIMIT fixed_dip_geometry dpi=192' in log
    simulated = {'main-dpi-125': (560, 620, 120), 'main-dpi-150': (560, 620, 144),
                 'main-dpi-200': (560, 620, 192), 'workbench-dpi-150': (1040, 660, 144),
                 'theme-dpi-150': (540, 540, 144)}
    for path in sorted((run / 'screenshots').glob('*.png')):
        im = Image.open(path).convert('RGB')
        spread = sum(ImageStat.Stat(im).var)
        ok = spread > 10 and min(im.size) >= 20
        check(ok, 'nonblank_screenshot:' + path.stem)
        if path.stem in expected:
            state = geometry.get(path.stem)
            if state:
                lw, lh, dpi, os_dpi, ow, oh, cw, ch, tw, th = state
                logical = simulated[path.stem][:2] if path.stem in simulated else expected[path.stem]
                physical = (int(lw * dpi / 96 + .5), int(lh * dpi / 96 + .5))
                check((lw, lh) == logical, 'fixed_logical_geometry:' + path.stem)
                if path.stem == 'main-dpi-200' and constrained_dpi:
                    check(im.size == (ow, oh) == (cw, ch) == (tw, th),
                          'workarea_limited_pixel_geometry:' + path.stem)
                else:
                    check(im.size == physical == (ow, oh) == (cw, ch) == (tw, th),
                          'pixel_geometry:' + path.stem)
                check(dpi == (simulated[path.stem][2] if path.stem in simulated else os_dpi),
                      'dpi_geometry:' + path.stem)
            else:
                check(False, 'pixel_geometry:' + path.stem)
        screenshots.append(dict(name=path.name, size=list(im.size), bytes=path.stat().st_size,
                                color_variance=round(spread, 3), sha256=sha(path.read_bytes()),
                                geometry=geometry.get(path.stem)))
    check(len(screenshots) >= 36, 'all_acceptance_screenshots')
    check('RESULT PASS' in log and 'FAIL ' not in log, 'ui_scenario_passed')
    check(chr(0) not in log, 'ui_log_no_nul_bytes')
    deleted = ['src/ReplicaUi.cpp', 'src/Ui.cpp', 'src/Core.cpp', 'src/Integration.cpp',
               'src/Presentation.cpp', 'src/OriginalLayout.hpp', 'resources/assets.rc',
               'resources/manifest.json', 'resources/payload', 'tools/verify_product.ps1']
    check(all(not (ROOT / path).exists() for path in deleted), 'retired_files_removed')
    return dict(passed=all(item['passed'] for item in checks), checks=checks, baseline=BASELINE,
                runtime=str(runtime.resolve()), run=str(run.resolve()),
                resources=resources, icon_count=len(icons), core_sources=core,
                gallery_sha256=gallery_hash, pe=pe, screenshots=screenshots)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('runtime', type=Path)
    parser.add_argument('run', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--allow-backend-changes', action='store_true',
                        help='Current refinement permits ProductBackend/Library/Platform changes; still records their hashes.')
    parser.add_argument('--allow-network-changes', action='store_true',
                        help='Allow the separately reviewed official/custom source integration in Network.cpp; still records its hash.')
    args = parser.parse_args()
    result = verify(args.runtime, args.run, args.allow_backend_changes, args.allow_network_changes)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
    print('PASS' if result['passed'] else 'FAIL', len(result['checks']), 'checks;',
          len(result['screenshots']), 'screenshots')
    for item in result['checks']:
        if not item['passed']:
            print('FAIL', item['name'])
    raise SystemExit(0 if result['passed'] else 1)


if __name__ == '__main__':
    main()
