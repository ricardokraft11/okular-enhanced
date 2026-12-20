#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Ricardo CSC
# SPDX-License-Identifier: GPL-2.0-or-later

import importlib.machinery
import importlib.util
import base64
import csv
import io
import json
import os
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import pikepdf
from PIL import Image

from okular_pdf_edit_pkg.qa.csi_check import check_content_stream_invariants
from okular_pdf_edit_pkg.qa.bench import check_regression, run_inspect_benchmark, write_csv
from okular_pdf_edit_pkg.qa.fixture_matrix import generate_fixture_matrix, validate_fixture_matrix
from okular_pdf_edit_pkg.qa.fixture_runner import with_render_diff
from okular_pdf_edit_pkg.qa.pdf_assert import assert_page_count, assert_pdf_integrity, assert_text_searchable
from okular_pdf_edit_pkg.qa.render_diff import compare_pdfs
from okular_pdf_edit_pkg.telemetry import telemetry_log_path


HELPER_PATH = Path(__file__).with_name("okular-pdf-edit")


def load_helper():
    loader = importlib.machinery.SourceFileLoader("okular_pdf_edit_helper", str(HELPER_PATH))
    spec = importlib.util.spec_from_loader(loader.name, loader)
    module = importlib.util.module_from_spec(spec)
    loader.exec_module(module)
    return module


def make_pdf(path, page_sizes=((200, 300),)):
    pdf = pikepdf.Pdf.new()
    for page_size in page_sizes:
        pdf.add_blank_page(page_size=page_size)
    pdf.save(path)


def make_original_text_pdf(path, operator="Tj", base_font="/Helvetica"):
    pdf = pikepdf.Pdf.new()
    page = pdf.add_blank_page(page_size=(200, 300))
    page.Resources = pikepdf.Dictionary({
        "/Font": pikepdf.Dictionary({
            "/F1": pikepdf.Dictionary({
                "/Type": pikepdf.Name("/Font"),
                "/Subtype": pikepdf.Name("/Type1"),
                "/BaseFont": pikepdf.Name(base_font),
                "/Encoding": pikepdf.Name("/WinAnsiEncoding"),
            }),
        }),
    })
    if operator == "Tj":
        show_text = b"(Hello) Tj\n"
    elif operator == "TJ":
        show_text = b"[(Hel) -20 (lo)] TJ\n"
    elif operator == "'":
        show_text = b"(Hello) '\n"
    elif operator == '"':
        show_text = b"0 0 (Hello) \"\n"
    else:
        raise ValueError(operator)
    page.Contents = pdf.make_stream(b"BT\n/F1 12 Tf\n1 0 0 1 20 220 Tm\n" + show_text + b"ET\n")
    pdf.save(path)


def make_atomized_original_text_pdf(path):
    pdf = pikepdf.Pdf.new()
    page = pdf.add_blank_page(page_size=(200, 300))
    page.Resources = pikepdf.Dictionary({
        "/Font": pikepdf.Dictionary({
            "/F1": pikepdf.Dictionary({
                "/Type": pikepdf.Name("/Font"),
                "/Subtype": pikepdf.Name("/Type1"),
                "/BaseFont": pikepdf.Name("/Helvetica"),
                "/Encoding": pikepdf.Name("/WinAnsiEncoding"),
            }),
        }),
    })
    page.Contents = pdf.make_stream(b"BT\n/F1 12 Tf\n1 0 0 1 20 220 Tm\n(H) Tj\n(e) Tj\n(l) Tj\n(l) Tj\n(o) Tj\nET\n")
    pdf.save(path)


def make_multiline_original_text_pdf(path):
    pdf = pikepdf.Pdf.new()
    page = pdf.add_blank_page(page_size=(200, 300))
    page.Resources = pikepdf.Dictionary({
        "/Font": pikepdf.Dictionary({
            "/F1": pikepdf.Dictionary({
                "/Type": pikepdf.Name("/Font"),
                "/Subtype": pikepdf.Name("/Type1"),
                "/BaseFont": pikepdf.Name("/Helvetica"),
                "/Encoding": pikepdf.Name("/WinAnsiEncoding"),
            }),
        }),
    })
    page.Contents = pdf.make_stream(
        b"BT\n/F1 12 Tf\n1 0 0 1 20 220 Tm\n(Prima linea) Tj\n0 -16 Td\n(Seconda linea) Tj\nET\n"
    )
    pdf.save(path)


def make_mixed_style_original_text_pdf(path):
    pdf = pikepdf.Pdf.new()
    page = pdf.add_blank_page(page_size=(240, 320))
    page.Resources = pikepdf.Dictionary({
        "/Font": pikepdf.Dictionary({
            "/F1": pikepdf.Dictionary({
                "/Type": pikepdf.Name("/Font"),
                "/Subtype": pikepdf.Name("/Type1"),
                "/BaseFont": pikepdf.Name("/Times-Italic"),
                "/Encoding": pikepdf.Name("/WinAnsiEncoding"),
            }),
            "/F2": pikepdf.Dictionary({
                "/Type": pikepdf.Name("/Font"),
                "/Subtype": pikepdf.Name("/Type1"),
                "/BaseFont": pikepdf.Name("/Times-Roman"),
                "/Encoding": pikepdf.Name("/WinAnsiEncoding"),
            }),
        }),
    })
    page.Contents = pdf.make_stream(
        b"BT\n"
        b"/F1 8 Tf\n1 0 0 1 90 200 Tm\n(eschilo) Tj\n"
        b"/F2 24 Tf\n1 0 0 1 90 176 Tm\n(ESCHILO) Tj\n"
        b"ET\n"
    )
    pdf.save(path)


def make_complex_original_text_pdf(path):
    make_original_text_pdf(path, base_font="/CharterBT-Bold")


def make_original_text_array_pdf(path, trailing_stream=b"q\n0 0 1 RG\n1 w\n40 90 60 30 re\nS\nQ\n"):
    pdf = pikepdf.Pdf.new()
    page = pdf.add_blank_page(page_size=(200, 300))
    page.Resources = pikepdf.Dictionary({
        "/Font": pikepdf.Dictionary({
            "/F1": pikepdf.Dictionary({
                "/Type": pikepdf.Name("/Font"),
                "/Subtype": pikepdf.Name("/Type1"),
                "/BaseFont": pikepdf.Name("/Helvetica"),
                "/Encoding": pikepdf.Name("/WinAnsiEncoding"),
            }),
        }),
    })
    page.Contents = pikepdf.Array([
        pdf.make_stream(b"BT\n/F1 12 Tf\n1 0 0 1 20 220 Tm\n(Hello) Tj\nET\n"),
        pdf.make_stream(trailing_stream),
    ])
    pdf.save(path)


def make_original_rectangle_pdf(path):
    pdf = pikepdf.Pdf.new()
    page = pdf.add_blank_page(page_size=(200, 300))
    page.Contents = pdf.make_stream(
        b"q\n"
        b"0.266667 0.333333 0.4 RG\n"
        b"0.866667 0.933333 1 rg\n"
        b"2.5 w\n"
        b"40 156 70 54 re\n"
        b"B\n"
        b"Q\n"
    )
    pdf.save(path)


def make_original_rectangle_array_pdf(path):
    pdf = pikepdf.Pdf.new()
    page = pdf.add_blank_page(page_size=(200, 300))
    page.Contents = pikepdf.Array([
        pdf.make_stream(
            b"q\n"
            b"0.266667 0.333333 0.4 RG\n"
            b"0.866667 0.933333 1 rg\n"
            b"2.5 w\n"
            b"40 156 70 54 re\n"
            b"B\n"
            b"Q\n"
        ),
        pdf.make_stream(b"BT\n/F1 12 Tf\n1 0 0 1 20 40 Tm\n(Trailing) Tj\nET\n"),
    ])
    page.Resources = pikepdf.Dictionary({
        "/Font": pikepdf.Dictionary({
            "/F1": pikepdf.Dictionary({
                "/Type": pikepdf.Name("/Font"),
                "/Subtype": pikepdf.Name("/Type1"),
                "/BaseFont": pikepdf.Name("/Helvetica"),
                "/Encoding": pikepdf.Name("/WinAnsiEncoding"),
            }),
        }),
    })
    pdf.save(path)


def make_unsupported_curve_pdf(path):
    pdf = pikepdf.Pdf.new()
    page = pdf.add_blank_page(page_size=(200, 300))
    page.Contents = pdf.make_stream(b"q\n1 0 0 RG\n2 w\n20 50 m\n30 90 70 110 100 140 c\nS\nQ\n")
    pdf.save(path)


def page_contents_text(pdf, page_index=0):
    page = pdf.pages[page_index]
    contents = page.get("/Contents")
    if contents is None:
        return ""
    if isinstance(contents, pikepdf.Array):
        data = b"\n".join(bytes(stream.read_bytes()) for stream in contents)
    else:
        data = bytes(contents.read_bytes())
    return data.decode("latin-1", errors="replace")


def page_content_stream_texts(pdf, page_index=0):
    page = pdf.pages[page_index]
    contents = page.get("/Contents")
    if contents is None:
        return []
    streams = contents if isinstance(contents, pikepdf.Array) else [contents]
    return [bytes(stream.read_bytes()).decode("latin-1", errors="replace") for stream in streams]


def fontconfig_file(pattern):
    completed = subprocess.run(["fc-match", "-f", "%{file}", pattern], text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False)
    if completed.returncode != 0:
        return None
    path = Path(completed.stdout.strip())
    return path if path.is_file() else None


def shape_edit_operation(obj, **changes):
    operation = {
        "type": "editOriginalShape",
        "page": obj["page"],
        "shape": obj["shape"],
        "shapeEditKind": obj["shapeEditKind"],
        "sourceOperationIndex": obj["sourceOperationIndex"],
        "streamOperationIndex": obj["streamOperationIndex"],
        "pathOperationIndexes": obj["pathOperationIndexes"],
        "paintOperationIndex": obj["paintOperationIndex"],
        "paintOperator": obj["paintOperator"],
        "shapeCtm": obj["shapeCtm"],
        "oldPdfRect": obj["pdfRect"],
        "rect": obj["rect"],
        "lineWidth": obj.get("lineWidth", 1.0),
    }
    if "strokeColor" in obj:
        operation["strokeColor"] = obj["strokeColor"]
    if "fillColor" in obj:
        operation["fillColor"] = obj["fillColor"]
    operation.update(changes)
    return operation


class OkularPdfEditHelperTest(unittest.TestCase):
    def test_dependent_text_operators_do_not_allow_native_style_replacement(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "dependent.pdf"
            make_original_text_pdf(path)
            with pikepdf.open(path, allow_overwriting_input=True) as pdf:
                pdf.pages[0].Contents = pdf.make_stream(b"BT /F1 12 Tf 1 0 0 1 20 220 Tm (Hello) Tj 0 -40 Td (World) Tj ET")
                pdf.save(path)
            objects = helper.inspect_page(path, 1)["objects"]
            self.assertTrue(any(obj.get("type") == "text" for obj in objects))
            self.assertFalse(any(obj.get("replaceTextStyleNatively") for obj in objects))

    def test_original_text_style_replacement_embeds_chosen_font(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "styled.pdf"
            make_original_text_pdf(path)
            original = helper.inspect_page(path, 1)["objects"][0]
            self.assertTrue(original.get("replaceTextStyleNatively"))
            helper.apply_operations(path, {"operations": [
                dict(original, type="deleteOriginalObject", originalType="text", page=1, oldText=original["text"]),
                dict(type="text", page=1, rect=[.1,.1,.9,.45], text="Novo texto", font="DejaVu Sans", fontStyle="Bold", fontWeight=700, fontSize=24, embedFont=True, underline=True),
            ]})
            assert_pdf_integrity(path)
            assert_text_searchable(path, "Novo texto")
            extracted = subprocess.check_output(["pdftotext", str(path), "-"], text=True)
            self.assertNotIn("Hello", extracted)
            with pikepdf.open(path) as pdf:
                self.assertTrue(any("/DescendantFonts" in font and "/FontFile2" in font.DescendantFonts[0].FontDescriptor for font in pdf.pages[0].Resources.Font.values()))

    def test_long_text_is_clipped_to_its_box(self):
        from okular_pdf_edit_pkg.qa.render_diff import render_pdf_pages
        helper = load_helper()
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "long.pdf"
            make_pdf(path)
            helper.apply_operations(path, {"operations": [dict(type="text", page=1, rect=[.1,.1,.3,.3], text="MMMMMMMMMMMMMMMMMMMM", font="Helvetica", fontSize=24)]})
            rendered = render_pdf_pages(path, dpi=72)[0]
            outside = rendered.crop((62,0,200,300))
            self.assertEqual(outside.getextrema(), ((255,255),(255,255),(255,255)))


    @with_render_diff(tolerance=0.001)
    def test_render_diff_decorator_accepts_matching_helper_output(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-rdt-matching-") as workdir_name:
            workdir = Path(workdir_name)
            expected_pdf = workdir / "expected.pdf"
            actual_pdf = workdir / "actual.pdf"
            operation_set = {
                "version": 1,
                "operations": [
                    {
                        "type": "text",
                        "page": 1,
                        "rect": [0.12, 0.12, 0.82, 0.23],
                        "text": "RDT sentinel",
                        "fontSize": 16,
                        "color": "#102030",
                    },
                    {
                        "type": "shape",
                        "shape": "rectangle",
                        "page": 1,
                        "rect": [0.18, 0.42, 0.68, 0.62],
                        "strokeColor": "#0066aa",
                        "fillColor": "#eef7ff",
                        "lineWidth": 1.5,
                    },
                ],
            }
            for pdf_path in (expected_pdf, actual_pdf):
                make_pdf(pdf_path)
                helper.apply_operations(pdf_path, operation_set)

            self.assertRenderDiff(expected_pdf, actual_pdf)
            assert_pdf_integrity(actual_pdf)
            self.assertTrue(check_content_stream_invariants(actual_pdf)["ok"])
            self.assertEqual(assert_page_count(actual_pdf, 1), 1)
            assert_text_searchable(actual_pdf, "RDT sentinel")

    def test_render_diff_detects_visual_regression(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-rdt-drift-") as workdir_name:
            workdir = Path(workdir_name)
            baseline_pdf = workdir / "baseline.pdf"
            changed_pdf = workdir / "changed.pdf"
            make_pdf(baseline_pdf)
            make_pdf(changed_pdf)
            helper.apply_operations(changed_pdf, {
                "version": 1,
                "operations": [
                    {
                        "type": "text",
                        "page": 1,
                        "rect": [0.15, 0.15, 0.85, 0.30],
                        "text": "changed pixels",
                        "fontSize": 18,
                        "color": "#cc0000",
                    },
                ],
            })

            diff = compare_pdfs(baseline_pdf, changed_pdf, tolerance=0.001)
            self.assertFalse(diff["ok"])
            self.assertGreater(diff["maxDiffFraction"], 0.001)

    def test_text_and_shape_operations_are_written_to_page_stream(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-text-shape-") as workdir_name:
            workdir = Path(workdir_name)
            pdf_path = workdir / "target.pdf"
            make_pdf(pdf_path)

            helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [
                    {
                        "type": "text",
                        "page": 1,
                        "rect": [0.10, 0.10, 0.70, 0.25],
                        "text": "Texto editavel",
                        "fontSize": 18,
                        "color": "#102030",
                        "underline": True,
                        "strikeOut": True,
                    },
                    {
                        "type": "shape",
                        "shape": "rectangle",
                        "page": 1,
                        "rect": [0.20, 0.35, 0.80, 0.60],
                        "strokeColor": "#cc0000",
                        "fillColor": "#ffeeee",
                        "lineWidth": 2,
                    },
                ],
            })

            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                self.assertIn("Texto", content)
                self.assertIn("editavel", content)
                self.assertIn("0 -2.16 m", content)
                self.assertIn("0 5.4 m", content)
                self.assertIn(" re\n", content)
                self.assertIn("/FEditHelvetica", str(pdf.pages[0].Resources.Font))

    def test_appended_overlay_neutralizes_inherited_page_ctm(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-inherited-ctm-") as workdir_name:
            workdir = Path(workdir_name)
            pdf_path = workdir / "skia-style.pdf"
            make_pdf(pdf_path, ((200, 300),))
            with pikepdf.open(pdf_path, allow_overwriting_input=True) as pdf:
                # Google Docs/Skia PDFs can leave a page-level top-left CTM active at the end
                # of the first content stream. Appended streams inherit that CTM unless the
                # helper neutralizes it explicitly.
                pdf.pages[0].contents_add(b"1 0 0 -1 0 300 cm\n")
                pdf.save(pdf_path)

            helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [
                    {
                        "type": "text",
                        "page": 1,
                        "rect": [0.10, 0.10, 0.70, 0.25],
                        "text": "Inherited CTM text",
                        "fontSize": 18,
                        "color": "#102030",
                    },
                ],
            })

            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                self.assertIn("1 0 0 -1 0 300 cm", content)
                self.assertIn("1 0 0 1 20 255.06 Tm", content)
                self.assertIn("Inherited", content)
                self.assertIn("CTM text", content)

    def test_text_operation_uses_qt_ascent_ratio_when_provided(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-qt-ascent-") as workdir_name:
            workdir = Path(workdir_name)
            pdf_path = workdir / "target.pdf"
            make_pdf(pdf_path, ((200, 300),))

            helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [
                    {
                        "type": "text",
                        "page": 1,
                        "rect": [0.10, 0.10, 0.70, 0.25],
                        "text": "Qt metrics text",
                        "fontSize": 18,
                        "qtAscentRatio": 1.075,
                    },
                ],
            })

            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                self.assertIn("1 0 0 1 20 249.75 Tm", content)
                self.assertIn("Qt metrics", content)
                self.assertIn("text", content)

    def test_text_operation_wraps_long_lines_to_visual_rect_width(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-text-wrap-") as workdir_name:
            pdf_path = Path(workdir_name) / "target.pdf"
            make_pdf(pdf_path, ((200, 300),))

            helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [{
                    "type": "text",
                    "page": 1,
                    "rect": [0.10, 0.10, 0.45, 0.50],
                    "text": "testando mais uma vez",
                    "fontSize": 48,
                    "lineHeight": 58,
                }],
            })

            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                self.assertNotIn("testando mais uma vez", content)
                self.assertIn("testando", content)
                self.assertIn("0 -58 Td", content)
                self.assertEqual(content.count(" Tj"), 2)

    def test_image_whiteout_and_redaction_visual_operations_are_persisted(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-image-whiteout-") as workdir_name:
            workdir = Path(workdir_name)
            pdf_path = workdir / "imagem.pdf"
            image_path = workdir / "marca.png"
            make_pdf(pdf_path)
            Image.new("RGB", (4, 3), (40, 120, 200)).save(image_path)

            helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [
                    {"type": "whiteout", "page": 1, "rect": [0.05, 0.05, 0.25, 0.20]},
                    {"type": "redaction", "page": 1, "rect": [0.30, 0.05, 0.55, 0.20]},
                    {"type": "image", "page": 1, "rect": [0.10, 0.30, 0.40, 0.55], "path": str(image_path)},
                ],
            })

            with pikepdf.open(pdf_path) as pdf:
                page = pdf.pages[0]
                content = page_contents_text(pdf)
                self.assertIn("1 1 1 rg", content)
                self.assertIn("0 0 0 rg", content)
                xobjects = page.Resources.XObject
                self.assertTrue(any(obj.Subtype == pikepdf.Name("/Image") for obj in xobjects.values()))

    def test_operations_are_sorted_by_page_and_z_order(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-zorder-") as workdir_name:
            workdir = Path(workdir_name)
            pdf_path = workdir / "multi.pdf"
            make_pdf(pdf_path, ((200, 300), (220, 320)))

            helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [
                    {"type": "text", "page": 2, "rect": [0.1, 0.1, 0.5, 0.2], "text": "PAGE2", "zOrder": 0},
                    {"type": "text", "page": 1, "rect": [0.1, 0.2, 0.5, 0.3], "text": "SECOND", "zOrder": 2},
                    {"type": "text", "page": 1, "rect": [0.1, 0.1, 0.5, 0.2], "text": "FIRST", "zOrder": 1},
                ],
            })

            with pikepdf.open(pdf_path) as pdf:
                first_page = page_contents_text(pdf, 0)
                second_page = page_contents_text(pdf, 1)
                self.assertLess(first_page.index("FIRST"), first_page.index("SECOND"))
                self.assertIn("PAGE2", second_page)

    def test_text_font_selection_maps_to_pdf_standard_font_resources(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-fonts-") as workdir_name:
            pdf_path = Path(workdir_name) / "fontes.pdf"
            make_pdf(pdf_path)

            helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [
                    {"type": "text", "page": 1, "rect": [0.10, 0.10, 0.70, 0.20], "text": "Serif", "font": "Liberation Serif", "fontSize": 16},
                    {"type": "text", "page": 1, "rect": [0.10, 0.25, 0.70, 0.35], "text": "Mono", "font": "DejaVu Sans Mono Bold", "fontSize": 13},
                    {"type": "text", "page": 1, "rect": [0.10, 0.40, 0.70, 0.50], "text": "Sans", "font": "Helvetica Bold Oblique", "fontSize": 11},
                ],
            })

            with pikepdf.open(pdf_path) as pdf:
                fonts = pdf.pages[0].Resources.Font
                self.assertIn("/FEditTimesRoman", str(fonts))
                self.assertIn("/FEditCourierBold", str(fonts))
                self.assertIn("/FEditHelveticaBoldOblique", str(fonts))
                content = page_contents_text(pdf)
                self.assertIn("/FEditTimesRoman 16 Tf", content)
                self.assertIn("/FEditCourierBold 13 Tf", content)
                self.assertIn("/FEditHelveticaBoldOblique 11 Tf", content)

    def test_text_can_embed_system_font_as_type0_resource(self):
        helper = load_helper()
        font_path = fontconfig_file("DejaVu Sans Mono:style=Bold")
        if not font_path:
            self.skipTest("fontconfig did not find DejaVu Sans Mono Bold")
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-embedded-font-") as workdir_name:
            pdf_path = Path(workdir_name) / "embedded.pdf"
            make_pdf(pdf_path)

            helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [
                    {
                        "type": "text",
                        "page": 1,
                        "rect": [0.10, 0.10, 0.90, 0.24],
                        "text": "Fonte do sistema çã",
                        "font": "DejaVu Sans Mono",
                        "fontStyle": "Bold",
                        "fontWeight": 75,
                        "embedFont": True,
                        "fontSize": 15,
                    },
                ],
            })

            with pikepdf.open(pdf_path) as pdf:
                fonts = pdf.pages[0].Resources.Font
                embedded_fonts = [font for font in fonts.values() if font.Subtype == pikepdf.Name("/Type0")]
                self.assertTrue(embedded_fonts)
                descriptor = embedded_fonts[0].DescendantFonts[0].FontDescriptor
                self.assertIn("/FontFile", str(descriptor))
                self.assertIn("/ToUnicode", str(embedded_fonts[0]))
                content = page_contents_text(pdf)
                self.assertIn("/FEdit", content)
                self.assertIn("15 Tf", content)
                self.assertNotIn("Fonte do sistema", content)

    def test_apply_operations_can_rebuild_target_from_original_base_pdf(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-base-rebuild-") as workdir_name:
            workdir = Path(workdir_name)
            base_pdf = workdir / "base.pdf"
            target_pdf = workdir / "target.pdf"
            make_pdf(base_pdf)
            target_pdf.write_bytes(base_pdf.read_bytes())

            helper.apply_operations(target_pdf, {
                "version": 1,
                "basePdf": str(base_pdf),
                "operations": [
                    {"type": "text", "page": 1, "rect": [0.10, 0.10, 0.70, 0.20], "text": "Primeiro texto"},
                ],
            })
            helper.apply_operations(target_pdf, {
                "version": 1,
                "basePdf": str(base_pdf),
                "operations": [
                    {"type": "text", "page": 1, "rect": [0.10, 0.10, 0.70, 0.20], "text": "Texto editado"},
                ],
            })

            with pikepdf.open(target_pdf) as pdf:
                content = page_contents_text(pdf)
                self.assertIn("Texto editado", content)
                self.assertNotIn("Primeiro texto", content)

    def test_ellipse_and_line_shapes_are_written_as_vector_paths(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-vector-shapes-") as workdir_name:
            pdf_path = Path(workdir_name) / "formas.pdf"
            make_pdf(pdf_path)

            helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [
                    {"type": "shape", "shape": "ellipse", "page": 1, "rect": [0.10, 0.10, 0.50, 0.30], "strokeColor": "#004488", "fillColor": "#ddeeff"},
                    {"type": "shape", "shape": "line", "page": 1, "rect": [0.15, 0.45, 0.75, 0.55], "strokeColor": "#880000", "lineWidth": 3},
                ],
            })

            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                self.assertIn(" c\n", content)
                self.assertIn(" l\n", content)
                self.assertIn("3 w", content)

    def test_inspect_page_recognizes_basic_content_objects(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-inspect-objects-") as workdir_name:
            workdir = Path(workdir_name)
            pdf_path = workdir / "objetos.pdf"
            image_path = workdir / "imagem.png"
            make_pdf(pdf_path)
            Image.new("RGB", (5, 4), (20, 80, 140)).save(image_path)

            helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [
                    {"type": "text", "page": 1, "rect": [0.10, 0.10, 0.70, 0.20], "text": "Texto original", "fontSize": 14},
                    {"type": "shape", "shape": "rectangle", "page": 1, "rect": [0.20, 0.30, 0.55, 0.48], "strokeColor": "#112233", "fillColor": "#ddeeff", "lineWidth": 2},
                    {"type": "line", "page": 1, "rect": [0.12, 0.62, 0.82, 0.68], "strokeColor": "#aa0000", "lineWidth": 3},
                    {"type": "image", "page": 1, "rect": [0.40, 0.70, 0.70, 0.88], "path": str(image_path)},
                ],
            })

            result = helper.inspect_page(pdf_path, 1)

            self.assertTrue(result["ok"])
            self.assertEqual(result["version"], 1)
            self.assertEqual(result["page"], 1)
            self.assertEqual(result["pageSize"], [200.0, 300.0])
            self.assertEqual(result["rotation"], 0)
            self.assertEqual(len(result["objects"]), 4)
            for index, obj in enumerate(result["objects"], start=1):
                self.assertEqual(obj["id"], index)
                self.assertEqual(obj["zOrder"], index - 1)
                self.assertEqual(obj["source"], "original")
                self.assertEqual(obj["page"], 1)
                self.assertIn("sourceOperationIndex", obj)
                self.assertIn("pdfRect", obj)
                left, top, right, bottom = obj["rect"]
                self.assertGreaterEqual(left, 0.0)
                self.assertGreaterEqual(top, 0.0)
                self.assertLessEqual(right, 1.0)
                self.assertLessEqual(bottom, 1.0)
                self.assertLess(left, right)
                self.assertLess(top, bottom)

            text_obj, rect_obj, line_obj, image_obj = result["objects"]
            self.assertEqual(text_obj["type"], "text")
            self.assertEqual(text_obj["text"], "Texto original")
            self.assertEqual(text_obj["font"], "Helvetica")
            self.assertEqual(text_obj["fontResource"], "/FEditHelvetica")
            self.assertEqual(text_obj["fontSize"], 14.0)
            self.assertIn("textMatrix", text_obj)
            self.assertIn("textCtm", text_obj)

            self.assertEqual(rect_obj["type"], "shape")
            self.assertEqual(rect_obj["shape"], "rectangle")
            self.assertEqual(rect_obj["strokeColor"], "#112233")
            self.assertEqual(rect_obj["fillColor"], "#ddeeff")
            self.assertEqual(rect_obj["lineWidth"], 2.0)

            self.assertEqual(line_obj["type"], "shape")
            self.assertEqual(line_obj["shape"], "line")
            self.assertEqual(line_obj["strokeColor"], "#aa0000")
            self.assertEqual(line_obj["lineWidth"], 3.0)

            self.assertEqual(image_obj["type"], "image")
            self.assertEqual(image_obj["imageName"], "/ImEdit1")
            self.assertEqual(image_obj["imageWidth"], 5)
            self.assertEqual(image_obj["imageHeight"], 4)

    def test_inspect_page_groups_atomized_text_showing_operations(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-inspect-atomized-text-") as workdir_name:
            pdf_path = Path(workdir_name) / "atomizado.pdf"
            make_atomized_original_text_pdf(pdf_path)

            result = helper.inspect_page(pdf_path, 1)

            self.assertTrue(result["ok"])
            self.assertEqual(len(result["objects"]), 1)
            text_obj = result["objects"][0]
            self.assertEqual(text_obj["type"], "text")
            self.assertEqual(text_obj["text"], "Hello")
            self.assertTrue(text_obj["groupedText"])
            self.assertFalse(text_obj["editableText"])
            self.assertEqual(text_obj["sourceOperationIndexes"], [3, 4, 5, 6, 7])
            self.assertIn("multiple PDF text-showing operations", text_obj["editWarning"])

    def test_inspect_page_groups_multiline_text_as_foxit_style_block(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-inspect-multiline-text-") as workdir_name:
            pdf_path = Path(workdir_name) / "multilinea.pdf"
            make_multiline_original_text_pdf(pdf_path)

            result = helper.inspect_page(pdf_path, 1)

            self.assertTrue(result["ok"])
            self.assertEqual(len(result["objects"]), 1)
            text_obj = result["objects"][0]
            self.assertEqual(text_obj["type"], "text")
            self.assertEqual(text_obj["text"], "Prima linea\nSeconda linea")
            self.assertTrue(text_obj["groupedText"])
            self.assertFalse(text_obj["editableText"])
            self.assertEqual(text_obj["textOperator"], "groupedBlock")
            self.assertEqual(text_obj["sourceOperationIndexes"], [3, 5])
            self.assertIn("persistent overlay", text_obj["editWarning"])

    def test_inspect_page_keeps_mixed_style_title_as_separate_text_boxes(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-inspect-mixed-style-title-") as workdir_name:
            pdf_path = Path(workdir_name) / "mixed-title.pdf"
            make_mixed_style_original_text_pdf(pdf_path)

            result = helper.inspect_page(pdf_path, 1)

            self.assertTrue(result["ok"])
            text_objects = [obj for obj in result["objects"] if obj.get("type") == "text"]
            self.assertEqual([obj["text"] for obj in text_objects], ["eschilo", "ESCHILO"])
            self.assertNotEqual(text_objects[0]["font"], text_objects[1]["font"])
            self.assertLess(text_objects[0]["fontSize"], text_objects[1]["fontSize"])

    @unittest.skipUnless(shutil.which("pdftoppm"), "pdftoppm is required for object preview thumbnails")
    def test_inspect_page_includes_preview_thumbnail_for_imported_objects(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-inspect-preview-") as workdir_name:
            pdf_path = Path(workdir_name) / "preview.pdf"
            make_original_text_pdf(pdf_path)

            result = helper.inspect_page(pdf_path, 1)

            text_obj = result["objects"][0]
            preview = text_obj.get("previewImage", {})
            self.assertEqual(preview.get("format"), "png")
            raw = base64.b64decode(preview.get("data", ""))
            self.assertGreater(len(raw), 16)
            with Image.open(io.BytesIO(raw)) as image:
                self.assertGreater(image.width, 0)
                self.assertGreater(image.height, 0)

    def test_inspect_page_empty_page_returns_no_objects(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-inspect-empty-") as workdir_name:
            pdf_path = Path(workdir_name) / "vazio.pdf"
            make_pdf(pdf_path)

            result = helper.inspect_page(pdf_path, 1)

            self.assertTrue(result["ok"])
            self.assertEqual(result["objects"], [])
            self.assertEqual(result["warnings"], [])

    def test_original_base14_text_is_marked_editable_and_rewritten(self):
        helper = load_helper()
        operators = ("Tj", "TJ", "'", '"')
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-original-text-") as workdir_name:
            workdir = Path(workdir_name)
            for operator in operators:
                with self.subTest(operator=operator):
                    pdf_path = workdir / f"{operator.replace(chr(34), 'quote').replace(chr(39), 'apos')}.pdf"
                    make_original_text_pdf(pdf_path, operator=operator)

                    result = helper.inspect_page(pdf_path, 1)
                    text_obj = result["objects"][0]
                    self.assertTrue(text_obj["editableText"])
                    self.assertEqual(text_obj["text"], "Hello")
                    self.assertEqual(text_obj["fontResource"], "/F1")
                    self.assertEqual(text_obj["fontBaseName"], "Helvetica")
                    self.assertEqual(text_obj["textOperator"], operator)
                    self.assertEqual(text_obj["streamOperationIndex"], text_obj["sourceOperationIndex"])

                    operation = {
                        "type": "editOriginalText",
                        "page": 1,
                        "sourceOperationIndex": text_obj["sourceOperationIndex"],
                        "streamOperationIndex": text_obj["streamOperationIndex"],
                        "textOperator": text_obj["textOperator"],
                        "oldText": text_obj["text"],
                        "text": "Novo texto",
                        "fontResource": text_obj["fontResource"],
                        "fontBaseName": text_obj["fontBaseName"],
                    }
                    applied = helper.apply_operations(pdf_path, {"version": 1, "operations": [operation]})
                    self.assertTrue(applied["ok"])
                    self.assertEqual(applied["textEdits"], 1)

                    with pikepdf.open(pdf_path) as pdf:
                        content = page_contents_text(pdf)
                        self.assertIn("Novo texto", content)
                        self.assertNotIn("Hello", content)
                    self.assertEqual(helper.inspect_page(pdf_path, 1)["objects"][0]["text"], "Novo texto")

    def test_original_text_can_be_moved_without_changing_its_text(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-move-original-text-") as workdir_name:
            pdf_path = Path(workdir_name) / "texto.pdf"
            make_original_text_pdf(pdf_path)
            text_obj = helper.inspect_page(pdf_path, 1)["objects"][0]
            moved_rect = list(text_obj["rect"])
            moved_rect[0] += 0.10
            moved_rect[2] += 0.10

            applied = helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [{
                    "type": "editOriginalText",
                    "page": 1,
                    "sourceOperationIndex": text_obj["sourceOperationIndex"],
                    "streamOperationIndex": text_obj["streamOperationIndex"],
                    "textOperator": text_obj["textOperator"],
                    "oldText": text_obj["text"],
                    "text": text_obj["text"],
                    "fontResource": text_obj["fontResource"],
                    "fontBaseName": text_obj["fontBaseName"],
                    "oldPdfRect": text_obj["pdfRect"],
                    "rect": moved_rect,
                    "move": True,
                }],
            })
            self.assertTrue(applied["ok"])
            self.assertEqual(applied["textEdits"], 1)

            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                self.assertRegex(content, r"1 0 0 1 40 (?:220|219\.9999) Tm")
                self.assertIn("Hello", content)

    def test_delete_original_text_removes_the_show_operator(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-delete-original-text-") as workdir_name:
            pdf_path = Path(workdir_name) / "texto.pdf"
            make_original_text_pdf(pdf_path)
            text_obj = helper.inspect_page(pdf_path, 1)["objects"][0]

            applied = helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [{
                    "type": "deleteOriginalObject",
                    "originalType": "text",
                    "page": 1,
                    "sourceOperationIndex": text_obj["sourceOperationIndex"],
                    "streamOperationIndex": text_obj["streamOperationIndex"],
                    "textOperator": text_obj["textOperator"],
                    "oldText": text_obj["text"],
                    "fontResource": text_obj["fontResource"],
                    "fontBaseName": text_obj["fontBaseName"],
                }],
            })
            self.assertTrue(applied["ok"])
            self.assertEqual(applied["textEdits"], 1)

            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                self.assertNotIn("Hello", content)

    def test_delete_original_shape_removes_the_painted_path_range(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-delete-original-shape-") as workdir_name:
            pdf_path = Path(workdir_name) / "shape.pdf"
            make_original_rectangle_pdf(pdf_path)
            shape_obj = helper.inspect_page(pdf_path, 1)["objects"][0]

            applied = helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [{
                    "type": "deleteOriginalObject",
                    "originalType": "shape",
                    "page": 1,
                    "sourceOperationIndex": shape_obj["sourceOperationIndex"],
                    "streamOperationIndex": shape_obj["streamOperationIndex"],
                    "pathOperationIndexes": shape_obj["pathOperationIndexes"],
                    "paintOperationIndex": shape_obj["paintOperationIndex"],
                    "paintOperator": shape_obj["paintOperator"],
                }],
            })
            self.assertTrue(applied["ok"])
            self.assertEqual(applied["shapeEdits"], 1)

            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                self.assertNotIn("40 156 70 54 re", content)
                self.assertNotIn("\nB\n", content)

    def test_replace_original_image_deletes_source_and_inserts_new_image(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-replace-original-image-") as workdir_name:
            workdir = Path(workdir_name)
            pdf_path = workdir / "imagem.pdf"
            original_image_path = workdir / "original.png"
            replacement_image_path = workdir / "substituta.png"
            make_pdf(pdf_path)
            Image.new("RGB", (5, 4), (20, 80, 140)).save(original_image_path)
            Image.new("RGB", (9, 7), (220, 40, 80)).save(replacement_image_path)
            helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [{"type": "image", "page": 1, "rect": [0.40, 0.70, 0.70, 0.88], "path": str(original_image_path)}],
            })
            image_obj = helper.inspect_page(pdf_path, 1)["objects"][0]

            applied = helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [
                    {
                        "type": "deleteOriginalObject",
                        "originalType": "image",
                        "page": 1,
                        "sourceOperationIndex": image_obj["sourceOperationIndex"],
                        "streamOperationIndex": image_obj.get("streamOperationIndex", image_obj["sourceOperationIndex"]),
                        "imageName": image_obj["imageName"],
                    },
                    {"type": "image", "page": 1, "rect": image_obj["rect"], "path": str(replacement_image_path)},
                ],
            })
            self.assertTrue(applied["ok"])
            self.assertEqual(applied["shapeEdits"], 1)
            self.assertEqual(applied["overlays"], 1)

            objects = helper.inspect_page(pdf_path, 1)["objects"]
            self.assertEqual(len(objects), 1)
            self.assertEqual(objects[0]["type"], "image")
            self.assertEqual(objects[0]["imageWidth"], 9)
            self.assertEqual(objects[0]["imageHeight"], 7)

    def test_delete_original_image_removes_the_do_operator(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-delete-original-image-") as workdir_name:
            workdir = Path(workdir_name)
            pdf_path = workdir / "imagem.pdf"
            image_path = workdir / "imagem.png"
            make_pdf(pdf_path)
            Image.new("RGB", (5, 4), (20, 80, 140)).save(image_path)
            helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [{"type": "image", "page": 1, "rect": [0.40, 0.70, 0.70, 0.88], "path": str(image_path)}],
            })
            image_obj = helper.inspect_page(pdf_path, 1)["objects"][0]

            applied = helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [{
                    "type": "deleteOriginalObject",
                    "originalType": "image",
                    "page": 1,
                    "sourceOperationIndex": image_obj["sourceOperationIndex"],
                    "streamOperationIndex": image_obj["sourceOperationIndex"],
                    "imageName": image_obj["imageName"],
                }],
            })
            self.assertTrue(applied["ok"])
            self.assertEqual(applied["shapeEdits"], 1)

            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                self.assertNotIn(" Do", content)

    def test_visual_delete_original_complex_text_covers_without_rewriting_stream(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-visual-delete-text-") as workdir_name:
            pdf_path = Path(workdir_name) / "complex-text.pdf"
            make_complex_original_text_pdf(pdf_path)
            text_obj = helper.inspect_page(pdf_path, 1)["objects"][0]
            self.assertFalse(text_obj["editableText"])

            applied = helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [{
                    "type": "visualOriginalObject",
                    "action": "delete",
                    "originalType": "text",
                    "page": 1,
                    "oldRect": text_obj["rect"],
                    "rect": text_obj["rect"],
                }],
            })
            self.assertTrue(applied["ok"])
            self.assertEqual(applied["textEdits"], 0)
            self.assertEqual(applied["shapeEdits"], 0)
            self.assertEqual(applied["visualFallbacks"], 1)

            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                self.assertIn("Hello", content)
                self.assertIn("1 1 1 rg", content)
                self.assertIn(" re\n", content)

    @unittest.skipUnless(shutil.which("pdftoppm"), "pdftoppm is required for visual crop fallback")
    def test_visual_move_original_complex_text_covers_source_and_inserts_crop_image(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-visual-move-text-") as workdir_name:
            pdf_path = Path(workdir_name) / "complex-text.pdf"
            make_complex_original_text_pdf(pdf_path)
            text_obj = helper.inspect_page(pdf_path, 1)["objects"][0]
            moved_rect = list(text_obj["rect"])
            moved_rect[0] += 0.20
            moved_rect[2] += 0.20

            applied = helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [{
                    "type": "visualOriginalObject",
                    "action": "move",
                    "originalType": "text",
                    "page": 1,
                    "oldRect": text_obj["rect"],
                    "rect": moved_rect,
                }],
            })
            self.assertTrue(applied["ok"])
            self.assertEqual(applied["visualFallbacks"], 1)

            with pikepdf.open(pdf_path) as pdf:
                page = pdf.pages[0]
                content = page_contents_text(pdf)
                self.assertIn("Hello", content)
                self.assertIn("1 1 1 rg", content)
                self.assertIn(" Do", content)
                self.assertTrue(any(obj.Subtype == pikepdf.Name("/Image") for obj in page.Resources.XObject.values()))

    def test_original_text_edit_replaces_only_source_content_stream(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-original-stream-array-") as workdir_name:
            pdf_path = Path(workdir_name) / "stream-array.pdf"
            make_original_text_array_pdf(pdf_path)
            with pikepdf.open(pdf_path) as pdf:
                before_streams = page_content_stream_texts(pdf)
                self.assertEqual(len(before_streams), 2)

            text_obj = helper.inspect_page(pdf_path, 1)["objects"][0]
            applied = helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [{
                    "type": "editOriginalText",
                    "page": 1,
                    "sourceOperationIndex": text_obj["sourceOperationIndex"],
                    "streamOperationIndex": text_obj["streamOperationIndex"],
                    "textOperator": text_obj["textOperator"],
                    "oldText": text_obj["text"],
                    "text": "Texto salvo",
                    "fontResource": text_obj["fontResource"],
                    "fontBaseName": text_obj["fontBaseName"],
                }],
            })

            self.assertTrue(applied["ok"])
            self.assertEqual(applied["textEdits"], 1)
            with pikepdf.open(pdf_path) as pdf:
                contents = pdf.pages[0].get("/Contents")
                self.assertIsInstance(contents, pikepdf.Array)
                streams = page_content_stream_texts(pdf)
                self.assertEqual(len(streams), 2)
                self.assertIn("Texto salvo", streams[0])
                self.assertNotIn("Hello", streams[0])
                self.assertEqual(streams[1], before_streams[1])
                self.assertEqual(len(list(pikepdf.parse_content_stream(pdf.pages[0]))), 11)

            self.assertEqual(helper.inspect_page(pdf_path, 1)["objects"][0]["text"], "Texto salvo")

    def test_original_edit_then_overlay_inserts_ctm_neutralized_stream(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-original-overlay-ctm-") as workdir_name:
            pdf_path = Path(workdir_name) / "original-plus-overlay.pdf"
            make_original_text_array_pdf(pdf_path, trailing_stream=b"1 0 0 -1 0 300 cm\n")
            text_obj = helper.inspect_page(pdf_path, 1)["objects"][0]

            applied = helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [
                    {
                        "type": "editOriginalText",
                        "page": 1,
                        "sourceOperationIndex": text_obj["sourceOperationIndex"],
                        "streamOperationIndex": text_obj["streamOperationIndex"],
                        "textOperator": text_obj["textOperator"],
                        "oldText": text_obj["text"],
                        "text": "Texto persistido",
                        "fontResource": text_obj["fontResource"],
                        "fontBaseName": text_obj["fontBaseName"],
                    },
                    {
                        "type": "text",
                        "page": 1,
                        "rect": [0.10, 0.10, 0.70, 0.25],
                        "text": "Overlay com CTM",
                        "fontSize": 18,
                        "color": "#102030",
                    },
                ],
            })

            self.assertTrue(applied["ok"])
            self.assertEqual(applied["textEdits"], 1)
            self.assertEqual(applied["overlays"], 1)
            with pikepdf.open(pdf_path) as pdf:
                streams = page_content_stream_texts(pdf)
                self.assertEqual(len(streams), 3)
                self.assertIn("Texto persistido", streams[0])
                self.assertIn("1 0 0 -1 0 300 cm", streams[1])
                self.assertIn("Overlay com", streams[2])
                self.assertIn("CTM", streams[2])
                self.assertRegex(streams[2], r"1 0 0 -1 -?0 300 cm")
                self.assertIn("1 0 0 1 20 255.06 Tm", streams[2])
                self.assertIn("Overlay com", page_contents_text(pdf))
                self.assertIn("CTM", page_contents_text(pdf))

            inspected = helper.inspect_page(pdf_path, 1)["objects"]
            inspected_texts = [obj.get("text") for obj in inspected]
            self.assertTrue(any("Texto persistido" in (text or "") for text in inspected_texts))
            self.assertTrue(any("Overlay com\nCTM" in (text or "") for text in inspected_texts))

    def test_original_text_edit_rejects_unsupported_font_without_mutating(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-original-font-") as workdir_name:
            pdf_path = Path(workdir_name) / "custom-font.pdf"
            make_original_text_pdf(pdf_path, base_font="/CustomFont")
            before = pdf_path.read_bytes()

            text_obj = helper.inspect_page(pdf_path, 1)["objects"][0]
            self.assertFalse(text_obj["editableText"])
            self.assertIn("Base14", text_obj["editWarning"])

            with self.assertRaises(ValueError):
                helper.apply_operations(pdf_path, {
                    "version": 1,
                    "operations": [{
                        "type": "editOriginalText",
                        "page": 1,
                        "sourceOperationIndex": text_obj["sourceOperationIndex"],
                        "textOperator": text_obj["textOperator"],
                        "oldText": text_obj["text"],
                        "text": "Nao aplica",
                        "fontResource": text_obj["fontResource"],
                    }],
                })

            self.assertEqual(pdf_path.read_bytes(), before)

    def test_original_text_edit_rejects_uncodable_text_and_stale_operation(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-original-stale-") as workdir_name:
            pdf_path = Path(workdir_name) / "stale.pdf"
            make_original_text_pdf(pdf_path)
            before = pdf_path.read_bytes()
            text_obj = helper.inspect_page(pdf_path, 1)["objects"][0]

            base_operation = {
                "type": "editOriginalText",
                "page": 1,
                "sourceOperationIndex": text_obj["sourceOperationIndex"],
                "textOperator": text_obj["textOperator"],
                "oldText": text_obj["text"],
                "fontResource": text_obj["fontResource"],
                "fontBaseName": text_obj["fontBaseName"],
            }

            uncodable = dict(base_operation)
            uncodable["text"] = "emoji 😀"
            with self.assertRaises(ValueError):
                helper.apply_operations(pdf_path, {"version": 1, "operations": [uncodable]})
            self.assertEqual(pdf_path.read_bytes(), before)

            stale_index = dict(base_operation)
            stale_index["sourceOperationIndex"] = 0
            stale_index["text"] = "Novo"
            with self.assertRaises(ValueError):
                helper.apply_operations(pdf_path, {"version": 1, "operations": [stale_index]})
            self.assertEqual(pdf_path.read_bytes(), before)

            stale_text = dict(base_operation)
            stale_text["oldText"] = "Outro texto"
            stale_text["text"] = "Novo"
            with self.assertRaises(ValueError):
                helper.apply_operations(pdf_path, {"version": 1, "operations": [stale_text]})
            self.assertEqual(pdf_path.read_bytes(), before)

    def test_original_rectangle_shape_is_marked_editable_and_rewritten(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-original-rect-") as workdir_name:
            pdf_path = Path(workdir_name) / "rect.pdf"
            make_original_rectangle_pdf(pdf_path)

            rect_obj = helper.inspect_page(pdf_path, 1)["objects"][0]
            self.assertEqual(rect_obj["shape"], "rectangle")
            self.assertTrue(rect_obj["editableShape"])
            self.assertEqual(rect_obj["shapeEditKind"], "rectangleRe")
            self.assertEqual(rect_obj["pathOperationIndexes"], [rect_obj["sourceOperationIndex"]])
            self.assertEqual(rect_obj["paintOperator"], "B")

            applied = helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [shape_edit_operation(
                    rect_obj,
                    rect=[0.25, 0.32, 0.65, 0.54],
                    strokeColor="#001122",
                    fillColor="#ddeeff",
                    lineWidth=4.0,
                )],
            })

            self.assertTrue(applied["ok"])
            self.assertEqual(applied["shapeEdits"], 1)
            edited_obj = helper.inspect_page(pdf_path, 1)["objects"][0]
            self.assertEqual(edited_obj["shape"], "rectangle")
            self.assertEqual(edited_obj["strokeColor"], "#001122")
            self.assertEqual(edited_obj["fillColor"], "#ddeeff")
            self.assertEqual(edited_obj["lineWidth"], 4.0)
            for actual, expected in zip(edited_obj["rect"], [0.25, 0.32, 0.65, 0.54]):
                self.assertAlmostEqual(actual, expected, places=4)
            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                self.assertIn("4 w", content)
                self.assertIn("50 138 80 66 re", content)

    def test_original_shape_edit_replaces_only_source_content_stream(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-original-shape-stream-array-") as workdir_name:
            pdf_path = Path(workdir_name) / "shape-array.pdf"
            make_original_rectangle_array_pdf(pdf_path)
            with pikepdf.open(pdf_path) as pdf:
                before_streams = page_content_stream_texts(pdf)
                self.assertEqual(len(before_streams), 2)

            rect_obj = next(obj for obj in helper.inspect_page(pdf_path, 1)["objects"] if obj.get("shape") == "rectangle")
            applied = helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [shape_edit_operation(
                    rect_obj,
                    rect=[0.25, 0.32, 0.65, 0.54],
                    strokeColor="#001122",
                    fillColor="#ddeeff",
                    lineWidth=4.0,
                )],
            })

            self.assertTrue(applied["ok"])
            self.assertEqual(applied["shapeEdits"], 1)
            with pikepdf.open(pdf_path) as pdf:
                contents = pdf.pages[0].get("/Contents")
                self.assertIsInstance(contents, pikepdf.Array)
                streams = page_content_stream_texts(pdf)
                self.assertEqual(len(streams), 2)
                self.assertIn("50 138 80 66 re", streams[0])
                self.assertIn("4 w", streams[0])
                self.assertEqual(streams[1], before_streams[1])
                self.assertIn("Trailing", page_contents_text(pdf))

            edited_obj = next(obj for obj in helper.inspect_page(pdf_path, 1)["objects"] if obj.get("shape") == "rectangle")
            self.assertEqual(edited_obj["strokeColor"], "#001122")
            self.assertEqual(edited_obj["fillColor"], "#ddeeff")

    def test_original_helper_ellipse_shape_is_marked_editable_and_rewritten(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-original-ellipse-") as workdir_name:
            pdf_path = Path(workdir_name) / "ellipse.pdf"
            make_pdf(pdf_path)
            helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [
                    {"type": "shape", "shape": "ellipse", "page": 1, "rect": [0.10, 0.20, 0.45, 0.42], "strokeColor": "#004488", "fillColor": "#ddeeff", "lineWidth": 1.5}
                ],
            })

            ellipse_obj = helper.inspect_page(pdf_path, 1)["objects"][0]
            self.assertEqual(ellipse_obj["shape"], "ellipse")
            self.assertTrue(ellipse_obj["editableShape"])
            self.assertEqual(ellipse_obj["shapeEditKind"], "ellipseBezier")
            self.assertEqual(len(ellipse_obj["pathOperationIndexes"]), 5)

            applied = helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [shape_edit_operation(
                    ellipse_obj,
                    rect=[0.20, 0.25, 0.60, 0.50],
                    strokeColor="#221100",
                    fillColor="#ffeeaa",
                    lineWidth=3.0,
                )],
            })

            self.assertTrue(applied["ok"])
            self.assertEqual(applied["shapeEdits"], 1)
            edited_obj = helper.inspect_page(pdf_path, 1)["objects"][0]
            self.assertEqual(edited_obj["shape"], "ellipse")
            self.assertEqual(edited_obj["strokeColor"], "#221100")
            self.assertEqual(edited_obj["fillColor"], "#ffeeaa")
            self.assertEqual(edited_obj["lineWidth"], 3.0)
            for actual, expected in zip(edited_obj["rect"], [0.20, 0.25, 0.60, 0.50]):
                self.assertAlmostEqual(actual, expected, places=4)
            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                self.assertIn(" c\n", content)
                self.assertIn("3 w", content)

    def test_unsupported_bezier_shape_is_read_only_with_warning(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-unsupported-curve-") as workdir_name:
            pdf_path = Path(workdir_name) / "curve.pdf"
            make_unsupported_curve_pdf(pdf_path)

            result = helper.inspect_page(pdf_path, 1)

            self.assertTrue(result["warnings"])
            self.assertEqual(len(result["objects"]), 1)
            curve_obj = result["objects"][0]
            self.assertEqual(curve_obj["shape"], "path")
            self.assertFalse(curve_obj["editableShape"])
            self.assertIn("ellipse pattern", curve_obj["editWarning"])

    def test_original_shape_edit_rejects_stale_and_overlapping_ranges_without_mutating(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-shape-stale-") as workdir_name:
            pdf_path = Path(workdir_name) / "shape-stale.pdf"
            make_original_rectangle_pdf(pdf_path)
            before = pdf_path.read_bytes()
            rect_obj = helper.inspect_page(pdf_path, 1)["objects"][0]

            stale_operator = shape_edit_operation(rect_obj, rect=[0.25, 0.32, 0.65, 0.54], paintOperator="S")
            with self.assertRaises(ValueError):
                helper.apply_operations(pdf_path, {"version": 1, "operations": [stale_operator]})
            self.assertEqual(pdf_path.read_bytes(), before)

            stale_rect = shape_edit_operation(rect_obj, rect=[0.25, 0.32, 0.65, 0.54], oldPdfRect=[1, 2, 3, 4])
            with self.assertRaises(ValueError):
                helper.apply_operations(pdf_path, {"version": 1, "operations": [stale_rect]})
            self.assertEqual(pdf_path.read_bytes(), before)

            overlapping = {
                "version": 1,
                "operations": [
                    shape_edit_operation(rect_obj, rect=[0.25, 0.32, 0.65, 0.54]),
                    shape_edit_operation(rect_obj, rect=[0.30, 0.35, 0.70, 0.60]),
                ],
            }
            with self.assertRaises(ValueError):
                helper.apply_operations(pdf_path, overlapping)
            self.assertEqual(pdf_path.read_bytes(), before)

    def test_mixed_original_text_shape_and_overlay_keep_stream_indexes_stable(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-mixed-original-edits-") as workdir_name:
            pdf_path = Path(workdir_name) / "mixed.pdf"
            make_original_text_pdf(pdf_path)
            with pikepdf.open(pdf_path, allow_overwriting_input=True) as pdf:
                pdf.pages[0].contents_add(b"q\n0 0 1 RG\n1 w\n40 90 60 30 re\nS\nQ\n")
                pdf.save(pdf_path)

            inspected = helper.inspect_page(pdf_path, 1)["objects"]
            text_obj = next(obj for obj in inspected if obj["type"] == "text")
            rect_obj = next(obj for obj in inspected if obj.get("shape") == "rectangle")

            applied = helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [
                    {
                        "type": "editOriginalText",
                        "page": 1,
                        "sourceOperationIndex": text_obj["sourceOperationIndex"],
                        "streamOperationIndex": text_obj["streamOperationIndex"],
                        "textOperator": text_obj["textOperator"],
                        "oldText": text_obj["text"],
                        "text": "Texto misto",
                        "fontResource": text_obj["fontResource"],
                        "fontBaseName": text_obj["fontBaseName"],
                    },
                    shape_edit_operation(rect_obj, rect=[0.30, 0.55, 0.70, 0.72], strokeColor="#00aa00", lineWidth=2.0),
                    {"type": "text", "page": 1, "rect": [0.10, 0.80, 0.70, 0.90], "text": "Overlay novo", "fontSize": 12},
                ],
            })

            self.assertTrue(applied["ok"])
            self.assertEqual(applied["textEdits"], 1)
            self.assertEqual(applied["shapeEdits"], 1)
            self.assertEqual(applied["overlays"], 1)
            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                self.assertIn("Texto misto", content)
                self.assertIn("Overlay novo", content)
                self.assertIn("0 0.666667 0 RG", content)
            edited = helper.inspect_page(pdf_path, 1)["objects"]
            self.assertTrue(any(obj.get("text") == "Texto misto" for obj in edited))
            self.assertTrue(any(obj.get("shape") == "rectangle" and obj.get("strokeColor") == "#00aa00" for obj in edited))

    def test_inspect_page_cli_is_read_only_and_accepts_pretty_output(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-inspect-cli-") as workdir_name:
            pdf_path = Path(workdir_name) / "cli.pdf"
            make_pdf(pdf_path)
            helper.apply_operation(pdf_path, {"type": "text", "page": 1, "rect": [0.1, 0.1, 0.8, 0.2], "text": "CLI inspect"})
            before = pdf_path.read_bytes()

            completed = subprocess.run(
                [sys.executable, str(HELPER_PATH), "inspect-page", str(pdf_path), "--page", "1", "--pretty"],
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                check=False,
            )

            self.assertEqual(completed.returncode, 0, completed.stderr)
            self.assertTrue(completed.stdout.startswith("{\n"))
            self.assertEqual(pdf_path.read_bytes(), before)
            result = json.loads(completed.stdout)
            self.assertTrue(result["ok"])
            self.assertEqual(result["objects"][0]["text"], "CLI inspect")

    def test_inspect_page_cli_rejects_invalid_page_as_json_error(self):
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-inspect-invalid-") as workdir_name:
            pdf_path = Path(workdir_name) / "invalid.pdf"
            make_pdf(pdf_path)

            completed = subprocess.run(
                [sys.executable, str(HELPER_PATH), "inspect-page", str(pdf_path), "--page", "9"],
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                check=False,
            )

            self.assertNotEqual(completed.returncode, 0)
            self.assertEqual(completed.stdout, "")
            error = json.loads(completed.stderr)
            self.assertFalse(error["ok"])
            self.assertEqual(error["errorType"], "ValueError")

    def test_cli_accepts_paths_with_spaces_and_accents(self):
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-cli-") as workdir_name:
            workdir = Path(workdir_name) / "com espaco"
            workdir.mkdir()
            pdf_path = workdir / "acentuacao edição.pdf"
            operations_path = workdir / "operações.json"
            make_pdf(pdf_path)
            operations_path.write_text(json.dumps({
                "version": 1,
                "operations": [
                    {"type": "text", "page": 1, "rect": [0.1, 0.1, 0.8, 0.2], "text": "Caminho com acento"}
                ],
            }), encoding="utf-8")

            completed = subprocess.run(
                [sys.executable, str(HELPER_PATH), "apply", str(pdf_path), "--operations", str(operations_path)],
                text=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                check=False,
            )

            self.assertEqual(completed.returncode, 0, completed.stderr)
            self.assertTrue(json.loads(completed.stdout)["ok"])
            with pikepdf.open(pdf_path) as pdf:
                self.assertIn("Caminho com acento", page_contents_text(pdf))

    def test_apply_operation_api_accepts_single_json_operation(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-single-operation-") as workdir_name:
            workdir = Path(workdir_name)
            pdf_path = workdir / "target.pdf"
            make_pdf(pdf_path)

            result = helper.apply_operation(pdf_path, {
                "type": "text",
                "page": 1,
                "rect": [0.10, 0.10, 0.80, 0.20],
                "text": "Single operation API",
            })

            self.assertTrue(result["ok"])
            self.assertEqual(result["operations"], 1)
            with pikepdf.open(pdf_path) as pdf:
                self.assertIn("Single operation API", page_contents_text(pdf))

    def test_invalid_operation_does_not_partially_mutate_pdf(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-atomic-") as workdir_name:
            pdf_path = Path(workdir_name) / "atomic.pdf"
            make_pdf(pdf_path)
            before = pdf_path.read_bytes()

            with self.assertRaises(ValueError):
                helper.apply_operations(pdf_path, {
                    "version": 1,
                    "operations": [
                        {"type": "text", "page": 1, "rect": [0.1, 0.1, 0.8, 0.2], "text": "Nao deve entrar"},
                        {"type": "text", "page": 9, "rect": [0.1, 0.1, 0.8, 0.2], "text": "Pagina invalida"},
                    ],
                })

            self.assertEqual(pdf_path.read_bytes(), before)

    def test_read_only_target_is_rejected_before_mutation(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-readonly-") as workdir_name:
            pdf_path = Path(workdir_name) / "readonly.pdf"
            make_pdf(pdf_path)
            before = pdf_path.read_bytes()
            pdf_path.chmod(stat.S_IRUSR | stat.S_IRGRP | stat.S_IROTH)
            try:
                with self.assertRaises(PermissionError):
                    helper.apply_operations(pdf_path, {
                        "version": 1,
                        "operations": [
                            {"type": "text", "page": 1, "rect": [0.1, 0.1, 0.8, 0.2], "text": "Bloqueado"}
                        ],
                    })
                self.assertEqual(pdf_path.read_bytes(), before)
            finally:
                pdf_path.chmod(stat.S_IRUSR | stat.S_IWUSR)

    def test_encrypted_pdf_fails_without_mutating_file(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-encrypted-") as workdir_name:
            pdf_path = Path(workdir_name) / "encrypted.pdf"
            pdf = pikepdf.Pdf.new()
            pdf.add_blank_page(page_size=(200, 300))
            pdf.save(pdf_path, encryption=pikepdf.Encryption(owner="owner-pass", user="user-pass"))
            before = pdf_path.read_bytes()

            with self.assertRaises(pikepdf.PasswordError):
                helper.apply_operations(pdf_path, {
                    "version": 1,
                    "operations": [
                        {"type": "text", "page": 1, "rect": [0.1, 0.1, 0.8, 0.2], "text": "Protegido"}
                    ],
                })

            self.assertEqual(pdf_path.read_bytes(), before)
    def test_visual_coordinates_follow_page_rotation_and_cropbox(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-rotated-") as workdir_name:
            pdf_path = Path(workdir_name) / "rotated.pdf"
            pdf = pikepdf.Pdf.new()
            page = pdf.add_blank_page(page_size=(200, 300))
            page.Rotate = 90
            page.CropBox = pikepdf.Array([10, 20, 190, 280])
            pdf.save(pdf_path)

            helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [
                    {
                        "type": "shape",
                        "shape": "rectangle",
                        "page": 1,
                        "rect": [0.10, 0.20, 0.30, 0.60],
                        "strokeColor": "#cc0000",
                        "lineWidth": 2,
                    },
                    {
                        "type": "freehand",
                        "page": 1,
                        "points": [[0.10, 0.20], [0.30, 0.60]],
                        "strokeColor": "#0000cc",
                    },
                    {
                        "type": "text",
                        "page": 1,
                        "rect": [0.10, 0.20, 0.50, 0.35],
                        "text": "Rotated text",
                        "fontSize": 12,
                        "color": "#101010",
                    },
                ],
            })

            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                self.assertIn("46 46 72 52 re", content)
                self.assertIn("46 46 m", content)
                self.assertIn("118 98 l", content)
                self.assertIn("0 1 -1 0 55.96 46 Tm", content)
                self.assertIn("Rotated text", content)

    def test_visual_coordinates_include_okular_view_rotation(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-view-rotation-") as workdir_name:
            pdf_path = Path(workdir_name) / "view-rotated.pdf"
            make_pdf(pdf_path, ((200, 300),))

            helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [
                    {
                        "type": "shape",
                        "shape": "rectangle",
                        "page": 1,
                        "rect": [0.10, 0.20, 0.30, 0.60],
                        "viewRotation": 180,
                        "strokeColor": "#cc0000",
                        "lineWidth": 2,
                    },
                    {
                        "type": "text",
                        "page": 1,
                        "rect": [0.10, 0.20, 0.50, 0.35],
                        "viewRotation": 180,
                        "text": "View rotated text",
                        "fontSize": 12,
                        "color": "#101010",
                    },
                ],
            })

            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                self.assertIn("140 60 40 120 re", content)
                self.assertIn("-1 0 0 -1 180 69.96 Tm", content)
                self.assertIn("View rotated", content)
                self.assertIn("text", content)


class NativeMoveOnlyTest(unittest.TestCase):
    def test_native_move_only_inserts_tm_before_each_atomized_show_operator(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-native-move-grouped-") as workdir_name:
            pdf_path = Path(workdir_name) / "atomizado.pdf"
            make_atomized_original_text_pdf(pdf_path)
            inspection = helper.inspect_page(pdf_path, 1)
            text_obj = inspection["objects"][0]
            self.assertTrue(text_obj.get("groupedText"))
            stream_indexes = text_obj["streamOperationIndexes"]
            self.assertEqual(len(stream_indexes), 5)

            old_pdf_rect = list(text_obj["pdfRect"])
            new_rect = list(text_obj["rect"])
            new_rect[0] += 0.10
            new_rect[2] += 0.10

            operations = []
            for idx in stream_indexes:
                operations.append({
                    "type": "editOriginalText",
                    "page": 1,
                    "sourceOperationIndex": idx,
                    "streamOperationIndex": idx,
                    "nativeMoveOnly": True,
                    "rect": new_rect,
                    "oldPdfRect": old_pdf_rect,
                })

            applied = helper.apply_operations(pdf_path, {"version": 1, "operations": operations})
            self.assertTrue(applied["ok"])
            self.assertEqual(applied["textEdits"], 5)
            self.assertEqual(applied["visualFallbacks"], 0)

            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                # Original stream had 1 Tm; each of the 5 atomized letters
                # now also gets its own preceding Tm, totalling 6.
                self.assertEqual(content.count(" Tm"), 6)
                self.assertEqual(content.count(" Tj"), 5)
                # Original H, e, l, l, o glyphs preserved
                for glyph in ("(H)", "(e)", "(l)", "(l)", "(o)"):
                    self.assertIn(glyph, content)

    def test_native_move_only_works_for_non_base14_single_text(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-native-move-complex-") as workdir_name:
            pdf_path = Path(workdir_name) / "complex.pdf"
            make_complex_original_text_pdf(pdf_path)
            inspection = helper.inspect_page(pdf_path, 1)
            text_obj = inspection["objects"][0]
            # CharterBT-Bold is non-Base14; helper marks editableText=false
            self.assertFalse(text_obj.get("editableText"))
            stream_index = text_obj["streamOperationIndex"]

            old_pdf_rect = list(text_obj["pdfRect"])
            new_rect = list(text_obj["rect"])
            new_rect[0] += 0.05
            new_rect[2] += 0.05

            applied = helper.apply_operations(pdf_path, {
                "version": 1,
                "operations": [{
                    "type": "editOriginalText",
                    "page": 1,
                    "sourceOperationIndex": stream_index,
                    "streamOperationIndex": stream_index,
                    "nativeMoveOnly": True,
                    "rect": new_rect,
                    "oldPdfRect": old_pdf_rect,
                }],
            })
            self.assertTrue(applied["ok"])
            self.assertEqual(applied["textEdits"], 1)
            self.assertEqual(applied["visualFallbacks"], 0)

            with pikepdf.open(pdf_path) as pdf:
                content = page_contents_text(pdf)
                self.assertIn(" Tm", content)
                self.assertIn("(Hello)", content)


class PyMuPdfRefinementTest(unittest.TestCase):
    def test_pymupdf_refinement_is_a_noop_when_module_missing(self):
        helper = load_helper()
        # The package decision is to consult `optional_deps.pymupdf` from the
        # functions, which makes mocking explicit and patchable. Setting
        # `helper.pymupdf = None` would only mutate the entry-script namespace,
        # not the package one, so we patch the package module directly.
        from okular_pdf_edit_pkg import optional_deps
        original = optional_deps.pymupdf
        optional_deps.pymupdf = None
        try:
            objects = [
                {"type": "text", "text": "He", "fontResource": "/F1", "fontSize": 12, "pdfRect": [50, 280, 10, 12]},
                {"type": "text", "text": "llo", "fontResource": "/F1", "fontSize": 12, "pdfRect": [62, 280, 14, 12]},
            ]
            warnings = []
            seen = set()
            refined = helper.refine_groups_with_pymupdf(Path("/tmp/non-existent.pdf"), 1, objects, warnings, seen)
            self.assertEqual(refined, objects)
            self.assertEqual(warnings, [])
        finally:
            optional_deps.pymupdf = original

    def test_pymupdf_refinement_merges_two_text_objects_in_the_same_layout_line(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-pymupdf-refine-") as workdir_name:
            pdf_path = Path(workdir_name) / "refine.pdf"
            make_pdf(pdf_path)

            class FakeRect:
                def __init__(self, height):
                    self.height = height

            class FakePage:
                def __init__(self, height):
                    self.rect = FakeRect(height)

                def get_text(self, kind):
                    if kind != "words":
                        return []
                    return [
                        (50, 8, 76, 20, "Hello", 0, 0, 0),
                    ]

            class FakeDocument:
                def __init__(self, page):
                    self.page_count = 1
                    self._page = page

                def load_page(self, _index):
                    return self._page

                def close(self):
                    pass

            page = FakePage(300)
            from okular_pdf_edit_pkg import optional_deps
            original = optional_deps.pymupdf
            optional_deps.pymupdf = type(
                "FakePyMuPdf", (), {"open": staticmethod(lambda _path: FakeDocument(page))}
            )

            input_objects = [
                {
                    "type": "text",
                    "text": "He",
                    "encodedText": "He",
                    "fontResource": "/F1",
                    "fontSize": 12,
                    "color": "#000000",
                    "textCtm": [1, 0, 0, 1, 50, 280],
                    "pdfRect": [50, 280, 10, 12],
                    "rect": [0.25, 0.05, 0.30, 0.10],
                    "sourceOperationIndex": 3,
                    "streamOperationIndex": 3,
                },
                {
                    "type": "text",
                    "text": "llo",
                    "encodedText": "llo",
                    "fontResource": "/F1",
                    "fontSize": 12,
                    "color": "#000000",
                    "textCtm": [1, 0, 0, 1, 50, 280],
                    "pdfRect": [62, 280, 14, 12],
                    "rect": [0.31, 0.05, 0.45, 0.10],
                    "sourceOperationIndex": 4,
                    "streamOperationIndex": 4,
                },
            ]
            warnings = []
            seen = set()
            try:
                refined = helper.refine_groups_with_pymupdf(pdf_path, 1, input_objects, warnings, seen)
                self.assertEqual(len(refined), 1)
                merged = refined[0]
                self.assertEqual(merged.get("type"), "text")
                self.assertTrue(merged.get("groupedText"))
                self.assertTrue(merged.get("pymupdfRefined"))
                self.assertEqual(merged.get("sourceOperationIndexes"), [3, 4])
                self.assertEqual(merged.get("text"), "Hello")
                self.assertEqual(warnings, [])
            finally:
                optional_deps.pymupdf = original


class OcrFallbackTest(unittest.TestCase):
    def test_ocr_fallback_is_skipped_when_module_missing(self):
        load_helper()  # ensures package is importable from script directory
        from okular_pdf_edit_pkg import optional_deps
        from okular_pdf_edit_pkg.ocr.fallback import run_ocrmypdf_to_temp
        original = optional_deps.ocrmypdf
        optional_deps.ocrmypdf = None
        try:
            warnings = []
            seen = set()
            result = run_ocrmypdf_to_temp(Path("/tmp/none.pdf"), 1, warnings, seen)
            self.assertIsNone(result)
            self.assertTrue(any("ocrmypdf" in message for message in warnings))
        finally:
            optional_deps.ocrmypdf = original

    def test_inspect_page_reports_module_availability_flags(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-inspect-availability-") as workdir_name:
            pdf_path = Path(workdir_name) / "availability.pdf"
            make_pdf(pdf_path)
            result = helper.inspect_page(pdf_path, 1)
            self.assertIn("pymupdfAvailable", result)
            self.assertIn("ocrmypdfAvailable", result)
            self.assertIsInstance(result["pymupdfAvailable"], bool)
            self.assertIsInstance(result["ocrmypdfAvailable"], bool)

    def test_inspect_page_cli_accepts_ocr_fallback_and_no_pymupdf_refine_flags(self):
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-inspect-flags-cli-") as workdir_name:
            pdf_path = Path(workdir_name) / "flags.pdf"
            make_pdf(pdf_path)
            completed = subprocess.run(
                [sys.executable, str(HELPER_PATH), "inspect-page", str(pdf_path), "--page", "1", "--ocr-fallback", "--no-pymupdf-refine"],
                capture_output=True,
                text=True,
            )
            self.assertEqual(completed.returncode, 0, completed.stderr)
            payload = json.loads(completed.stdout)
            self.assertTrue(payload["ok"])
            self.assertEqual(payload["page"], 1)
            self.assertIn("pymupdfAvailable", payload)
            self.assertIn("ocrmypdfAvailable", payload)


class Track0InfrastructureTest(unittest.TestCase):
    def test_fixture_matrix_generator_writes_expected_json_and_validates(self):
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-fixture-matrix-") as workdir_name:
            root = Path(workdir_name) / "fixtures" / "pdfs"
            written = generate_fixture_matrix(root, only=["objects/text-base14-tj"], force=True)
            self.assertTrue(any(path.name == "text-base14-tj.pdf" for path in written))
            expected_path = root / "objects" / "text-base14-tj.expected.json"
            self.assertTrue(expected_path.is_file())
            expected = json.loads(expected_path.read_text(encoding="utf-8"))
            self.assertTrue(expected["inspection"]["ok"])
            self.assertEqual(expected["inspection"]["objectCount"], 1)
            self.assertEqual(expected["inspection"]["objects"][0]["type"], "text")

            validation = validate_fixture_matrix(root)
            self.assertTrue(validation["ok"], validation["failures"])
            self.assertEqual(validation["checked"], 1)

    def test_benchmark_writes_csv_and_accepts_matching_baseline(self):
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-bench-") as workdir_name:
            workdir = Path(workdir_name)
            pdf_path = workdir / "bench.pdf"
            make_original_text_pdf(pdf_path)
            rows = run_inspect_benchmark(pdf_path, page=1, iterations=1)
            self.assertEqual(len(rows), 1)
            self.assertEqual(rows[0]["command"], "inspect")
            self.assertEqual(rows[0]["ok"], "true")
            csv_path = workdir / "baseline.csv"
            write_csv(rows, csv_path)
            with csv_path.open("r", encoding="utf-8", newline="") as handle:
                parsed = list(csv.DictReader(handle))
            self.assertEqual(parsed[0]["command"], "inspect")
            self.assertEqual(check_regression(rows, csv_path), [])

    def test_apply_telemetry_is_local_and_opt_in(self):
        helper = load_helper()
        old_telemetry = os.environ.get("OKULAR_PDF_EDIT_TELEMETRY")
        old_cache_home = os.environ.get("XDG_CACHE_HOME")
        with tempfile.TemporaryDirectory(prefix="okular-pdf-edit-telemetry-") as workdir_name:
            workdir = Path(workdir_name)
            os.environ["OKULAR_PDF_EDIT_TELEMETRY"] = "1"
            os.environ["XDG_CACHE_HOME"] = str(workdir / "cache")
            try:
                pdf_path = workdir / "telemetry.pdf"
                make_pdf(pdf_path)
                helper.apply_operations(pdf_path, {
                    "version": 1,
                    "operations": [{
                        "type": "text",
                        "page": 1,
                        "rect": [0.1, 0.1, 0.4, 0.2],
                        "text": "telemetry",
                    }],
                })
                log_path = telemetry_log_path()
                self.assertTrue(log_path.is_file())
                event = json.loads(log_path.read_text(encoding="utf-8").splitlines()[-1])
                self.assertEqual(event["command"], "apply")
                self.assertEqual(event["op_type"], "text")
                self.assertEqual(event["fallback_kind"], "overlay")
                self.assertNotIn(str(pdf_path), json.dumps(event))

                completed = subprocess.run([sys.executable, str(HELPER_PATH), "info"], capture_output=True, text=True)
                self.assertEqual(completed.returncode, 0, completed.stderr)
                info = json.loads(completed.stdout)
                self.assertTrue(info["ok"])
                self.assertEqual(info["protocol"]["currentVersion"], 1)
                self.assertTrue(info["telemetry"]["enabled"])
                self.assertEqual(info["telemetry"]["lastEvent"]["op_type"], "text")
            finally:
                if old_telemetry is None:
                    os.environ.pop("OKULAR_PDF_EDIT_TELEMETRY", None)
                else:
                    os.environ["OKULAR_PDF_EDIT_TELEMETRY"] = old_telemetry
                if old_cache_home is None:
                    os.environ.pop("XDG_CACHE_HOME", None)
                else:
                    os.environ["XDG_CACHE_HOME"] = old_cache_home


if __name__ == "__main__":
    unittest.main()
