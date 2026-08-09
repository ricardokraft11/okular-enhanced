"""Embedding-rights policy for fonts used by PDF edit rebake operations."""

from dataclasses import dataclass
from enum import Enum

from .. import optional_deps


class EmbeddingPolicy(Enum):
    INSTALLABLE = "installable"
    EDITABLE = "editable"
    PRINT_PREVIEW = "preview"
    RESTRICTED = "restricted"
    NO_SUBSET = "no_subset"
    BITMAP_ONLY = "bitmap_only"


@dataclass(frozen=True)
class EmbeddingDecision:
    policy: EmbeddingPolicy
    can_subset: bool
    can_edit: bool
    reason: str
    fs_type_raw: int


def _open_font(font_path_or_stream):
    if optional_deps.TTFont is None:
        raise RuntimeError("fontTools is not available")
    if hasattr(font_path_or_stream, "seek"):
        font_path_or_stream.seek(0)
    return optional_deps.TTFont(font_path_or_stream, lazy=False)


def evaluate_embedding(font_path_or_stream):
    try:
        font = _open_font(font_path_or_stream)
    except Exception as exc:
        return EmbeddingDecision(
            EmbeddingPolicy.RESTRICTED,
            can_subset=False,
            can_edit=False,
            reason=f"font could not be opened by fontTools: {type(exc).__name__}: {exc}",
            fs_type_raw=-1,
        )

    try:
        fs_type = int(getattr(font["OS/2"], "fsType", 0))
    except KeyError:
        return EmbeddingDecision(
            EmbeddingPolicy.PRINT_PREVIEW,
            can_subset=True,
            can_edit=False,
            reason="font has no OS/2 table; allowing conservative same-glyph subsetting only",
            fs_type_raw=0,
        )
    finally:
        font.close()

    if fs_type & 0x0002:
        return EmbeddingDecision(EmbeddingPolicy.RESTRICTED, False, False, "OS/2.fsType restricted license bit is set", fs_type)
    if fs_type & 0x0100:
        return EmbeddingDecision(EmbeddingPolicy.NO_SUBSET, False, False, "OS/2.fsType no-subsetting bit is set", fs_type)
    if fs_type & 0x0200:
        return EmbeddingDecision(EmbeddingPolicy.BITMAP_ONLY, False, False, "OS/2.fsType bitmap-only bit is set", fs_type)
    if fs_type & 0x0008:
        return EmbeddingDecision(EmbeddingPolicy.EDITABLE, True, True, "OS/2.fsType editable embedding", fs_type)
    if fs_type & 0x0004:
        return EmbeddingDecision(EmbeddingPolicy.PRINT_PREVIEW, True, False, "OS/2.fsType preview/print embedding", fs_type)
    return EmbeddingDecision(EmbeddingPolicy.INSTALLABLE, True, True, "OS/2.fsType installable embedding", fs_type)
