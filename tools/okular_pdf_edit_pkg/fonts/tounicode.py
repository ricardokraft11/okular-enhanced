"""ToUnicode CMap builders for subset fonts."""


def _unicode_hex(sequence):
    return "".join(chr(codepoint).encode("utf-16-be").hex().upper() for codepoint in sequence)


def build_tounicode_cmap(glyph_to_unicode, is_cidfont=False):
    entries = sorted((int(code), tuple(value)) for code, value in glyph_to_unicode.items())
    lines = [
        "/CIDInit /ProcSet findresource begin\n",
        "12 dict begin\n",
        "begincmap\n",
        "/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def\n",
        "/CMapName /OkularPdfEditSubsetToUnicode def\n",
        "/CMapType 2 def\n",
        "1 begincodespacerange\n",
        "<0000> <FFFF>\n",
        "endcodespacerange\n",
    ]
    for index in range(0, len(entries), 100):
        chunk = entries[index:index + 100]
        lines.append(f"{len(chunk)} beginbfchar\n")
        for code, sequence in chunk:
            lines.append(f"<{code:04X}> <{_unicode_hex(sequence)}>\n")
        lines.append("endbfchar\n")
    lines.extend(["endcmap\n", "CMapName currentdict /CMap defineresource pop\n", "end\n", "end\n"])
    return "".join(lines).encode("ascii")


def build_simple_tounicode_cmap(code_to_unicode):
    return build_tounicode_cmap(code_to_unicode, is_cidfont=False)
