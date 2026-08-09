"""On-disk cache for deterministic font subset results."""

import base64
import hashlib
import json
import os
from dataclasses import asdict, dataclass, replace
from pathlib import Path

import fontTools


SCHEMA_VERSION = 1


@dataclass(frozen=True)
class CacheKey:
    font_sha256: str
    unicodes_sha256: str
    fonttools_version: str
    schema_version: int


def cache_root():
    base = Path(os.environ.get("XDG_CACHE_HOME", "~/.cache")).expanduser()
    return base / "okular-pdf-edit" / "fonts"


def _unicodes_digest(unicodes):
    data = b"".join(int(codepoint).to_bytes(4, "big", signed=False) for codepoint in sorted(unicodes))
    return hashlib.sha256(data).hexdigest()


def cache_key_for(ref, unicodes):
    from .extract import read_font_bytes

    return cache_key_for_bytes(read_font_bytes(ref), unicodes)


def cache_key_for_bytes(font_bytes, unicodes):
    return CacheKey(
        font_sha256=hashlib.sha256(font_bytes).hexdigest(),
        unicodes_sha256=_unicodes_digest(unicodes),
        fonttools_version=fontTools.__version__,
        schema_version=SCHEMA_VERSION,
    )


def _cache_paths(key):
    root = cache_root() / key.font_sha256[:2] / key.font_sha256
    stem = f"{key.unicodes_sha256}.v{key.schema_version}.fonttools-{key.fonttools_version}"
    return root, root / f"{stem}.subset.json", root / f"{stem}.subset.font"


def _serialize(result):
    payload = asdict(result)
    payload["font_bytes"] = base64.b64encode(result.font_bytes).decode("ascii")
    payload["unicodes_present"] = sorted(result.unicodes_present)
    payload["unicode_to_gid"] = {str(key): value for key, value in result.unicode_to_gid.items()}
    payload["widths"] = {str(key): value for key, value in result.widths.items()}
    payload["glyph_to_unicode"] = {str(key): list(value) for key, value in result.glyph_to_unicode.items()}
    payload["metrics"] = asdict(result.metrics)
    return payload


def _deserialize(payload):
    from .subset import SubsetMetrics, SubsetResult

    return SubsetResult(
        font_bytes=base64.b64decode(payload["font_bytes"]),
        glyph_count=int(payload["glyph_count"]),
        unicodes_present=frozenset(int(value) for value in payload["unicodes_present"]),
        new_postscript_name=str(payload["new_postscript_name"]),
        metrics=SubsetMetrics(**payload["metrics"]),
        is_cidfont=bool(payload["is_cidfont"]),
        output_subtype=str(payload["output_subtype"]),
        unicode_to_gid={int(key): int(value) for key, value in payload.get("unicode_to_gid", {}).items()},
        widths={int(key): float(value) for key, value in payload.get("widths", {}).items()},
        glyph_to_unicode={int(key): tuple(int(v) for v in value) for key, value in payload.get("glyph_to_unicode", {}).items()},
        cache_hit=True,
    )


def load_or_compute(key, compute):
    root, metadata_path, font_path = _cache_paths(key)
    if metadata_path.is_file() and font_path.is_file():
        try:
            payload = json.loads(metadata_path.read_text(encoding="utf-8"))
            payload["font_bytes"] = base64.b64encode(font_path.read_bytes()).decode("ascii")
            return _deserialize(payload)
        except Exception:
            metadata_path.unlink(missing_ok=True)
            font_path.unlink(missing_ok=True)

    result = compute()
    root.mkdir(parents=True, exist_ok=True)
    font_path.write_bytes(result.font_bytes)
    payload = _serialize(result)
    payload.pop("font_bytes", None)
    metadata_path.write_text(json.dumps(payload, sort_keys=True, indent=2), encoding="utf-8")
    return replace(result, cache_hit=False)
