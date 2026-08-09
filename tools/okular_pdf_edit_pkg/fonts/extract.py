"""Extract embedded font streams from a PDF page resource dictionary."""

import hashlib
import io
import re
from dataclasses import dataclass

import pikepdf

from .. import optional_deps
from ..util.resources import page_resource


@dataclass
class EmbeddedFontRef:
    font_dict: pikepdf.Dictionary
    descriptor: pikepdf.Dictionary
    file_stream: pikepdf.Stream
    file_subtype: str
    base_name: str
    raw_base_name: str
    has_subset_prefix: bool
    is_cidfont: bool
    descendant: pikepdf.Dictionary | None = None

    @property
    def font_sha256(self):
        return hashlib.sha256(read_font_bytes(self)).hexdigest()


def _strip_pdf_name(value):
    return str(value or "").lstrip("/")


def _split_subset_name(base_name):
    if re.match(r"^[A-Z]{6}\+", base_name):
        return base_name[7:], True
    return base_name, False


def _font_descriptor_and_stream(font, is_cidfont=False):
    descriptor = font.get("/FontDescriptor")
    if descriptor is None:
        raise LookupError("font has no /FontDescriptor")
    if descriptor.get("/FontFile2") is not None:
        return descriptor, descriptor["/FontFile2"], "TrueType"
    if descriptor.get("/FontFile") is not None:
        return descriptor, descriptor["/FontFile"], "Type1"
    if descriptor.get("/FontFile3") is not None:
        stream = descriptor["/FontFile3"]
        subtype = _strip_pdf_name(stream.get("/Subtype"))
        if subtype == "OpenType":
            return descriptor, stream, "OpenType"
        if subtype == "Type1C":
            return descriptor, stream, "Type1C"
        if subtype == "CIDFontType0C":
            return descriptor, stream, "CIDFontType0C"
        return descriptor, stream, subtype or ("CIDFontType0C" if is_cidfont else "FontFile3")
    raise LookupError("font descriptor has no /FontFile, /FontFile2, or /FontFile3 stream")


def find_embedded_font(page, font_resource_name):
    font = page_resource(page, "/Font", font_resource_name)
    if font is None:
        raise LookupError(f"font resource not found: {font_resource_name}")

    subtype = font.get("/Subtype")
    base_name = _strip_pdf_name(font.get("/BaseFont"))
    raw_base_name, has_subset_prefix = _split_subset_name(base_name)
    is_cidfont = subtype == pikepdf.Name("/Type0")
    descendant = None
    target_font = font
    if is_cidfont:
        descendants = font.get("/DescendantFonts")
        if not descendants:
            raise LookupError("Type0 font has no /DescendantFonts")
        descendant = descendants[0]
        target_font = descendant
        if not base_name:
            base_name = _strip_pdf_name(descendant.get("/BaseFont"))
            raw_base_name, has_subset_prefix = _split_subset_name(base_name)

    descriptor, stream, file_subtype = _font_descriptor_and_stream(target_font, is_cidfont=is_cidfont)
    return EmbeddedFontRef(
        font_dict=font,
        descriptor=descriptor,
        file_stream=stream,
        file_subtype=file_subtype,
        base_name=base_name,
        raw_base_name=raw_base_name,
        has_subset_prefix=has_subset_prefix,
        is_cidfont=is_cidfont,
        descendant=descendant,
    )


def read_font_bytes(ref):
    return bytes(ref.file_stream.read_bytes())


def load_with_fonttools(ref):
    if optional_deps.TTFont is None:
        raise RuntimeError("fontTools is not available")
    return optional_deps.TTFont(io.BytesIO(read_font_bytes(ref)), lazy=False)
