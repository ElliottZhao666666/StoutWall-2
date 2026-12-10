"""Hash the original library and copy a fresh, independent diagnostic snapshot.

Never calls gallery.dll, changes source attributes, or follows directory links.
All evidence and copies stay beneath this checkout's build directory.
"""
import argparse
import ctypes
import hashlib
import json
import pathlib
import shutil
import stat
import time

PROJECT = pathlib.Path(__file__).resolve().parents[1]


def entries(root):
    if not root.is_dir():
        raise RuntimeError(f"Source is not a directory: {root}")
    if root.lstat().st_file_attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT:
        raise RuntimeError(f"Refusing linked/reparse directory: {root}")
    for path in sorted(root.iterdir()):
        attrs = path.lstat().st_file_attributes
        if attrs & stat.FILE_ATTRIBUTE_REPARSE_POINT:
            raise RuntimeError(f"Refusing linked/reparse entry: {path}")
        yield path
        if path.is_dir():
            yield from entries(path)


def check_unused(root):
    """Read access with share=0 proves every file is currently unused.

    Hold every handle simultaneously for the occupancy check, then release
    before hashing/copying. Before/after hashes detect content changes.
    """
    from ctypes import wintypes
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD,
                                  wintypes.LPVOID, wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
    kernel.CreateFileW.restype = wintypes.HANDLE
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    handles = []
    try:
        # Exclusive handles are released after this explicit occupancy check.
        # Hash/copy then use their own read streams; repeated source hashes
        # detect concurrent changes without ever requesting write access.
        for path in entries(root):
            if not path.is_file():
                continue
            handle = kernel.CreateFileW(str(path), 0x80000000, 0, None, 3, 0x80, None)
            if handle == ctypes.c_void_p(-1).value:
                raise ctypes.WinError(ctypes.get_last_error())
            handles.append(handle)
        print(json.dumps(dict(unused_file_check=True, checked_files=len(handles))))
    finally:
        for handle in handles:
            kernel.CloseHandle(handle)


def inventory(root):
    result = []
    for path in entries(root):
        if path.is_symlink():
            raise RuntimeError(f"Refusing linked entry: {path}")
        stat = path.stat()
        item = dict(name=path.relative_to(root).as_posix(), directory=path.is_dir(),
                    bytes=stat.st_size if path.is_file() else 0, mtime_ns=stat.st_mtime_ns)
        if path.is_file():
            digest = hashlib.sha256()
            with path.open("rb") as stream:
                for block in iter(lambda: stream.read(1024 * 1024), b""):
                    digest.update(block)
            item["sha256"] = digest.hexdigest()
        result.append(item)
    return result


def content(items):
    return [{k: v for k, v in item.items() if k != "mtime_ns"} for item in items]


def save(path, obj):
    path.write_text(json.dumps(obj, ensure_ascii=False, indent=2), encoding="utf-8")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=["snapshot", "verify"])
    parser.add_argument("--source", default="D:/StoutWallGallery")
    parser.add_argument("--out", default="build/gallery-diagnostic-20261209")
    args = parser.parse_args()
    source_input = pathlib.Path(args.source).absolute()
    if source_input.lstat().st_file_attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT:
        raise RuntimeError(f"Source root is a reparse point: {source_input}")
    source = source_input.resolve()
    out = (PROJECT / args.out).resolve()
    if not out.is_relative_to(PROJECT / "build"):
        raise RuntimeError("All diagnostic output must be under project/build")
    if source == out or source in out.parents or out in source.parents:
        raise RuntimeError("Diagnostic output and source must not overlap")
    out.mkdir(parents=True, exist_ok=True)
    evidence = out / "evidence"
    evidence.mkdir(exist_ok=True)
    start = time.perf_counter()
    check_unused(source)
    current = inventory(source)
    elapsed = (time.perf_counter() - start) * 1000
    if args.action == "verify":
        before = json.loads((evidence / "source-before.json").read_text(encoding="utf-8"))
        if pathlib.Path(before["source"]).resolve() != source:
            raise RuntimeError("Source does not match the saved baseline")
        unchanged = current == before["files"]
        save(evidence / "source-after.json", dict(source=str(source), files=current, hash_ms=elapsed, unchanged=unchanged))
        print(json.dumps(dict(original_unchanged=unchanged, hash_ms=elapsed)))
        if not unchanged:
            raise RuntimeError("Original inventory, content, or write time changed")
        return
    snapshot = out / "snapshot"
    if snapshot.exists():
        raise RuntimeError("Snapshot must be new; existing evidence is never overwritten")
    save(evidence / "source-before.json", dict(source=str(source), files=current, hash_ms=elapsed))
    for name in ("Library.cpp", "LibraryApi.h"):
        shutil.copy2(PROJECT / "src" / name, out / ("baseline-" + name))
    start = time.perf_counter()
    shutil.copytree(source, snapshot)
    copy_ms = (time.perf_counter() - start) * 1000
    copied = inventory(snapshot)
    save(evidence / "snapshot-before.json", dict(source=str(snapshot), files=copied))
    if content(copied) != content(current):
        raise RuntimeError("Snapshot contents differ from source")
    if inventory(source) != current:
        raise RuntimeError("Source changed during snapshot creation")
    comparisons = []
    for name in ("d-gallery-snapshot-20261208-01", "gallery-pressure-snapshot-20261208-01"):
        path = PROJECT / "build/tests" / name
        if not (path / "Stout_WallGallery_Index.DDT").is_file():
            if (path / "Gallery/Stout_WallGallery_Index.DDT").is_file():
                path = path / "Gallery"
            else:
                continue
        other = inventory(path)
        save(evidence / (name + ".json"), dict(source=str(path), files=other))
        originals = {x["name"]: x for x in current if not x["directory"]}
        differences = [x["name"] for x in other if not x["directory"] and
                       (x["name"] not in originals or x["sha256"] != originals[x["name"]]["sha256"])]
        other_names = {x["name"] for x in other if not x["directory"]}
        missing = sorted(set(originals) - other_names)
        comparisons.append(dict(path=str(path), different_files=differences, missing_files=missing))
    save(evidence / "snapshot-summary.json", dict(source=str(source), snapshot=str(snapshot),
         files=sum(not x["directory"] for x in current), bytes=sum(x["bytes"] for x in current),
         hash_ms=elapsed, copy_ms=copy_ms, snapshot_matches=True, previous_snapshots=comparisons))
    print((evidence / "snapshot-summary.json").read_text(encoding="utf-8"))


if __name__ == "__main__":
    main()
