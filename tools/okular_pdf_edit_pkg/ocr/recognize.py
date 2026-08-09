"""First-class OCR (track G.1): rebuild the input PDF as a searchable copy.

Distinct from `fallback.py`, which OCRs a single page only to expose visual-only
text objects to the inspect-page pipeline. This module produces a real
searchable PDF on disk (the original file is never modified — see plan
constraint AT3).
"""

import shutil
import subprocess
from pathlib import Path

from .. import optional_deps

DEFAULT_LANGUAGES = ("por", "eng")


def list_tesseract_languages():
    """Return the list of tesseract language codes installed on this system.

    Empty list if tesseract is missing (caller should treat as "OCR unavailable").
    """
    binary = shutil.which("tesseract")
    if binary is None:
        return []
    try:
        completed = subprocess.run(
            [binary, "--list-langs"],
            capture_output=True,
            text=True,
            timeout=10,
            check=False,
        )
    except (OSError, subprocess.TimeoutExpired):
        return []
    languages = []
    for line in completed.stdout.splitlines():
        line = line.strip()
        if not line or line.lower().startswith("list of available"):
            continue
        languages.append(line)
    languages.sort()
    return languages


def _normalize_languages(languages):
    if isinstance(languages, str):
        parts = [p.strip() for p in languages.replace(",", "+").split("+")]
    else:
        parts = [str(p).strip() for p in languages]
    deduped = []
    seen = set()
    for part in parts:
        if not part or part in seen:
            continue
        seen.add(part)
        deduped.append(part)
    if not deduped:
        deduped = list(DEFAULT_LANGUAGES)
    return deduped


def _normalize_pages(pages, page_count=None):
    """Accept None / 'all' / '1-3' / '2,4-6' / iterable[int]; return tesseract-friendly string or None."""
    if pages is None or (isinstance(pages, str) and pages.strip().lower() in ("", "all")):
        return None
    if isinstance(pages, (list, tuple)):
        joined = ",".join(str(int(p)) for p in pages if int(p) >= 1)
        return joined or None
    text = str(pages).strip()
    if not text:
        return None
    return text


def recognize_text(
    input_pdf,
    output_pdf,
    languages=DEFAULT_LANGUAGES,
    pages=None,
    deskew=True,
    clean=True,
    force_ocr=False,
    skip_text=False,
    optimize=1,
    output_type="pdf",
):
    """Run ocrmypdf on `input_pdf` and write the searchable copy to `output_pdf`.

    Returns dict with at least: ok, output, languages, pages, exit_code, message.
    Never overwrites `input_pdf` (constraint AT3 from PDF_EDITING_DEVELOPMENT_PLAN).
    """
    input_path = Path(input_pdf).expanduser().resolve()
    output_path = Path(output_pdf).expanduser().resolve()

    if not input_path.exists():
        return {"ok": False, "error": f"input PDF not found: {input_path}", "errorType": "FileNotFoundError"}
    if input_path == output_path:
        return {"ok": False, "error": "output path must differ from input (OCR never overwrites the original)", "errorType": "ValueError"}
    if optional_deps.ocrmypdf is None:
        return {"ok": False, "error": "ocrmypdf is not installed", "errorType": "ModuleNotFoundError"}
    if force_ocr and skip_text:
        return {"ok": False, "error": "force_ocr and skip_text are mutually exclusive", "errorType": "ValueError"}

    lang_list = _normalize_languages(languages)
    available = set(list_tesseract_languages())
    if available:
        missing = [code for code in lang_list if code not in available]
        if missing:
            return {
                "ok": False,
                "error": f"missing tesseract language data: {', '.join(missing)}",
                "errorType": "LookupError",
                "missingLanguages": missing,
                "availableLanguages": sorted(available),
            }

    page_spec = _normalize_pages(pages)

    output_path.parent.mkdir(parents=True, exist_ok=True)

    kwargs = dict(
        language=lang_list,
        deskew=bool(deskew),
        clean=bool(clean),
        optimize=int(optimize),
        progress_bar=False,
        output_type=output_type,
        quiet=True,
    )
    if force_ocr:
        kwargs["force_ocr"] = True
    elif skip_text:
        kwargs["skip_text"] = True
    if page_spec is not None:
        kwargs["pages"] = page_spec

    try:
        exit_code = optional_deps.ocrmypdf.ocr(str(input_path), str(output_path), **kwargs)
    except Exception as exc:
        return {
            "ok": False,
            "error": str(exc),
            "errorType": type(exc).__name__,
            "languages": lang_list,
            "pages": page_spec,
        }

    return {
        "ok": True,
        "output": str(output_path),
        "languages": lang_list,
        "pages": page_spec,
        "exitCode": int(exit_code) if exit_code is not None else 0,
        "message": "OCR completo; PDF pesquisavel gravado em copia",
    }
