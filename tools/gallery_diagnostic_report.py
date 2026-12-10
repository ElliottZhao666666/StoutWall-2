"""Summarize completed snapshot diagnostics without loading gallery.dll."""
import argparse
import csv
import hashlib
import json
import pathlib
import time

from gallery_diagnostic_snapshot import PROJECT, content, inventory, save


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default="build/gallery-diagnostic-20261209")
    args = parser.parse_args()
    root = (PROJECT / args.out).resolve()
    if not root.is_relative_to(PROJECT / "build"):
        raise RuntimeError("Evidence must be under project/build")
    evidence = root / "evidence"
    log = (evidence / "scan-v2.log").read_text(encoding="utf-8")
    complete = "scan_complete" in log
    with (evidence / "scan-v2/records.csv").open() as stream:
        records = list(csv.DictReader(stream))
    with (evidence / "scan-v2/images.csv").open() as stream:
        images = list(csv.DictReader(stream))
    if len(images) != len(records) * 5:
        raise RuntimeError("Expected five image results for every record")
    faults = []
    start = time.perf_counter()
    for record in records:
        if any(int(record[key]) < 0 for key in ("date_rc", "check0_rc", "check1_rc")) or int(record["metadata_errors"]):
            item = dict(record)
            for ext in ("DDT", "EDT"):
                path = root / "snapshot" / f"Image_{record['date']}.{ext}"
                if path.is_file():
                    item[ext.lower()] = dict(bytes=path.stat().st_size,
                        actual_md5=hashlib.md5(path.read_bytes()).hexdigest().upper(),
                        sha256=hashlib.sha256(path.read_bytes()).hexdigest())
            faults.append(item)
    before = json.loads((evidence / "snapshot-before.json").read_text(encoding="utf-8"))
    after = inventory(root / "snapshot")
    save(evidence / "snapshot-after.json", dict(files=after))
    result = dict(full_scan_complete=complete, records_scanned=len(records),
        records_expected=276, images_scanned=len(images),
        record_faults=faults, image_faults=[x for x in images if x["status"] != "PASS"],
        record_totals_ms={key: sum(float(x[key]) for x in records) for key in ("check0_ms", "check1_ms")},
        image_totals_ms={key: sum(float(x[key]) for x in images) for key in ("read_ms", "decode_ms")},
        snapshot_content_unchanged=content(before["files"]) == content(after),
        snapshot_inventory_and_mtime_unchanged=before["files"] == after,
        report_ms=(time.perf_counter() - start)*1000,
        scan_summary=next((line for line in log.splitlines() if line.startswith("scan_complete")), None))
    save(evidence / "diagnostic-summary.json", result)
    print(json.dumps(result, ensure_ascii=True, indent=2))


if __name__ == "__main__":
    main()
