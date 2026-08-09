"""Focused PDF assertions used by edit-mode QA tests."""

import argparse
import json
import shutil
import subprocess
from pathlib import Path

import pikepdf

from .. import optional_deps
from .csi_check import check_content_stream_invariants


class PdfAssertionError(AssertionError):
    """Raised when a PDF assertion fails."""


def assert_pdf_integrity(pdf_path):
    result = check_content_stream_invariants(pdf_path)
    if not result["ok"]:
        raise PdfAssertionError("; ".join(result["errors"]))
    return result


def assert_page_count(pdf_path, expected_count):
    with pikepdf.open(pdf_path) as pdf:
        actual_count = len(pdf.pages)
    if actual_count != expected_count:
        raise PdfAssertionError(f"expected {expected_count} pages, got {actual_count}")
    return actual_count


def extract_text(pdf_path, page=None):
    fitz = optional_deps.pymupdf
    if fitz is not None:
        document = fitz.open(str(pdf_path))
        try:
            if page is not None:
                return document[page - 1].get_text()
            return "\n".join(pdf_page.get_text() for pdf_page in document)
        finally:
            document.close()

    if shutil.which("pdftotext") is None:
        raise RuntimeError("no text extractor available: PyMuPDF and pdftotext are both unavailable")
    command = ["pdftotext", str(pdf_path), "-"]
    completed = subprocess.run(command, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False)
    if completed.returncode != 0:
        raise RuntimeError(completed.stderr.strip() or "pdftotext failed")
    return completed.stdout


def assert_text_searchable(pdf_path, text, page=None):
    extracted = extract_text(pdf_path, page=page)
    if text not in extracted:
        raise PdfAssertionError(f"text not searchable: {text!r}")
    return extracted


def _font_descriptor(font):
    descriptor = font.get("/FontDescriptor")
    if descriptor is not None:
        return descriptor
    descendants = font.get("/DescendantFonts")
    if descendants:
        descendant = descendants[0]
        return descendant.get("/FontDescriptor")
    return None


def _font_is_embedded(font):
    descriptor = _font_descriptor(font)
    if descriptor is None:
        return False
    return any(descriptor.get(key) is not None for key in ("/FontFile", "/FontFile2", "/FontFile3"))


def _font_name_matches(font, expected_name):
    if expected_name is None:
        return True
    expected_name = str(expected_name).lower()
    candidates = [str(font.get("/BaseFont", ""))]
    descriptor = _font_descriptor(font)
    if descriptor is not None:
        candidates.append(str(descriptor.get("/FontName", "")))
    return any(expected_name in candidate.lower() for candidate in candidates)


def embedded_fonts(pdf_path):
    fonts = []
    with pikepdf.open(pdf_path) as pdf:
        for page_index, page in enumerate(pdf.pages, start=1):
            resources = page.get("/Resources", {})
            page_fonts = resources.get("/Font", {}) if resources else {}
            for resource_name, font in page_fonts.items():
                fonts.append({
                    "page": page_index,
                    "resource": str(resource_name),
                    "baseFont": str(font.get("/BaseFont", "")),
                    "embedded": _font_is_embedded(font),
                })
    return fonts


def assert_font_embedded(pdf_path, font_name=None):
    matches = []
    with pikepdf.open(pdf_path) as pdf:
        for page in pdf.pages:
            resources = page.get("/Resources", {})
            page_fonts = resources.get("/Font", {}) if resources else {}
            for _resource_name, font in page_fonts.items():
                if _font_name_matches(font, font_name):
                    matches.append(font)
    if not matches:
        raise PdfAssertionError(f"font not found: {font_name!r}")
    if not any(_font_is_embedded(font) for font in matches):
        raise PdfAssertionError(f"font is present but not embedded: {font_name!r}")
    return True


def main(argv=None):
    parser = argparse.ArgumentParser(description="Run focused PDF assertions.")
    parser.add_argument("pdf")
    parser.add_argument("--page-count", type=int)
    parser.add_argument("--text")
    parser.add_argument("--text-page", type=int)
    parser.add_argument("--font-embedded")
    parser.add_argument("--integrity", action="store_true")
    parser.add_argument("--pretty", action="store_true")
    args = parser.parse_args(argv)

    checks = []
    try:
        if args.integrity:
            checks.append({"integrity": assert_pdf_integrity(args.pdf)["ok"]})
        if args.page_count is not None:
            checks.append({"pageCount": assert_page_count(args.pdf, args.page_count)})
        if args.text is not None:
            assert_text_searchable(args.pdf, args.text, page=args.text_page)
            checks.append({"textSearchable": args.text})
        if args.font_embedded is not None:
            checks.append({"fontEmbedded": assert_font_embedded(args.pdf, args.font_embedded)})
        result = {"ok": True, "pdf": str(Path(args.pdf)), "checks": checks}
    except Exception as exc:
        result = {"ok": False, "pdf": str(Path(args.pdf)), "error": str(exc), "errorType": type(exc).__name__}

    print(json.dumps(result, ensure_ascii=False, indent=2 if args.pretty else None))
    return 0 if result.get("ok") else 1


if __name__ == "__main__":
    raise SystemExit(main())
