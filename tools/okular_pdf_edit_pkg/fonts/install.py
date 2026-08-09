"""Install Phase A subset fonts into page resources."""

from dataclasses import dataclass

import pikepdf

from ..util.resources import ensure_dictionary, ensure_page_resources
from .encode import EncodingStrategy
from .tounicode import build_simple_tounicode_cmap


@dataclass
class InstalledFont:
    new_resource_name: pikepdf.Name
    font_dict: pikepdf.Dictionary
    encoding_strategy: EncodingStrategy


def _unique_font_name(page):
    resources = ensure_page_resources(page)
    fonts = ensure_dictionary(resources, "/Font")
    counter = 1
    while True:
        candidate = pikepdf.Name(f"/FEditSubset{counter:03d}")
        if candidate not in fonts:
            return candidate
        counter += 1


def _winansi_codepoints(unicodes):
    codepoints = {}
    for codepoint in sorted(unicodes):
        try:
            encoded = chr(codepoint).encode("cp1252")
        except UnicodeEncodeError:
            continue
        if len(encoded) == 1:
            codepoints[encoded[0]] = codepoint
    return codepoints


def install_subset_into_page(pdf, page, original_ref, subset):
    if subset.is_cidfont or subset.output_subtype != "TrueType":
        raise ValueError("only simple TrueType subset installation is supported in Phase A")

    code_to_unicode = _winansi_codepoints(subset.unicodes_present)
    if not code_to_unicode:
        raise ValueError("subset has no WinAnsi-encodable glyphs")
    first_char = min(code_to_unicode)
    last_char = max(code_to_unicode)
    widths = []
    for code in range(first_char, last_char + 1):
        codepoint = code_to_unicode.get(code)
        widths.append(float(subset.widths.get(codepoint, 1000.0)) if codepoint is not None else 1000.0)

    font_file = pdf.make_stream(subset.font_bytes)
    font_file["/Length1"] = len(subset.font_bytes)
    metrics = subset.metrics
    descriptor = pikepdf.Dictionary({
        "/Type": pikepdf.Name("/FontDescriptor"),
        "/FontName": pikepdf.Name("/" + subset.new_postscript_name),
        "/Flags": int(metrics.flags),
        "/FontBBox": pikepdf.Array(metrics.font_bbox),
        "/ItalicAngle": float(metrics.italic_angle),
        "/Ascent": float(metrics.ascent),
        "/Descent": float(metrics.descent),
        "/CapHeight": float(metrics.cap_height),
        "/StemV": float(metrics.stem_v),
        "/FontFile2": font_file,
    })
    font_dict = pikepdf.Dictionary({
        "/Type": pikepdf.Name("/Font"),
        "/Subtype": pikepdf.Name("/TrueType"),
        "/BaseFont": pikepdf.Name("/" + subset.new_postscript_name),
        "/FirstChar": first_char,
        "/LastChar": last_char,
        "/Widths": pikepdf.Array(widths),
        "/Encoding": pikepdf.Name("/WinAnsiEncoding"),
        "/FontDescriptor": descriptor,
        "/ToUnicode": pdf.make_stream(build_simple_tounicode_cmap({code: (unicode,) for code, unicode in code_to_unicode.items()})),
    })

    resource_name = _unique_font_name(page)
    resources = ensure_page_resources(page)
    fonts = ensure_dictionary(resources, "/Font")
    fonts[resource_name] = font_dict
    return InstalledFont(resource_name, font_dict, EncodingStrategy.WINANSI)
