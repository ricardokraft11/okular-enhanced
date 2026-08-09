#!/usr/bin/env python3.14
"""Tests for the first-class OCR helper (track G.1).

Covers:
- AT3: refuses to overwrite the input PDF
- Missing tesseract language data is reported, not silently ignored
- A real ocrmypdf round-trip on synthetic image-only PDFs produces searchable text

The round-trip tests are skipped when tesseract is missing or the relevant
language data (grc, lat) is not installed; in that mode only the validation
tests run.
"""

import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from okular_pdf_edit_pkg.ocr.recognize import (  # noqa: E402
    DEFAULT_LANGUAGES,
    list_tesseract_languages,
    recognize_text,
)

INSTALLED_LANGS = set(list_tesseract_languages())
HAS_TESSERACT = bool(INSTALLED_LANGS)
HAS_GRC = "grc" in INSTALLED_LANGS
HAS_LAT = "lat" in INSTALLED_LANGS
PDFTOTEXT = shutil.which("pdftotext")


def _greek_capable_font():
    candidates = [
        "/usr/share/fonts/gnu-free/FreeSerif.otf",
        "/usr/share/fonts/gnu-free/FreeSerifBold.otf",
        "/usr/share/fonts/TTF/DejaVuSerif.ttf",
        "/usr/share/fonts/dejavu/DejaVuSerif.ttf",
    ]
    for path in candidates:
        if os.path.exists(path):
            return path
    return None


def _render_image_only_pdf(text, font_path, out_pdf, width=1700, height=2200, font_size=42):
    """Rasterize `text` to a PNG, then embed as a single-page image-only PDF."""
    from PIL import Image, ImageDraw, ImageFont

    image = Image.new("RGB", (width, height), "white")
    draw = ImageDraw.Draw(image)
    font = ImageFont.truetype(font_path, font_size)
    margin_x = 120
    margin_y = 180
    line_height = int(font_size * 1.4)
    y = margin_y
    for line in text.splitlines():
        draw.text((margin_x, y), line, fill="black", font=font)
        y += line_height
    image.save(out_pdf, "PDF", resolution=200.0)


def _pdftotext(path):
    result = subprocess.run(
        [PDFTOTEXT, "-layout", str(path), "-"],
        capture_output=True,
        text=True,
        timeout=30,
        check=True,
    )
    return result.stdout


class RecognizeTextValidationTests(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="okular-ocr-test-"))
        self.addCleanup(shutil.rmtree, self.tmp, ignore_errors=True)
        self.input_pdf = self.tmp / "input.pdf"
        self.input_pdf.write_bytes(b"%PDF-1.4\n%fake\n")

    def test_refuses_when_output_equals_input(self):
        """AT3 from PDF_EDITING_DEVELOPMENT_PLAN: never overwrite the original."""
        result = recognize_text(self.input_pdf, self.input_pdf)
        self.assertFalse(result["ok"])
        self.assertIn("never overwrites", result["error"])

    def test_missing_input_is_reported(self):
        result = recognize_text(self.tmp / "missing.pdf", self.tmp / "out.pdf")
        self.assertFalse(result["ok"])
        self.assertEqual(result["errorType"], "FileNotFoundError")

    def test_missing_language_is_reported(self):
        if not HAS_TESSERACT:
            self.skipTest("tesseract not installed; cannot enumerate languages")
        bogus = "zzz_definitely_not_a_real_lang"
        self.assertNotIn(bogus, INSTALLED_LANGS)
        result = recognize_text(
            self.input_pdf,
            self.tmp / "out.pdf",
            languages=[bogus],
        )
        self.assertFalse(result["ok"])
        self.assertIn(bogus, result.get("missingLanguages", []))

    def test_force_ocr_and_skip_text_are_mutually_exclusive(self):
        result = recognize_text(
            self.input_pdf,
            self.tmp / "out.pdf",
            force_ocr=True,
            skip_text=True,
        )
        self.assertFalse(result["ok"])

    def test_default_languages_constant(self):
        self.assertEqual(DEFAULT_LANGUAGES, ("por", "eng"))


@unittest.skipUnless(PDFTOTEXT, "pdftotext binary not available")
@unittest.skipUnless(HAS_TESSERACT, "tesseract not installed")
class RecognizeTextRoundTripTests(unittest.TestCase):
    """Real ocrmypdf round-trip on synthetic image-only PDFs."""

    @classmethod
    def setUpClass(cls):
        cls.font_path = _greek_capable_font()
        cls.tmp = Path(tempfile.mkdtemp(prefix="okular-ocr-roundtrip-"))

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    @unittest.skipUnless(HAS_LAT, "tesseract-data-lat not installed")
    def test_latin_round_trip_recovers_keyword(self):
        if self.font_path is None:
            self.skipTest("no serif font with latin support found")
        text = "GALLIA EST OMNIS DIVISA IN PARTES TRES"
        input_pdf = self.tmp / "latin-input.pdf"
        output_pdf = self.tmp / "latin-output.pdf"
        _render_image_only_pdf(text, self.font_path, input_pdf)
        result = recognize_text(
            input_pdf,
            output_pdf,
            languages=["lat"],
            force_ocr=True,
            optimize=0,
        )
        self.assertTrue(result["ok"], msg=result.get("error"))
        self.assertTrue(output_pdf.exists())
        recovered = _pdftotext(output_pdf).upper()
        self.assertIn("GALLIA", recovered)

    @unittest.skipUnless(HAS_GRC, "tesseract-data-grc not installed")
    def test_greek_round_trip_recovers_keyword(self):
        if self.font_path is None or "Greek" not in subprocess.run(
            ["fc-match", "-v", os.path.basename(self.font_path)],
            capture_output=True,
            text=True,
            check=False,
        ).stdout and not self.font_path.endswith("FreeSerif.otf"):
            # FreeSerif is known-good for polytonic Greek; bail if absent
            if not self.font_path or not self.font_path.endswith("FreeSerif.otf"):
                self.skipTest("FreeSerif (polytonic-capable) not available")
        text = "ΜΗΝΙΝ ΑΕΙΔΕ ΘΕΑ ΠΗΛΗΙΑΔΕΩ ΑΧΙΛΗΟΣ"
        input_pdf = self.tmp / "greek-input.pdf"
        output_pdf = self.tmp / "greek-output.pdf"
        _render_image_only_pdf(text, self.font_path, input_pdf)
        result = recognize_text(
            input_pdf,
            output_pdf,
            languages=["grc"],
            force_ocr=True,
            optimize=0,
        )
        self.assertTrue(result["ok"], msg=result.get("error"))
        self.assertTrue(output_pdf.exists())
        recovered = _pdftotext(output_pdf)
        # Tesseract grc routinely confuses similar uppercase shapes; we accept
        # a generous match on a single common word root.
        self.assertTrue(
            any(token in recovered for token in ("ΜΗΝΙΝ", "ΘΕΑ", "ΑΕΙΔΕ", "ΑΧΙΛΗΟΣ", "μηνιν", "θεα")),
            msg=f"no expected token recovered; got:\n{recovered[:400]}",
        )

    @unittest.skipUnless(HAS_LAT and HAS_GRC, "needs both grc and lat tessdata")
    def test_multilingual_pages_arg_restricts_processing(self):
        if self.font_path is None:
            self.skipTest("no serif font available")
        text = "SENATUS POPULUSQUE ROMANUS"
        input_pdf = self.tmp / "pages-input.pdf"
        output_pdf = self.tmp / "pages-output.pdf"
        _render_image_only_pdf(text, self.font_path, input_pdf)
        result = recognize_text(
            input_pdf,
            output_pdf,
            languages="lat+grc",
            pages="1",
            force_ocr=True,
            optimize=0,
        )
        self.assertTrue(result["ok"], msg=result.get("error"))
        self.assertEqual(result["pages"], "1")
        self.assertEqual(result["languages"], ["lat", "grc"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
