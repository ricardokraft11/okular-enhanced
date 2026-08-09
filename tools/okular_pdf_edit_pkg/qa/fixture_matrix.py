"""Generate and validate the Track 0 PDF edit fixture matrix."""

import argparse
import json
from dataclasses import dataclass
from pathlib import Path

import pikepdf
from PIL import Image
from reportlab.lib.utils import ImageReader
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.cidfonts import UnicodeCIDFont
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen import canvas

from ..inspect.page import inspect_page


@dataclass(frozen=True)
class FixtureScenario:
    scenario_id: str
    title: str
    validates: str
    generator: object | None
    generated_on_demand: bool = False


def _type1_font(base_font="/Helvetica"):
    return pikepdf.Dictionary({
        "/Type": pikepdf.Name("/Font"),
        "/Subtype": pikepdf.Name("/Type1"),
        "/BaseFont": pikepdf.Name(base_font),
        "/Encoding": pikepdf.Name("/WinAnsiEncoding"),
    })


def _font_resources(base_font="/Helvetica"):
    return pikepdf.Dictionary({"/Font": pikepdf.Dictionary({"/F1": _type1_font(base_font)})})


def _save_pdf(path, content, resources=None, page_size=(200, 300), rotate=None, cropbox=None, content_array=False, linearize=False, encryption=None):
    pdf = pikepdf.Pdf.new()
    page = pdf.add_blank_page(page_size=page_size)
    if resources is not None:
        page.Resources = resources
    if rotate is not None:
        page.Rotate = int(rotate)
    if cropbox is not None:
        page.CropBox = pikepdf.Array(cropbox)
    if content_array:
        page.Contents = pikepdf.Array([pdf.make_stream(content), pdf.make_stream(b"q\n0 0 1 RG\n1 w\n20 60 50 20 re\nS\nQ\n")])
    else:
        page.Contents = pdf.make_stream(content)
    pdf.save(path, linearize=linearize, encryption=encryption)


def _text_stream(operator="Tj", text=b"Hello"):
    if operator == "Tj":
        show = b"(" + text + b") Tj\n"
    elif operator == "TJ":
        show = b"[(Hel) -20 (lo)] TJ\n"
    elif operator == "'":
        show = b"(" + text + b") '\n"
    elif operator == '"':
        show = b"0 0 (" + text + b") \"\n"
    else:
        raise ValueError(operator)
    return b"BT\n/F1 12 Tf\n1 0 0 1 20 220 Tm\n" + show + b"ET\n"


def _make_text_tj(path):
    _save_pdf(path, _text_stream("Tj"), _font_resources())


def _make_text_tj_array(path):
    _save_pdf(path, _text_stream("TJ"), _font_resources(), content_array=True)


def _make_text_quoted(path):
    content = b"BT\n/F1 12 Tf\n1 0 0 1 20 240 Tm\n(Quote single) '\n0 0 (Quote double) \"\nET\n"
    _save_pdf(path, content, _font_resources())


def _make_non_base14_alias(path):
    _save_pdf(path, _text_stream("Tj"), _font_resources("/CharterBT-Bold"))


def _register_ttf(label, candidates):
    for candidate in candidates:
        path = Path(candidate)
        if path.is_file():
            try:
                pdfmetrics.registerFont(TTFont(label, str(path)))
                return label
            except Exception:
                continue
    return "Helvetica"


def _make_reportlab_text(path, text, font_name="Helvetica", font_size=14):
    c = canvas.Canvas(str(path), pagesize=(240, 320))
    c.setFont(font_name, font_size)
    c.drawString(32, 240, text)
    c.setStrokeColorRGB(0.2, 0.35, 0.6)
    c.rect(30, 210, 140, 34, stroke=1, fill=0)
    c.save()


def _make_ttf_text(path):
    font = _register_ttf("OkularFixtureDejaVu", ["/usr/share/fonts/TTF/DejaVuSans.ttf"])
    _make_reportlab_text(path, "Embedded TrueType text", font)


def _make_cid_text(path):
    try:
        pdfmetrics.registerFont(UnicodeCIDFont("STSong-Light"))
        _make_reportlab_text(path, "CID fixture text", "STSong-Light")
    except Exception:
        _make_non_base14_alias(path)


def _make_cjk_text(path):
    try:
        pdfmetrics.registerFont(UnicodeCIDFont("STSong-Light"))
        _make_reportlab_text(path, "Okular CJK \u6f22\u5b57", "STSong-Light")
    except Exception:
        _make_ttf_text(path)


def _make_arabic_text(path):
    font = _register_ttf("OkularFixtureArabic", ["/usr/share/fonts/noto/NotoSansArabic-Regular.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf"])
    _make_reportlab_text(path, "Arabic fixture \u0645\u0631\u062d\u0628\u0627", font)


def _make_latex_text(path):
    font = _register_ttf("OkularFixtureSerif", ["/usr/share/fonts/TTF/DejaVuSerif.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf"])
    _make_reportlab_text(path, "CMR-like fixture: E = mc^2", font)


def _make_rectangle(path):
    content = b"q\n0.1 0.2 0.6 RG\n0.8 0.9 1 rg\n2 w\n40 156 70 54 re\nB\nQ\n"
    _save_pdf(path, content)


def _make_ellipse(path):
    content = (
        b"q\n0 0.2 0.7 RG\n0.8 1 0.8 rg\n1.5 w\n"
        b"80 150 m\n102.091 150 120 167.909 120 190 c\n"
        b"120 212.091 102.091 230 80 230 c\n"
        b"57.909 230 40 212.091 40 190 c\n"
        b"40 167.909 57.909 150 80 150 c\nB\nQ\n"
    )
    _save_pdf(path, content)


def _make_bezier_path(path):
    _save_pdf(path, b"q\n1 0 0 RG\n2 w\n20 50 m\n30 90 70 110 100 140 c\nS\nQ\n")


def _make_line(path):
    _save_pdf(path, b"q\n0 0 0 RG\n3 w\n20 40 m\n160 240 l\nS\nQ\n")


def _draw_image_pdf(path, mode="RGB", transparent=False):
    image_mode = "RGBA" if transparent else mode
    color = (30, 140, 210, 180) if transparent else ((30, 140, 210, 0) if mode == "CMYK" else (30, 140, 210))
    image = Image.new(image_mode, (64, 42), color)
    c = canvas.Canvas(str(path), pagesize=(220, 280))
    c.drawImage(ImageReader(image), 50, 170, width=90, height=60, mask="auto")
    c.save()


def _make_jpeg_image(path):
    _draw_image_pdf(path, mode="RGB")


def _make_png_transparency(path):
    _draw_image_pdf(path, transparent=True)


def _make_cmyk_image(path):
    _draw_image_pdf(path, mode="CMYK")


def _make_mixed(path):
    c = canvas.Canvas(str(path), pagesize=(260, 340))
    c.setFont("Helvetica", 13)
    c.drawString(32, 280, "Mixed fixture text")
    c.setFillColorRGB(0.9, 0.95, 1.0)
    c.setStrokeColorRGB(0.2, 0.35, 0.6)
    c.rect(32, 225, 150, 38, fill=1, stroke=1)
    image = Image.new("RGB", (32, 32), (220, 80, 60))
    c.drawImage(ImageReader(image), 34, 170, width=42, height=42)
    c.save()


def _make_rotated(path):
    _save_pdf(path, _text_stream("Tj", b"Rotated"), _font_resources(), rotate=90)


def _make_cropbox(path):
    _save_pdf(path, _text_stream("Tj", b"CropBox"), _font_resources(), cropbox=[20, 20, 180, 280])


def _make_encrypted(path):
    encryption = pikepdf.Encryption(owner="owner", user="fixture", R=4)
    _save_pdf(path, _text_stream("Tj", b"Encrypted"), _font_resources(), encryption=encryption)


def _make_linearized(path):
    _save_pdf(path, _text_stream("Tj", b"Linearized"), _font_resources(), linearize=True)


def _make_signature_field(path):
    _save_pdf(path, _text_stream("Tj", b"Signature field placeholder"), _font_resources())
    with pikepdf.open(path, allow_overwriting_input=True) as pdf:
        field = pikepdf.Dictionary({
            "/FT": pikepdf.Name("/Sig"),
            "/T": pikepdf.String("Synthetic signature field"),
            "/Type": pikepdf.Name("/Annot"),
            "/Subtype": pikepdf.Name("/Widget"),
            "/Rect": pikepdf.Array([40, 80, 170, 110]),
            "/F": 4,
        })
        ref = pdf.make_indirect(field)
        page = pdf.pages[0]
        page.Annots = pikepdf.Array([ref])
        pdf.Root.AcroForm = pikepdf.Dictionary({"/Fields": pikepdf.Array([ref])})
        pdf.save(path)


def _make_form(path):
    c = canvas.Canvas(str(path), pagesize=(240, 320))
    c.setFont("Helvetica", 12)
    c.drawString(32, 260, "Form fixture")
    c.acroForm.textfield(name="name", x=32, y=225, width=140, height=22, borderWidth=1)
    c.save()


def _make_redaction(path):
    _save_pdf(path, _text_stream("Tj", b"PII: 123-45-6789"), _font_resources())


def _make_ocr(path):
    image = Image.new("RGB", (160, 80), "white")
    c = canvas.Canvas(str(path), pagesize=(220, 280))
    c.drawImage(ImageReader(image), 30, 160, width=160, height=80)
    c.save()


def _make_accessibility(path):
    _save_pdf(path, _text_stream("Tj", b"Accessibility smoke"), _font_resources())


SCENARIOS = [
    FixtureScenario("overlays/basic-empty", "Overlay smoke", "blank PDF that accepts overlay operations", lambda path: _save_pdf(path, b"")),
    FixtureScenario("objects/text-base14-tj", "Base14 Tj text", "simple editable Type1 text", _make_text_tj),
    FixtureScenario("objects/text-base14-tj-array", "Base14 TJ text in /Contents array", "stream-local replacement boundaries", _make_text_tj_array),
    FixtureScenario("objects/text-base14-quoted-operators", "Quoted text operators", "single-quote and double-quote text operators", _make_text_quoted),
    FixtureScenario("objects/text-charter-non-base14", "Non-Base14 font alias", "non-Base14 editability fallback", _make_non_base14_alias),
    FixtureScenario("objects/text-cidfont-times", "CIDFont smoke", "CID/Type0 text inspection boundary", _make_cid_text),
    FixtureScenario("objects/text-cjk-noto", "CJK text", "CJK text inspection boundary", _make_cjk_text),
    FixtureScenario("objects/text-arabic-amiri", "Arabic text", "RTL/non-Latin font boundary", _make_arabic_text),
    FixtureScenario("objects/text-cmr10-latex", "LaTeX-like serif text", "academic PDF font boundary", _make_latex_text),
    FixtureScenario("objects/shapes-rectangle-re", "Rectangle path", "editable re rectangle", _make_rectangle),
    FixtureScenario("objects/shapes-ellipse-bezier", "Ellipse Bezier path", "helper ellipse pattern", _make_ellipse),
    FixtureScenario("objects/shapes-path-bezier-curves", "Unsupported Bezier path", "arbitrary vector fallback", _make_bezier_path),
    FixtureScenario("objects/shapes-line-stroke", "Line stroke", "simple line vector boundary", _make_line),
    FixtureScenario("objects/images-jpeg", "JPEG image", "imported image detection", _make_jpeg_image),
    FixtureScenario("objects/images-png-transparency", "Transparent PNG image", "image preview with alpha source", _make_png_transparency),
    FixtureScenario("objects/images-cmyk", "CMYK image", "non-RGB image boundary", _make_cmyk_image),
    FixtureScenario("objects/mixed-weasyprint-real", "Mixed layout A", "text, shape and image on one page", _make_mixed),
    FixtureScenario("objects/mixed-word-real", "Mixed layout B", "office-like mixed content", _make_mixed),
    FixtureScenario("objects/mixed-latex-real", "Mixed layout C", "academic-like mixed content", _make_mixed),
    FixtureScenario("forms/basic-acroform-text", "Basic AcroForm text field", "form preservation smoke", _make_form),
    FixtureScenario("redaction/pii-text", "PII text redaction smoke", "future sanitizing redaction target", _make_redaction),
    FixtureScenario("ocr/image-only", "Image-only OCR smoke", "OCR fallback boundary", _make_ocr),
    FixtureScenario("accessibility/untagged-text", "Untagged text", "accessibility baseline", _make_accessibility),
    FixtureScenario("edge-cases/rotated-90", "Rotated page", "page rotation handling", _make_rotated),
    FixtureScenario("edge-cases/cropbox-offset", "CropBox offset", "non-default cropbox geometry", _make_cropbox),
    FixtureScenario("edge-cases/encrypted", "Encrypted PDF", "honest helper failure on encrypted input", _make_encrypted),
    FixtureScenario("edge-cases/signed", "Synthetic signature field", "AcroForm signature-field preservation boundary", _make_signature_field),
    FixtureScenario("edge-cases/linearized", "Linearized PDF", "linearized file read boundary", _make_linearized),
    FixtureScenario("edge-cases/very-large-50mb", "Large PDF", "generated on demand to avoid repository bloat", None, generated_on_demand=True),
]


def _round_rect(values):
    return [round(float(value), 6) for value in values]


def simplify_inspection(result):
    objects = []
    for obj in result.get("objects", []):
        simplified = {"type": obj.get("type")}
        for key in (
            "text",
            "shape",
            "imageName",
            "editableText",
            "editableShape",
            "groupedText",
            "textRebakeAvailable",
            "font",
            "fontBaseName",
            "fontResource",
            "fontIsCidfont",
            "shapeEditKind",
            "editWarning",
        ):
            if key in obj:
                simplified[key] = obj[key]
        if "rect" in obj:
            simplified["rect"] = _round_rect(obj["rect"])
        objects.append(simplified)
    return {
        "ok": True,
        "version": result.get("version"),
        "page": result.get("page"),
        "pageSize": result.get("pageSize"),
        "objectCount": len(objects),
        "objects": objects,
    }


def _write_text(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def _write_json(path, payload):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(payload, ensure_ascii=False, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def _scenario_paths(root, scenario):
    pdf_path = root / f"{scenario.scenario_id}.pdf"
    return pdf_path, pdf_path.with_suffix(".expected.json"), pdf_path.with_suffix(".scenario.md")


def _expected_for_pdf(pdf_path):
    try:
        return {"schemaVersion": 1, "inspectPage": 1, "inspection": simplify_inspection(inspect_page(pdf_path, 1, refine_with_pymupdf=False))}
    except Exception as exc:
        return {
            "schemaVersion": 1,
            "inspectPage": 1,
            "inspection": {
                "ok": False,
                "errorType": type(exc).__name__,
                "error": str(exc),
            },
        }


def generate_fixture_matrix(root="fixtures/pdfs", only=None, force=False, include_heavy=False):
    root = Path(root)
    selected = set(only or [])
    written = []
    for scenario in SCENARIOS:
        if selected and scenario.scenario_id not in selected:
            continue
        pdf_path, expected_path, scenario_path = _scenario_paths(root, scenario)
        scenario_text = (
            f"# {scenario.title}\n\n"
            f"- Fixture: `{pdf_path.name}`\n"
            f"- Scenario id: `{scenario.scenario_id}`\n"
            f"- Validates: {scenario.validates}\n"
            f"- Generated on demand: {'yes' if scenario.generated_on_demand else 'no'}\n"
        )
        _write_text(scenario_path, scenario_text)
        if scenario.generated_on_demand and not include_heavy:
            _write_json(expected_path, {"schemaVersion": 1, "generatedOnDemand": True, "reason": "heavy fixture intentionally not versioned"})
            written.extend([expected_path, scenario_path])
            continue
        if pdf_path.exists() and not force:
            expected = _expected_for_pdf(pdf_path)
            _write_json(expected_path, expected)
            written.extend([pdf_path, expected_path, scenario_path])
            continue
        pdf_path.parent.mkdir(parents=True, exist_ok=True)
        scenario.generator(pdf_path)
        _write_json(expected_path, _expected_for_pdf(pdf_path))
        written.extend([pdf_path, expected_path, scenario_path])
    return written


def validate_fixture_matrix(root="fixtures/pdfs"):
    root = Path(root)
    failures = []
    checked = 0
    for expected_path in sorted(root.rglob("*.expected.json")):
        expected = json.loads(expected_path.read_text(encoding="utf-8"))
        if expected.get("generatedOnDemand"):
            continue
        pdf_path = expected_path.with_suffix("").with_suffix(".pdf")
        if not pdf_path.is_file():
            failures.append({"fixture": str(pdf_path), "error": "missing pdf"})
            continue
        actual = _expected_for_pdf(pdf_path)
        checked += 1
        if actual.get("inspection") != expected.get("inspection"):
            failures.append({"fixture": str(pdf_path), "error": "inspection mismatch", "expected": expected.get("inspection"), "actual": actual.get("inspection")})
    return {"ok": not failures, "checked": checked, "failures": failures}


def main(argv=None):
    parser = argparse.ArgumentParser(description="Generate or validate the PDF edit fixture matrix.")
    subparsers = parser.add_subparsers(dest="command", required=True)
    generate_parser = subparsers.add_parser("generate")
    generate_parser.add_argument("--root", default="fixtures/pdfs")
    generate_parser.add_argument("--force", action="store_true")
    generate_parser.add_argument("--include-heavy", action="store_true")
    generate_parser.add_argument("--only", action="append", default=[])

    validate_parser = subparsers.add_parser("validate")
    validate_parser.add_argument("--root", default="fixtures/pdfs")

    args = parser.parse_args(argv)
    if args.command == "generate":
        written = generate_fixture_matrix(args.root, only=args.only, force=args.force, include_heavy=args.include_heavy)
        print(json.dumps({"ok": True, "written": [str(path) for path in written]}, ensure_ascii=False))
        return 0

    result = validate_fixture_matrix(args.root)
    print(json.dumps(result, ensure_ascii=False, indent=2))
    return 0 if result["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
