#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Ricardo CSC
# SPDX-License-Identifier: GPL-2.0-or-later

import io
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

import pikepdf
from fontTools.subset import Options, Subsetter
from fontTools.ttLib import TTFont

from okular_pdf_edit_pkg.apply.pipeline import apply_operations
from okular_pdf_edit_pkg.fonts.cache import cache_key_for
from okular_pdf_edit_pkg.fonts.embedding_rights import EmbeddingPolicy, evaluate_embedding
from okular_pdf_edit_pkg.fonts.encode import EncodingStrategy, UnencodableError, encode_text
from okular_pdf_edit_pkg.fonts.extract import find_embedded_font, load_with_fonttools, read_font_bytes
from okular_pdf_edit_pkg.fonts.install import install_subset_into_page
from okular_pdf_edit_pkg.fonts.match import MissingGlyphsAndNoSystemMatch, find_system_fonts_for
from okular_pdf_edit_pkg.fonts.subset import MissingGlyphsError, resubset_existing_glyphs, subset_from_system_match
from okular_pdf_edit_pkg.fonts.tounicode import build_simple_tounicode_cmap, build_tounicode_cmap
from okular_pdf_edit_pkg.inspect.page import inspect_page
from okular_pdf_edit_pkg.qa.csi_check import check_content_stream_invariants
from okular_pdf_edit_pkg.qa.render_diff import compare_pdfs
from okular_pdf_edit_pkg.util.format import pdf_literal


def fontconfig_file(pattern="DejaVu Serif"):
    completed = subprocess.run(
        ["fc-match", "-f", "%{file}", pattern],
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        check=False,
    )
    path = Path(completed.stdout.strip())
    if completed.returncode != 0 or not path.is_file():
        raise unittest.SkipTest(f"fontconfig did not resolve {pattern!r}")
    return path


def subset_font_bytes(text, fs_type=0):
    font = TTFont(fontconfig_file(), lazy=False)
    if "OS/2" in font:
        font["OS/2"].fsType = fs_type
    options = Options()
    options.layout_features = ["*"]
    options.notdef_outline = True
    options.recalc_bounds = True
    options.recalc_timestamp = False
    options.canonical_order = True
    options.hinting = True
    options.name_IDs = ["*"]
    options.name_legacy = True
    options.name_languages = ["*"]
    options.glyph_names = True
    for table in ("DSIG", "FFTM"):
        if table not in options.drop_tables:
            options.drop_tables.append(table)
    subsetter = Subsetter(options=options)
    subsetter.populate(unicodes={ord(ch) for ch in text})
    subsetter.subset(font)
    buffer = io.BytesIO()
    font.save(buffer)
    return buffer.getvalue()


def make_simple_embedded_text_pdf(path, text="trapaceiro astuto", fs_type=0):
    font_bytes = subset_font_bytes(text, fs_type=fs_type)
    font = TTFont(io.BytesIO(font_bytes), lazy=False)
    cmap = font.getBestCmap() or {}
    hmtx = font["hmtx"].metrics
    units_per_em = float(font["head"].unitsPerEm)
    encoded = text.encode("cp1252")
    first_char = min(encoded)
    last_char = max(encoded)
    widths = []
    for code in range(first_char, last_char + 1):
        glyph_name = cmap.get(code)
        advance = hmtx.get(glyph_name, (units_per_em, 0))[0] if glyph_name else units_per_em
        widths.append(float(advance) * 1000.0 / units_per_em)

    pdf = pikepdf.Pdf.new()
    page = pdf.add_blank_page(page_size=(260, 320))
    font_file = pdf.make_stream(font_bytes)
    font_file["/Length1"] = len(font_bytes)
    descriptor = pikepdf.Dictionary({
        "/Type": pikepdf.Name("/FontDescriptor"),
        "/FontName": pikepdf.Name("/ABCDEF+DejaVuSerif"),
        "/Flags": 34,
        "/FontBBox": pikepdf.Array([float(font["head"].xMin), float(font["head"].yMin), float(font["head"].xMax), float(font["head"].yMax)]),
        "/ItalicAngle": float(getattr(font.get("post"), "italicAngle", 0.0)),
        "/Ascent": float(font["hhea"].ascent) * 1000.0 / units_per_em,
        "/Descent": float(font["hhea"].descent) * 1000.0 / units_per_em,
        "/CapHeight": float(getattr(font.get("OS/2"), "sCapHeight", font["hhea"].ascent)) * 1000.0 / units_per_em,
        "/StemV": 80,
        "/FontFile2": font_file,
    })
    page.Resources = pikepdf.Dictionary({
        "/Font": pikepdf.Dictionary({
            "/F1": pikepdf.Dictionary({
                "/Type": pikepdf.Name("/Font"),
                "/Subtype": pikepdf.Name("/TrueType"),
                "/BaseFont": pikepdf.Name("/ABCDEF+DejaVuSerif"),
                "/FirstChar": first_char,
                "/LastChar": last_char,
                "/Widths": pikepdf.Array(widths),
                "/Encoding": pikepdf.Name("/WinAnsiEncoding"),
                "/FontDescriptor": descriptor,
                "/ToUnicode": pdf.make_stream(build_simple_tounicode_cmap({code: (code,) for code in encoded})),
            }),
        }),
    })
    page.Contents = pdf.make_stream(f"BT\n/F1 18 Tf\n1 0 0 1 24 230 Tm\n{pdf_literal(text)} Tj\nET\n".encode("latin-1"))
    pdf.save(path)
    return font_bytes


def pdftotext(path):
    completed = subprocess.run(["pdftotext", str(path), "-"], text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False)
    if completed.returncode != 0:
        raise AssertionError(completed.stderr)
    return completed.stdout


class EmbeddingRightsTest(unittest.TestCase):
    def test_no_subsetting_fstype_is_blocked(self):
        decision = evaluate_embedding(io.BytesIO(subset_font_bytes("abc", fs_type=0x0100)))
        self.assertEqual(decision.policy, EmbeddingPolicy.NO_SUBSET)
        self.assertFalse(decision.can_subset)

    def test_installable_font_can_subset(self):
        decision = evaluate_embedding(io.BytesIO(subset_font_bytes("abc", fs_type=0)))
        self.assertEqual(decision.policy, EmbeddingPolicy.INSTALLABLE)
        self.assertTrue(decision.can_subset)


class ExtractAndSubsetTest(unittest.TestCase):
    def test_extract_truetype_fontfile2_and_load_cmap(self):
        with tempfile.TemporaryDirectory(prefix="okular-font-extract-") as workdir_name:
            pdf_path = Path(workdir_name) / "font.pdf"
            make_simple_embedded_text_pdf(pdf_path)
            with pikepdf.open(pdf_path) as pdf:
                ref = find_embedded_font(pdf.pages[0], "/F1")
                self.assertEqual(ref.file_subtype, "TrueType")
                self.assertTrue(ref.has_subset_prefix)
                self.assertFalse(ref.is_cidfont)
                self.assertEqual(ref.raw_base_name, "DejaVuSerif")
                font_bytes = read_font_bytes(ref)
                self.assertGreater(len(font_bytes), 1000)
                loaded = load_with_fonttools(ref)
                self.assertIn(ord("t"), loaded.getBestCmap())

    def test_resubset_is_deterministic_and_uses_cache(self):
        with tempfile.TemporaryDirectory(prefix="okular-font-cache-") as workdir_name:
            cache_home = Path(workdir_name) / "cache"
            old_cache = os.environ.get("XDG_CACHE_HOME")
            os.environ["XDG_CACHE_HOME"] = str(cache_home)
            try:
                pdf_path = Path(workdir_name) / "font.pdf"
                make_simple_embedded_text_pdf(pdf_path)
                with pikepdf.open(pdf_path) as pdf:
                    ref = find_embedded_font(pdf.pages[0], "/F1")
                    decision = evaluate_embedding(io.BytesIO(read_font_bytes(ref)))
                    key = cache_key_for(ref, frozenset(ord(ch) for ch in "trapaceiro astuto"))
                    first = resubset_existing_glyphs(ref, decision)
                    second = resubset_existing_glyphs(ref, decision)
                self.assertEqual(first.new_postscript_name, second.new_postscript_name)
                self.assertEqual(first.unicodes_present, second.unicodes_present)
                self.assertFalse(first.cache_hit)
                self.assertTrue(second.cache_hit)
                self.assertTrue((cache_home / "okular-pdf-edit" / "fonts" / key.font_sha256[:2]).is_dir())
            finally:
                if old_cache is None:
                    os.environ.pop("XDG_CACHE_HOME", None)
                else:
                    os.environ["XDG_CACHE_HOME"] = old_cache

    def test_resubset_rejects_missing_glyph(self):
        with tempfile.TemporaryDirectory(prefix="okular-font-missing-") as workdir_name:
            pdf_path = Path(workdir_name) / "font.pdf"
            make_simple_embedded_text_pdf(pdf_path)
            with pikepdf.open(pdf_path) as pdf:
                ref = find_embedded_font(pdf.pages[0], "/F1")
                decision = evaluate_embedding(io.BytesIO(read_font_bytes(ref)))
                with self.assertRaises(MissingGlyphsError) as raised:
                    resubset_existing_glyphs(ref, decision, frozenset({ord("m")}))
        self.assertIn(ord("m"), raised.exception.missing)


class EncodingAndInstallTest(unittest.TestCase):
    def test_tounicode_supports_ligature_sequences(self):
        cmap = build_tounicode_cmap({38: (ord("f"), ord("i"))}, is_cidfont=False).decode("ascii")
        self.assertIn("<0026> <00660069>", cmap)

    def test_winansi_encoder_rejects_codepoint_outside_subset(self):
        with tempfile.TemporaryDirectory(prefix="okular-font-encode-") as workdir_name:
            pdf_path = Path(workdir_name) / "font.pdf"
            make_simple_embedded_text_pdf(pdf_path)
            with pikepdf.open(pdf_path) as pdf:
                ref = find_embedded_font(pdf.pages[0], "/F1")
                subset = resubset_existing_glyphs(ref, evaluate_embedding(io.BytesIO(read_font_bytes(ref))))
        self.assertEqual(encode_text("ato", subset, EncodingStrategy.WINANSI), b"ato")
        with self.assertRaises(UnencodableError):
            encode_text("中", subset, EncodingStrategy.WINANSI)

    def test_install_adds_subset_without_removing_original_font(self):
        with tempfile.TemporaryDirectory(prefix="okular-font-install-") as workdir_name:
            pdf_path = Path(workdir_name) / "font.pdf"
            make_simple_embedded_text_pdf(pdf_path)
            with pikepdf.open(pdf_path, allow_overwriting_input=True) as pdf:
                page = pdf.pages[0]
                ref = find_embedded_font(page, "/F1")
                subset = resubset_existing_glyphs(ref, evaluate_embedding(io.BytesIO(read_font_bytes(ref))))
                installed = install_subset_into_page(pdf, page, ref, subset)
                self.assertIn("/F1", page.Resources.Font)
                self.assertIn(installed.new_resource_name, page.Resources.Font)
                self.assertNotEqual(str(installed.new_resource_name), "/F1")
                pdf.save(pdf_path)


class FontConfigMatchTest(unittest.TestCase):
    def test_find_system_match_for_extra_latin_glyph(self):
        with tempfile.TemporaryDirectory(prefix="okular-font-match-") as workdir_name:
            pdf_path = Path(workdir_name) / "font.pdf"
            make_simple_embedded_text_pdf(pdf_path)
            with pikepdf.open(pdf_path) as pdf:
                ref = find_embedded_font(pdf.pages[0], "/F1")
                candidates = find_system_fonts_for(ref, frozenset({ord("ç")}))
        self.assertTrue(candidates)
        self.assertGreaterEqual(candidates[0].similarity, 0.7)
        self.assertIn(ord("ç"), candidates[0].cmap_unicodes)
        self.assertTrue(candidates[0].decision.can_subset)

    def test_system_subset_for_extra_glyph_inherits_original_metrics(self):
        with tempfile.TemporaryDirectory(prefix="okular-font-system-subset-") as workdir_name:
            pdf_path = Path(workdir_name) / "font.pdf"
            make_simple_embedded_text_pdf(pdf_path)
            with pikepdf.open(pdf_path) as pdf:
                ref = find_embedded_font(pdf.pages[0], "/F1")
                original_subset = resubset_existing_glyphs(ref, evaluate_embedding(io.BytesIO(read_font_bytes(ref))))
                candidate = find_system_fonts_for(ref, frozenset({ord("ç")}))[0]
                subset = subset_from_system_match(candidate, original_subset.unicodes_present | frozenset({ord("ç")}), inherit_metrics_from=ref)
        self.assertIn(ord("ç"), subset.unicodes_present)
        self.assertIn(ord("ç"), subset.widths)
        self.assertAlmostEqual(subset.metrics.ascent, original_subset.metrics.ascent, delta=abs(original_subset.metrics.ascent) * 0.02)
        self.assertAlmostEqual(subset.metrics.descent, original_subset.metrics.descent, delta=max(1.0, abs(original_subset.metrics.descent) * 0.02))


class RebakeIntegrationTest(unittest.TestCase):
    def test_inspect_page_reports_phase_a_rebake_fields(self):
        with tempfile.TemporaryDirectory(prefix="okular-font-inspect-") as workdir_name:
            pdf_path = Path(workdir_name) / "font.pdf"
            make_simple_embedded_text_pdf(pdf_path)
            text_obj = inspect_page(pdf_path, 1)["objects"][0]
        self.assertFalse(text_obj["editableText"])
        self.assertTrue(text_obj["textRebakeAvailable"])
        self.assertEqual(text_obj["embeddedFontPolicy"], "installable")
        self.assertEqual(text_obj["fontFileSubtype"], "TrueType")
        self.assertFalse(text_obj["fontIsCidfont"])
        self.assertIn(ord("t"), text_obj["embeddedGlyphUnicodes"])

    def test_phase_a_rebake_round_trips_searchable_text(self):
        with tempfile.TemporaryDirectory(prefix="okular-font-rebake-") as workdir_name:
            workdir = Path(workdir_name)
            before_pdf = workdir / "before.pdf"
            after_pdf = workdir / "after.pdf"
            make_simple_embedded_text_pdf(before_pdf)
            shutil.copy2(before_pdf, after_pdf)
            text_obj = inspect_page(after_pdf, 1)["objects"][0]
            result = apply_operations(after_pdf, {
                "version": 1,
                "operations": [
                    {
                        "type": "editOriginalTextRebake",
                        "page": 1,
                        "sourceOperationIndex": text_obj["sourceOperationIndex"],
                        "streamOperationIndex": text_obj["streamOperationIndex"],
                        "fontResource": text_obj["fontResource"],
                        "fontFileSha256": text_obj["fontFileSha256"],
                        "textOperator": text_obj["textOperator"],
                        "oldText": "trapaceiro astuto",
                        "text": "astuto trapaceiro",
                        "rect": text_obj["rect"],
                        "oldPdfRect": text_obj["pdfRect"],
                    }
                ],
            })
            self.assertTrue(result["ok"])
            self.assertEqual(result["rebakes"], 1)
            self.assertTrue(check_content_stream_invariants(after_pdf)["ok"])
            self.assertIn("astuto trapaceiro", pdftotext(after_pdf))
            self.assertNotIn("trapaceiro astuto", pdftotext(after_pdf))
            self.assertFalse(compare_pdfs(before_pdf, after_pdf, tolerance=0.001)["ok"])
            self.assertEqual(subprocess.run(["qpdf", "--check", str(after_pdf)], stdout=subprocess.PIPE, stderr=subprocess.PIPE).returncode, 0)
            fonts = subprocess.run(["pdffonts", str(after_pdf)], text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False)
            self.assertEqual(fonts.returncode, 0, fonts.stderr)
            self.assertGreaterEqual(fonts.stdout.count("yes yes"), 2, fonts.stdout)

    def test_phase_b_rebake_accepts_latin_text_outside_original_subset(self):
        with tempfile.TemporaryDirectory(prefix="okular-font-rebake-extra-latin-") as workdir_name:
            workdir = Path(workdir_name)
            pdf_path = workdir / "font.pdf"
            make_simple_embedded_text_pdf(pdf_path)
            text_obj = inspect_page(pdf_path, 1)["objects"][0]
            result = apply_operations(pdf_path, {
                "version": 1,
                "operations": [
                    {
                        "type": "editOriginalTextRebake",
                        "page": 1,
                        "sourceOperationIndex": text_obj["sourceOperationIndex"],
                        "streamOperationIndex": text_obj["streamOperationIndex"],
                        "fontResource": text_obj["fontResource"],
                        "fontFileSha256": text_obj["fontFileSha256"],
                        "textOperator": text_obj["textOperator"],
                        "oldText": "trapaceiro astuto",
                        "text": "astuto malandro",
                        "rect": text_obj["rect"],
                        "oldPdfRect": text_obj["pdfRect"],
                    }
                ],
            })
            self.assertTrue(result["ok"])
            self.assertGreaterEqual(result.get("fontSystemMatches", 0), 1)
            self.assertIn("astuto malandro", pdftotext(pdf_path))
            self.assertNotIn("trapaceiro astuto", pdftotext(pdf_path))
    def test_phase_b_rebake_adds_new_cedilla_with_system_font(self):
        with tempfile.TemporaryDirectory(prefix="okular-font-rebake-phase-b-") as workdir_name:
            workdir = Path(workdir_name)
            before_pdf = workdir / "before.pdf"
            after_pdf = workdir / "after.pdf"
            make_simple_embedded_text_pdf(before_pdf)
            shutil.copy2(before_pdf, after_pdf)
            text_obj = inspect_page(after_pdf, 1)["objects"][0]
            result = apply_operations(after_pdf, {
                "version": 1,
                "operations": [
                    {
                        "type": "editOriginalTextRebake",
                        "page": 1,
                        "sourceOperationIndex": text_obj["sourceOperationIndex"],
                        "streamOperationIndex": text_obj["streamOperationIndex"],
                        "fontResource": text_obj["fontResource"],
                        "fontFileSha256": text_obj["fontFileSha256"],
                        "textOperator": text_obj["textOperator"],
                        "oldText": "trapaceiro astuto",
                        "text": "trapaçeiro astuto",
                        "rect": text_obj["rect"],
                        "oldPdfRect": text_obj["pdfRect"],
                    }
                ],
            })
            self.assertTrue(result["ok"])
            self.assertEqual(result["rebakes"], 1)
            self.assertGreaterEqual(result.get("fontSystemMatches", 0), 1)
            self.assertTrue(check_content_stream_invariants(after_pdf)["ok"])
            self.assertIn("trapaçeiro astuto", pdftotext(after_pdf))
            self.assertNotIn("trapaceiro astuto", pdftotext(after_pdf))
            self.assertEqual(subprocess.run(["qpdf", "--check", str(after_pdf)], stdout=subprocess.PIPE, stderr=subprocess.PIPE).returncode, 0)
            fonts = subprocess.run(["pdffonts", str(after_pdf)], text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False)
            self.assertEqual(fonts.returncode, 0, fonts.stderr)
            self.assertGreaterEqual(fonts.stdout.count("yes yes"), 2, fonts.stdout)

    def test_phase_b_rebake_reports_no_system_match(self):
        with tempfile.TemporaryDirectory(prefix="okular-font-rebake-no-match-") as workdir_name:
            workdir = Path(workdir_name)
            pdf_path = workdir / "font.pdf"
            make_simple_embedded_text_pdf(pdf_path)
            text_obj = inspect_page(pdf_path, 1)["objects"][0]
            with self.assertRaises(MissingGlyphsAndNoSystemMatch) as raised:
                apply_operations(pdf_path, {
                    "version": 1,
                    "operations": [
                        {
                            "type": "editOriginalTextRebake",
                            "page": 1,
                            "sourceOperationIndex": text_obj["sourceOperationIndex"],
                            "streamOperationIndex": text_obj["streamOperationIndex"],
                            "fontResource": text_obj["fontResource"],
                            "fontFileSha256": text_obj["fontFileSha256"],
                            "textOperator": text_obj["textOperator"],
                            "oldText": "trapaceiro astuto",
                            "text": "trapaceiro 中",
                            "rect": text_obj["rect"],
                            "oldPdfRect": text_obj["pdfRect"],
                        }
                    ],
                })
            self.assertIn(ord("中"), raised.exception.missing)
            self.assertIn("trapaceiro astuto", pdftotext(pdf_path))


if __name__ == "__main__":
    unittest.main()
