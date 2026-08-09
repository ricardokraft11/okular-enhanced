"""Fontconfig matching for SQ1 Phase B glyph expansion."""

import io
import re
import subprocess
from dataclasses import dataclass
from pathlib import Path

from .. import optional_deps
from .embedding_rights import evaluate_embedding


class MissingGlyphsAndNoSystemMatch(ValueError):
    def __init__(self, missing, attempted_candidates=None):
        self.missing = frozenset(int(value) for value in missing)
        self.attempted_candidates = list(attempted_candidates or [])
        message = "missing glyphs and no suitable system font match: " + ", ".join(f"U+{value:04X}" for value in sorted(self.missing))
        super().__init__(message)


@dataclass(frozen=True)
class FontMatchCandidate:
    file_path: Path
    family: str
    style: str
    weight: int
    similarity: float
    cmap_unicodes: frozenset[int]
    decision: object


def _compact(value):
    return re.sub(r"[^a-z0-9]", "", str(value or "").lower())


def _family_tokens(raw_base_name):
    raw = re.sub(r"^[A-Z]{6}\+", "", str(raw_base_name or ""))
    raw = re.sub(r"[-_](regular|roman|book|bold|italic|oblique|medium|light|semibold|demibold).*$", "", raw, flags=re.I)
    spaced = re.sub(r"(?<=[a-z])(?=[A-Z])", " ", raw).strip()
    candidates = [raw, spaced]
    compact = _compact(raw)
    if compact.endswith("regular"):
        candidates.append(raw[:-7])
    if compact.endswith("roman"):
        candidates.append(raw[:-5])
    # DejaVuSerif-like names are common in simple PDF BaseFont entries.
    if "serif" in compact:
        candidates.append("DejaVu Serif")
    if "sans" in compact:
        candidates.append("DejaVu Sans")
    if "mono" in compact:
        candidates.append("DejaVu Sans Mono")
    result = []
    for candidate in candidates:
        candidate = str(candidate or "").strip(" -_")
        if candidate and candidate not in result:
            result.append(candidate)
    return result or ["serif"]


def _style_query(raw_base_name):
    raw = str(raw_base_name or "")
    parts = []
    if re.search(r"bold|black|heavy", raw, re.I):
        parts.append("Bold")
    if re.search(r"italic|oblique", raw, re.I):
        parts.append("Italic")
    return " ".join(parts) or "Regular"


def _fontconfig_rows(query):
    try:
        completed = subprocess.run(
            ["fc-match", "-s", "-f", "%{file}|%{family}|%{style}|%{weight}\n", query],
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            check=False,
        )
    except OSError:
        return []
    if completed.returncode != 0:
        return []
    rows = []
    for line in completed.stdout.splitlines():
        parts = line.split("|", 3)
        if len(parts) != 4:
            continue
        path = Path(parts[0])
        if not path.is_file() or path.suffix.lower() not in {".ttf", ".otf", ".ttc", ".otc"}:
            continue
        try:
            weight = int(parts[3] or 0)
        except ValueError:
            weight = 0
        rows.append((path, parts[1], parts[2], weight))
    return rows


def _load_cmap(path):
    if optional_deps.TTFont is None:
        return frozenset(), None
    font = optional_deps.TTFont(str(path), lazy=False, fontNumber=0)
    try:
        return frozenset(int(value) for value in (font.getBestCmap() or {}).keys()), font
    except Exception:
        font.close()
        raise


def _similarity(embedded, family, style, path):
    raw = _compact(getattr(embedded, "raw_base_name", ""))
    family_compact = _compact(family)
    path_compact = _compact(path.stem)
    score = 0.0
    if raw and (raw in family_compact or family_compact in raw or raw in path_compact):
        score = max(score, 0.95)
    for token in _family_tokens(getattr(embedded, "raw_base_name", "")):
        token_compact = _compact(token)
        if token_compact and (token_compact in family_compact or token_compact in path_compact):
            score = max(score, 0.85)
    if "serif" in raw and "serif" in family_compact:
        score = max(score, 0.72)
    if "sans" in raw and "sans" in family_compact:
        score = max(score, 0.72)
    if "mono" in raw and ("mono" in family_compact or "mono" in path_compact):
        score = max(score, 0.72)
    embedded_style = _compact(_style_query(getattr(embedded, "raw_base_name", "")))
    style_compact = _compact(style)
    if embedded_style and embedded_style in style_compact:
        score = min(1.0, score + 0.05)
    return score


def find_system_fonts_for(embedded, required_unicodes, minimum_similarity=0.5):
    required_unicodes = frozenset(int(value) for value in required_unicodes)
    if not required_unicodes:
        return []
    seen = set()
    rows = []
    style = _style_query(getattr(embedded, "raw_base_name", ""))
    for family in _family_tokens(getattr(embedded, "raw_base_name", "")):
        query = f"{family}:style={style}"
        rows.extend(_fontconfig_rows(query))
    rows.extend(_fontconfig_rows("serif"))

    candidates = []
    for path, family, style, weight in rows:
        if path in seen:
            continue
        seen.add(path)
        try:
            font_bytes = path.read_bytes()
            decision = evaluate_embedding(io.BytesIO(font_bytes))
            if not decision.can_subset:
                continue
            cmap_unicodes, font = _load_cmap(path)
            try:
                if not required_unicodes.issubset(cmap_unicodes):
                    continue
            finally:
                if font is not None:
                    font.close()
        except Exception:
            continue
        similarity = _similarity(embedded, family, style, path)
        if similarity < minimum_similarity:
            continue
        candidates.append(FontMatchCandidate(path, family, style, weight, similarity, cmap_unicodes, decision))
    candidates.sort(key=lambda c: (c.similarity, len(c.cmap_unicodes) >= len(required_unicodes)), reverse=True)
    return candidates
