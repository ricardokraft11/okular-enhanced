"""Small CSV benchmarks for the Okular PDF edit helper."""

import argparse
import csv
import json
import shutil
import statistics
import tempfile
import time
from pathlib import Path

from ..apply.pipeline import apply_operations
from ..inspect.page import inspect_page


FIELDNAMES = ["command", "pdf", "page", "iteration", "ms", "ok", "operations", "bytes_added", "error"]


def _operation_count(operations_path):
    with open(operations_path, "r", encoding="utf-8") as handle:
        payload = json.load(handle)
    return len(payload.get("operations", []))


def _row(command, pdf_path, page, iteration, start, ok=True, operations=0, bytes_added=0, error=""):
    return {
        "command": command,
        "pdf": str(pdf_path),
        "page": page,
        "iteration": iteration,
        "ms": round((time.perf_counter() - start) * 1000.0, 3),
        "ok": "true" if ok else "false",
        "operations": operations,
        "bytes_added": int(bytes_added or 0),
        "error": error,
    }


def run_inspect_benchmark(pdf_path, page=1, iterations=10):
    rows = []
    pdf_path = Path(pdf_path)
    for iteration in range(1, iterations + 1):
        start = time.perf_counter()
        try:
            inspect_page(pdf_path, page)
            rows.append(_row("inspect", pdf_path, page, iteration, start))
        except Exception as exc:
            rows.append(_row("inspect", pdf_path, page, iteration, start, ok=False, error=f"{type(exc).__name__}: {exc}"))
    return rows


def run_apply_benchmark(pdf_path, operations_path, iterations=10):
    rows = []
    pdf_path = Path(pdf_path)
    operations_count = _operation_count(operations_path)
    original_size = pdf_path.stat().st_size
    with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-bench-") as temp_dir_name:
        temp_dir = Path(temp_dir_name)
        for iteration in range(1, iterations + 1):
            target = temp_dir / f"apply-{iteration}.pdf"
            shutil.copy2(pdf_path, target)
            start = time.perf_counter()
            try:
                apply_operations(target, operations_path)
                bytes_added = target.stat().st_size - original_size
                rows.append(_row("apply", pdf_path, "", iteration, start, operations=operations_count, bytes_added=bytes_added))
            except Exception as exc:
                rows.append(_row("apply", pdf_path, "", iteration, start, ok=False, operations=operations_count, error=f"{type(exc).__name__}: {exc}"))
    return rows


def write_csv(rows, output_path=None):
    if output_path:
        handle = open(output_path, "w", encoding="utf-8", newline="")
        close = True
    else:
        import sys

        handle = sys.stdout
        close = False
    try:
        writer = csv.DictWriter(handle, fieldnames=FIELDNAMES)
        writer.writeheader()
        writer.writerows(rows)
    finally:
        if close:
            handle.close()


def _read_baseline(path):
    with open(path, "r", encoding="utf-8", newline="") as handle:
        return list(csv.DictReader(handle))


def _median_ms(rows, command):
    values = [float(row["ms"]) for row in rows if row.get("command") == command and row.get("ok") in {True, "true", "True", "1"}]
    if not values:
        return None
    return statistics.median(values)


def check_regression(rows, baseline_path, max_regression=0.20):
    baseline = _read_baseline(baseline_path)
    failures = []
    for command in sorted({row["command"] for row in rows}):
        current = _median_ms(rows, command)
        reference = _median_ms(baseline, command)
        if current is None or reference in {None, 0}:
            continue
        ratio = current / reference
        if ratio > 1.0 + max_regression:
            failures.append({"command": command, "current_ms": current, "baseline_ms": reference, "ratio": round(ratio, 3)})
    return failures


def main(argv=None):
    parser = argparse.ArgumentParser(description="Benchmark okular-pdf-edit inspect/apply operations.")
    subparsers = parser.add_subparsers(dest="command", required=True)

    inspect_parser = subparsers.add_parser("inspect")
    inspect_parser.add_argument("pdf")
    inspect_parser.add_argument("--page", type=int, default=1)
    inspect_parser.add_argument("--iterations", type=int, default=10)
    inspect_parser.add_argument("--csv")
    inspect_parser.add_argument("--baseline")
    inspect_parser.add_argument("--max-regression", type=float, default=0.20)

    apply_parser = subparsers.add_parser("apply")
    apply_parser.add_argument("pdf")
    apply_parser.add_argument("--operations", required=True)
    apply_parser.add_argument("--iterations", type=int, default=10)
    apply_parser.add_argument("--csv")
    apply_parser.add_argument("--baseline")
    apply_parser.add_argument("--max-regression", type=float, default=0.20)

    args = parser.parse_args(argv)
    if args.command == "inspect":
        rows = run_inspect_benchmark(args.pdf, page=args.page, iterations=args.iterations)
    else:
        rows = run_apply_benchmark(args.pdf, args.operations, iterations=args.iterations)

    write_csv(rows, args.csv)
    if args.baseline:
        failures = check_regression(rows, args.baseline, max_regression=args.max_regression)
        if failures:
            print(json.dumps({"ok": False, "regressions": failures}, ensure_ascii=False))
            return 1
    return 0 if all(row["ok"] == "true" for row in rows) else 1


if __name__ == "__main__":
    raise SystemExit(main())
