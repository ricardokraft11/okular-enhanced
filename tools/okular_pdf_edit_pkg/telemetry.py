"""Local-only JSONL telemetry for the PDF edit helper."""

import json
import os
import time
from datetime import datetime, timezone
from pathlib import Path


def cache_root():
    base = Path(os.environ.get("XDG_CACHE_HOME", "~/.cache")).expanduser()
    return base / "okular-pdf-edit"


def telemetry_log_path():
    return cache_root() / "edits.log"


def telemetry_enabled():
    value = os.environ.get("OKULAR_PDF_EDIT_TELEMETRY", "").strip().lower()
    return value in {"1", "true", "yes", "on"}


def monotonic_ms_since(start):
    return round((time.perf_counter() - start) * 1000.0, 3)


def record_event(command, page=None, op_type="", ms=None, bytes_added=0, fallback_kind="", error=""):
    if not telemetry_enabled():
        return

    event = {
        "ts": datetime.now(timezone.utc).isoformat(timespec="milliseconds"),
        "command": str(command),
        "page": page,
        "op_type": str(op_type or ""),
        "ms": ms,
        "bytes_added": int(bytes_added or 0),
        "fallback_kind": str(fallback_kind or ""),
        "error": str(error or ""),
    }
    path = telemetry_log_path()
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("a", encoding="utf-8") as handle:
        handle.write(json.dumps(event, ensure_ascii=False, sort_keys=True) + "\n")


def read_last_event():
    path = telemetry_log_path()
    if not path.is_file():
        return None
    try:
        with path.open("rb") as handle:
            handle.seek(0, os.SEEK_END)
            end = handle.tell()
            offset = min(end, 8192)
            handle.seek(end - offset)
            lines = handle.read().decode("utf-8", errors="replace").splitlines()
        for line in reversed(lines):
            if line.strip():
                return json.loads(line)
    except Exception as exc:
        return {"error": f"{type(exc).__name__}: {exc}"}
    return None


def _tree_size(path):
    path = Path(path)
    if not path.exists():
        return 0
    total = 0
    for entry in path.rglob("*"):
        if entry.is_file():
            try:
                total += entry.stat().st_size
            except OSError:
                pass
    return total


def cache_summary():
    root = cache_root()
    fonts = root / "fonts"
    previews = root / "previews"
    return {
        "root": str(root),
        "bytes": _tree_size(root),
        "fontsBytes": _tree_size(fonts),
        "previewsBytes": _tree_size(previews),
    }


def telemetry_info():
    return {
        "enabled": telemetry_enabled(),
        "logPath": str(telemetry_log_path()),
        "lastEvent": read_last_event(),
    }
