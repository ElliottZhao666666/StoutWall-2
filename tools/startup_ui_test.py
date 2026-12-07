"""Launch the real GUI with -q against fresh fixtures; never touch product data/Run."""
import argparse
import ctypes as c
from ctypes import wintypes as w
import json
from pathlib import Path
import shutil
import subprocess
import time

parser = argparse.ArgumentParser()
parser.add_argument('runtime', type=Path)
parser.add_argument('fixture', type=Path)
parser.add_argument('root', type=Path)
args = parser.parse_args()
runtime, fixture, root = (p.resolve() for p in (args.runtime, args.fixture, args.root))
if root.exists():
    raise SystemExit('Use a new root')
root.mkdir(parents=True)
shutil.copytree(fixture, root / 'Gallery')
(root / 'StoutWall.cfg').write_text(
    '[General]\nMode=2\nAutoSave=0\nChangeFreq=0\nChangeRandom=0\nFirst=0\nsource=2\n'
    f'[Gallery]\ndir={root / "Gallery"}\npause=1\n[CurrentWall]\nsize=0\n', encoding='utf-8-sig')
(root / 'ui-scenario.txt').write_text(
    'ready\ncheck quiet 1\ncheck visible 0\ncheck autorun 0\nwait 150\n'
    'check visible 1\npage 1\nscroll main 254 400\nwait 8\nclick main 130\nready\n'
    'check autorun 1\nclick main 130\nready\ncheck autorun 0\nexit\n', encoding='utf-8')
exe = runtime / 'StoutWall.exe'
command = [str(exe), '--ui-test', '--data-root', str(root)]
user = c.WinDLL('user32', use_last_error=True)
enum_type = c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
user.EnumWindows.argtypes = [enum_type, w.LPARAM]
user.GetWindowThreadProcessId.argtypes = [w.HWND, c.POINTER(w.DWORD)]
user.GetClassNameW.argtypes = [w.HWND, w.LPWSTR, c.c_int]
user.GetWindowTextW.argtypes = [w.HWND, w.LPWSTR, c.c_int]
user.IsWindowVisible.argtypes = [w.HWND]
user.PostMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]

def windows(pid):
    found = []
    @enum_type
    def visit(hwnd, _):
        owner = w.DWORD()
        user.GetWindowThreadProcessId(hwnd, c.byref(owner))
        if owner.value == pid:
            name = c.create_unicode_buffer(256)
            user.GetClassNameW(hwnd, name, 256)
            if name.value == 'StoutWallGalleryD2D':
                found.append(hwnd)
        return True
    user.EnumWindows(visit, 0)
    return found

results = []
def need(ok, label):
    results.append({'name': label, 'passed': bool(ok)})
    print(('PASS ' if ok else 'FAIL ') + label, flush=True)
    if not ok:
        raise RuntimeError(label)

process = subprocess.Popen(command + ['-q'])
try:
    deadline = time.monotonic() + 90
    while time.monotonic() < deadline:
        log = root / 'ui-results.log'
        if log.exists() and 'PASS quiet_argument_route' in log.read_text():
            break
        if process.poll() is not None:
            raise RuntimeError('quiet instance exited before ready')
        time.sleep(.2)
    else:
        raise RuntimeError('quiet startup deadline')
    handles = windows(process.pid)
    print('DIAG quiet windows: ' + repr([(int(h), bool(user.IsWindowVisible(h))) for h in handles]), flush=True)
    need(len(handles) == 1 and not user.IsWindowVisible(handles[0]), 'quiet launch creates one hidden main window')
    duplicate = subprocess.run(command + ['-q'], timeout=10)
    need(duplicate.returncode == 0 and process.poll() is None and not user.IsWindowVisible(handles[0]),
         'duplicate quiet launch exits and keeps original hidden')
    manual = subprocess.run(command, timeout=10)
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline and not user.IsWindowVisible(handles[0]):
        time.sleep(.1)
    need(manual.returncode == 0 and process.poll() is None and user.IsWindowVisible(handles[0]),
         'manual duplicate restores original window without a second backend')
    code = process.wait(timeout=100)
    log = (root / 'ui-results.log').read_text()
    need(code == 0 and 'RESULT PASS' in log and 'FAIL ' not in log, 'quiet route, visibility and isolated startup toggle scenario')
    (root / 'ui-results-first-launch.log').write_text(log, encoding='utf-8')
    # Reuse the same root to prove the lock is released and the preference stayed off.
    (root / 'ui-scenario.txt').write_text('ready\ncheck quiet 1\ncheck visible 0\ncheck autorun 0\nexit\n', encoding='utf-8')
    restarted = subprocess.run(command + ['-q'], timeout=90)
    need(restarted.returncode == 0 and 'RESULT PASS' in (root / 'ui-results.log').read_text(), 'process restart releases instance lock')
finally:
    if process.poll() is None:
        for hwnd in windows(process.pid):
            user.PostMessageW(hwnd, 0x8000 + 0x600, 99, 0)
        try:
            process.wait(timeout=20)
        except subprocess.TimeoutExpired:
            process.terminate()
            process.wait(timeout=10)
    (root / 'startup-ui-summary.json').write_text(json.dumps(results, indent=2), encoding='utf-8')
print('RESULT PASS; root=' + str(root))
