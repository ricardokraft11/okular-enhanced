"""Render PDFs to pixels and compare them with a small, explicit tolerance."""

import argparse
import json
import shutil
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageChops

from .. import optional_deps


class RenderDiffAssertionError(AssertionError):
    """Raised when two PDFs render differently above the requested tolerance."""


def _render_with_pymupdf(pdf_path, dpi):
    fitz = optional_deps.pymupdf
    if fitz is None:
        return None
    document = fitz.open(str(pdf_path))
    try:
        matrix = fitz.Matrix(dpi / 72.0, dpi / 72.0)
        images = []
        for page in document:
            pixmap = page.get_pixmap(matrix=matrix, alpha=False, colorspace=fitz.csRGB)
            image = Image.frombytes("RGB", (pixmap.width, pixmap.height), pixmap.samples)
            images.append(image.copy())
        return images
    finally:
        document.close()


def _render_with_pdftoppm(pdf_path, dpi):
    if shutil.which("pdftoppm") is None:
        raise RuntimeError("no PDF renderer available: PyMuPDF and pdftoppm are both unavailable")
    with tempfile.TemporaryDirectory(prefix="okular-render-diff-") as temp_dir_name:
        temp_dir = Path(temp_dir_name)
        prefix = temp_dir / "page"
        completed = subprocess.run(
            ["pdftoppm", "-png", "-r", str(dpi), str(pdf_path), str(prefix)],
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            check=False,
        )
        if completed.returncode != 0:
            raise RuntimeError(completed.stderr.strip() or "pdftoppm failed")
        rendered = []
        for page_path in sorted(temp_dir.glob("page-*.png")):
            with Image.open(page_path) as image:
                rendered.append(image.convert("RGB").copy())
        return rendered


def render_pdf_pages(pdf_path, dpi=144):
    pdf_path = Path(pdf_path)
    pages = _render_with_pymupdf(pdf_path, dpi)
    if pages is not None:
        return pages
    return _render_with_pdftoppm(pdf_path, dpi)


def _write_diff_image(diff_image, output_path):
    amplified = diff_image.point(lambda value: min(255, value * 8))
    amplified.save(output_path)


def _compare_images(expected_image, actual_image, channel_threshold, diff_output_path=None):
    if expected_image.size != actual_image.size:
        return {
            "ok": False,
            "reason": "size-mismatch",
            "expectedSize": list(expected_image.size),
            "actualSize": list(actual_image.size),
            "diffFraction": 1.0,
            "meanAbsoluteError": 1.0,
            "maxChannelDelta": 255,
        }

    expected_image = expected_image.convert("RGB")
    actual_image = actual_image.convert("RGB")
    diff = ImageChops.difference(expected_image, actual_image)
    if diff_output_path is not None:
        _write_diff_image(diff, diff_output_path)

    histogram = diff.histogram()
    channel_values = len(histogram)
    total_channels = expected_image.width * expected_image.height * len(expected_image.getbands())
    changed_channels = 0
    absolute_error = 0
    max_delta = 0
    for offset in range(0, channel_values, 256):
        for delta, count in enumerate(histogram[offset:offset + 256]):
            if count == 0:
                continue
            if delta > channel_threshold:
                changed_channels += count
            absolute_error += delta * count
            if delta > max_delta:
                max_delta = delta

    return {
        "ok": changed_channels == 0,
        "reason": "different-pixels" if changed_channels else "identical",
        "expectedSize": list(expected_image.size),
        "actualSize": list(actual_image.size),
        "diffFraction": changed_channels / total_channels if total_channels else 0.0,
        "meanAbsoluteError": absolute_error / (total_channels * 255.0) if total_channels else 0.0,
        "maxChannelDelta": max_delta,
    }


def compare_pdfs(expected_pdf, actual_pdf, tolerance=0.001, dpi=144, channel_threshold=0, output_dir=None):
    expected_pdf = Path(expected_pdf)
    actual_pdf = Path(actual_pdf)
    output_path = Path(output_dir) if output_dir else None
    if output_path is not None:
        output_path.mkdir(parents=True, exist_ok=True)

    expected_pages = render_pdf_pages(expected_pdf, dpi=dpi)
    actual_pages = render_pdf_pages(actual_pdf, dpi=dpi)
    pages = []
    max_diff_fraction = 0.0
    total_changed_fraction = 0.0
    ok = len(expected_pages) == len(actual_pages)
    if not ok:
        max_diff_fraction = 1.0

    page_count = max(len(expected_pages), len(actual_pages))
    for page_index in range(page_count):
        if page_index >= len(expected_pages) or page_index >= len(actual_pages):
            page_result = {
                "page": page_index + 1,
                "ok": False,
                "reason": "page-count-mismatch",
                "diffFraction": 1.0,
                "meanAbsoluteError": 1.0,
                "maxChannelDelta": 255,
            }
        else:
            diff_output_path = None
            if output_path is not None:
                diff_output_path = output_path / f"diff-page-{page_index + 1}.png"
            page_result = _compare_images(expected_pages[page_index], actual_pages[page_index], channel_threshold, diff_output_path)
            page_result["page"] = page_index + 1
            page_result["ok"] = page_result["diffFraction"] <= tolerance
        max_diff_fraction = max(max_diff_fraction, page_result["diffFraction"])
        total_changed_fraction += page_result["diffFraction"]
        ok = ok and page_result["ok"]
        pages.append(page_result)

    return {
        "ok": ok,
        "expected": str(expected_pdf),
        "actual": str(actual_pdf),
        "dpi": dpi,
        "tolerance": tolerance,
        "channelThreshold": channel_threshold,
        "pageCountExpected": len(expected_pages),
        "pageCountActual": len(actual_pages),
        "maxDiffFraction": max_diff_fraction,
        "meanPageDiffFraction": total_changed_fraction / page_count if page_count else 0.0,
        "pages": pages,
    }


def assert_render_diff(expected_pdf, actual_pdf, tolerance=0.001, dpi=144, channel_threshold=0, output_dir=None):
    result = compare_pdfs(
        expected_pdf,
        actual_pdf,
        tolerance=tolerance,
        dpi=dpi,
        channel_threshold=channel_threshold,
        output_dir=output_dir,
    )
    if not result["ok"]:
        raise RenderDiffAssertionError(
            f"render diff exceeded tolerance {tolerance}: maxDiffFraction={result['maxDiffFraction']:.6f}"
        )
    return result


def main(argv=None):
    parser = argparse.ArgumentParser(description="Render two PDFs and compare their pixels.")
    parser.add_argument("expected_pdf")
    parser.add_argument("actual_pdf")
    parser.add_argument("--tolerance", type=float, default=0.001)
    parser.add_argument("--dpi", type=int, default=144)
    parser.add_argument("--channel-threshold", type=int, default=0)
    parser.add_argument("--output-dir")
    parser.add_argument("--pretty", action="store_true")
    args = parser.parse_args(argv)

    try:
        result = compare_pdfs(
            args.expected_pdf,
            args.actual_pdf,
            tolerance=args.tolerance,
            dpi=args.dpi,
            channel_threshold=args.channel_threshold,
            output_dir=args.output_dir,
        )
    except Exception as exc:
        result = {"ok": False, "error": str(exc), "errorType": type(exc).__name__}

    print(json.dumps(result, ensure_ascii=False, indent=2 if args.pretty else None))
    return 0 if result.get("ok") else 1


if __name__ == "__main__":
    raise SystemExit(main())
