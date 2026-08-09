"""FontTools wrapper for SQ1 Phase A same-glyph re-subsetting."""

import hashlib
import io
from dataclasses import dataclass, replace
from pathlib import Path

from fontTools.subset import Options, Subsetter

from .. import optional_deps
from .cache import cache_key_for, cache_key_for_bytes, load_or_compute
from .extract import read_font_bytes


class MissingGlyphsError(ValueError):
    def __init__(self, missing):
        self.missing = frozenset(int(value) for value in missing)
        message = "missing glyphs in embedded subset: " + ", ".join(f"U+{value:04X}" for value in sorted(self.missing))
        super().__init__(message)


@dataclass(frozen=True)
class SubsetMetrics:
    font_bbox: tuple[float, float, float, float]
    ascent: float
    descent: float
    cap_height: float
    italic_angle: float
    stem_v: float
    flags: int


@dataclass(frozen=True)
class SubsetResult:
    font_bytes: bytes
    glyph_count: int
    unicodes_present: frozenset[int]
    new_postscript_name: str
    metrics: SubsetMetrics
    is_cidfont: bool
    output_subtype: str
    unicode_to_gid: dict[int, int]
    widths: dict[int, float]
    glyph_to_unicode: dict[int, tuple[int, ...]]
    cache_hit: bool = False


def _generate_subset_prefix(font_bytes, unicodes):
    unicode_bytes = b"".join(int(value).to_bytes(4, "big", signed=False) for value in sorted(unicodes))
    digest = hashlib.sha256(font_bytes + unicode_bytes).digest()
    alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    return "".join(alphabet[byte % 26] for byte in digest[:6])


def _subset_options():
    options = Options()
    options.layout_features = ["*"]
    options.notdef_outline = True
    options.recalc_bounds = True
    options.recalc_timestamp = False
    options.canonical_order = True
    options.hinting = True
    options.desubroutinize = False
    options.name_IDs = ["*"]
    options.name_legacy = True
    options.name_languages = ["*"]
    options.glyph_names = True
    for table in ("DSIG", "FFTM"):
        if table not in options.drop_tables:
            options.drop_tables.append(table)
    return options


def _font_metrics(font):
    head = font["head"]
    units_per_em = float(head.unitsPerEm)

    def scale(value):
        return float(value) * 1000.0 / units_per_em

    flags = 32
    try:
        if getattr(font["post"], "isFixedPitch", 0):
            flags |= 1
    except KeyError:
        pass
    return SubsetMetrics(
        font_bbox=tuple(scale(value) for value in (head.xMin, head.yMin, head.xMax, head.yMax)),
        ascent=scale(getattr(font["hhea"], "ascent", 800)),
        descent=scale(getattr(font["hhea"], "descent", -200)),
        cap_height=scale(getattr(font.get("OS/2"), "sCapHeight", getattr(font["hhea"], "ascent", 800))),
        italic_angle=float(getattr(font.get("post"), "italicAngle", 0.0)),
        stem_v=80.0,
        flags=flags,
    )


def _result_from_font(font, font_bytes, ref, target_unicodes):
    cmap = font.getBestCmap() or {}
    glyph_order = font.getGlyphOrder()
    glyph_ids = {name: index for index, name in enumerate(glyph_order)}
    hmtx = font["hmtx"].metrics if "hmtx" in font else {}
    units_per_em = float(font["head"].unitsPerEm)
    unicodes_present = frozenset(codepoint for codepoint in target_unicodes if codepoint in cmap)
    unicode_to_gid = {}
    widths = {}
    glyph_to_unicode = {}
    for codepoint in sorted(unicodes_present):
        glyph_name = cmap.get(codepoint)
        glyph_id = glyph_ids.get(glyph_name)
        if glyph_id is None:
            continue
        unicode_to_gid[codepoint] = glyph_id
        glyph_to_unicode[glyph_id] = (codepoint,)
        advance = hmtx.get(glyph_name, (units_per_em, 0))[0]
        widths[codepoint] = float(advance) * 1000.0 / units_per_em

    return SubsetResult(
        font_bytes=font_bytes,
        glyph_count=len(glyph_order),
        unicodes_present=unicodes_present,
        new_postscript_name=f"{_generate_subset_prefix(font_bytes, unicodes_present)}+{ref.raw_base_name or 'SubsetFont'}",
        metrics=_font_metrics(font),
        is_cidfont=ref.is_cidfont,
        output_subtype="OpenType-CFF" if "CFF " in font or "CFF2" in font else "TrueType",
        unicode_to_gid=unicode_to_gid,
        widths=widths,
        glyph_to_unicode=glyph_to_unicode,
        cache_hit=False,
    )


def resubset_existing_glyphs(ref, decision, extra_unicodes=frozenset()):
    if ref.is_cidfont:
        raise ValueError("cidfont-unsupported-in-phase-a")
    if not decision.can_subset:
        raise ValueError(decision.reason)
    if optional_deps.TTFont is None:
        raise RuntimeError("fontTools is not available")

    original_bytes = read_font_bytes(ref)
    original_font = optional_deps.TTFont(io.BytesIO(original_bytes), lazy=False)
    original_cmap = original_font.getBestCmap() or {}
    existing_unicodes = frozenset(int(value) for value in original_cmap.keys())
    missing = set(int(value) for value in extra_unicodes) - existing_unicodes
    if missing:
        raise MissingGlyphsError(missing)
    target_unicodes = existing_unicodes | frozenset(int(value) for value in extra_unicodes)
    key = cache_key_for(ref, target_unicodes)

    def compute():
        font = optional_deps.TTFont(io.BytesIO(original_bytes), lazy=False)
        subsetter = Subsetter(options=_subset_options())
        subsetter.populate(unicodes=target_unicodes)
        subsetter.subset(font)
        buffer = io.BytesIO()
        font.save(buffer)
        subset_bytes = buffer.getvalue()
        return _result_from_font(font, subset_bytes, ref, target_unicodes)

    try:
        return load_or_compute(key, compute)
    finally:
        original_font.close()


def _metrics_from_ref(ref):
    font = optional_deps.TTFont(io.BytesIO(read_font_bytes(ref)), lazy=False)
    try:
        return _font_metrics(font)
    finally:
        font.close()


def subset_from_system_match(candidate, union_unicodes, inherit_metrics_from=None):
    if optional_deps.TTFont is None:
        raise RuntimeError("fontTools is not available")
    if not candidate.decision.can_subset:
        raise ValueError(candidate.decision.reason)
    union_unicodes = frozenset(int(value) for value in union_unicodes)
    missing = union_unicodes - candidate.cmap_unicodes
    if missing:
        raise MissingGlyphsError(missing)
    font_bytes = Path(candidate.file_path).read_bytes()
    key = cache_key_for_bytes(font_bytes, union_unicodes)

    def compute():
        font = optional_deps.TTFont(io.BytesIO(font_bytes), lazy=False, fontNumber=0)
        try:
            subsetter = Subsetter(options=_subset_options())
            subsetter.populate(unicodes=union_unicodes)
            subsetter.subset(font)
            buffer = io.BytesIO()
            font.save(buffer)
            subset_bytes = buffer.getvalue()
            raw_name = getattr(candidate, "family", "SystemFont") or "SystemFont"
            ref_proxy = type("SystemFontRef", (), {"raw_base_name": raw_name.replace(" ", ""), "is_cidfont": False})()
            return _result_from_font(font, subset_bytes, ref_proxy, union_unicodes)
        finally:
            font.close()

    result = load_or_compute(key, compute)
    if inherit_metrics_from is not None:
        # The expensive subset bytes are cacheable by system-font bytes + unicode set,
        # but layout metrics must remain tied to the PDF's original embedded font.
        # Apply inherited metrics after cache load so two PDFs using the same system
        # fallback cannot poison each other's spacing/ascent/descent metadata.
        return replace(result, metrics=_metrics_from_ref(inherit_metrics_from))
    return result
