#!/usr/bin/python3.14
"""Migration script for tools/okular-pdf-edit -> tools/okular_pdf_edit_pkg/

Reads the monolithic helper, splits it into modules according to an explicit
function-to-module mapping, writes the package files with proper imports,
and rewrites the entry script to be a thin shim.

The mapping is hard-coded here (audit-friendly). Re-run after any change to
the monolith to regenerate the package.
"""

import ast
from pathlib import Path

_THIS = Path(__file__).resolve()
ROOT = _THIS.parent.parent  # tools/<this> -> tools/.. = repo root
SRC = ROOT / "tools" / "okular-pdf-edit"
PKG = ROOT / "tools" / "okular_pdf_edit_pkg"

# Mapping: function name -> module relative to PKG (without .py).
# Constants/imports at top of source go to dedicated modules, see ASSEMBLY below.
FUNCTION_MODULE_MAP = {
    # util/format.py
    "format_number": "util.format",
    "parse_color": "util.format",
    "color_operator": "util.format",
    "color_to_hex": "util.format",
    "json_number": "util.format",
    "pdf_literal": "util.format",
    # util/resources.py
    "ensure_dictionary": "util.resources",
    "ensure_page_resources": "util.resources",
    "pdf_name_fragment": "util.resources",
    "ensure_opacity_resource": "util.resources",
    "page_resource": "util.resources",
    # util/ctm.py
    "matrix_multiply": "util.ctm",
    "matrix_transform_point": "util.ctm",
    "matrix_transform_vector": "util.ctm",
    "matrix_scale_hint": "util.ctm",
    "matrix_inverse": "util.ctm",
    "matrix_to_json": "util.ctm",
    "matrices_close": "util.ctm",
    "axis_aligned_ctm": "util.ctm",
    "is_identity_matrix": "util.ctm",
    "page_end_ctm": "util.ctm",
    # util/pdf_state.py
    "page_content_streams": "util.pdf_state",
    "page_content_instruction_slices": "util.pdf_state",
    "replace_page_content_stream": "util.pdf_state",
    "neutralize_inherited_ctm": "util.pdf_state",
    # util/coords.py
    "page_box": "util.coords",
    "operation_rotation": "util.coords",
    "normalized_visual_point_to_pdf": "util.coords",
    "normalized_rect_to_pdf": "util.coords",
    "normalized_point_to_pdf": "util.coords",
    "pdf_point_to_normalized_visual": "util.coords",
    "bounding_rect": "util.coords",
    "rects_close": "util.coords",
    "inflate_rect": "util.coords",
    "pdf_rect_to_normalized_rect": "util.coords",
    "pdf_rect_to_json": "util.coords",
    "visual_page_size": "util.coords",
    "transformed_rect_points": "util.coords",
    # util/text_metrics.py
    "approximate_text_width": "util.text_metrics",
    "visual_text_ascent_ratio": "util.text_metrics",
    "visual_text_padding": "util.text_metrics",
    "visual_text_rect_width": "util.text_metrics",
    "wrap_text_line_to_width": "util.text_metrics",
    "wrap_text_to_visual_rect": "util.text_metrics",
    "clip_text_lines_to_visual_rect": "util.text_metrics",
    "visual_text_matrix": "util.text_metrics",
    # fonts/overlay_fonts.py
    "standard_font_for_operation": "fonts.overlay_fonts",
    "ensure_standard_font_resource": "fonts.overlay_fonts",
    "style_for_operation": "fonts.overlay_fonts",
    "normalized_font_weight": "fonts.overlay_fonts",
    "fontconfig_pattern": "fonts.overlay_fonts",
    "resolve_system_font_path": "fonts.overlay_fonts",
    "scaled_font_metric": "fonts.overlay_fonts",
    "font_bbox": "fonts.overlay_fonts",
    "font_flags": "fonts.overlay_fonts",
    "font_weight_class": "fonts.overlay_fonts",
    "save_font_bytes": "fonts.overlay_fonts",
    "embedded_font_resource": "fonts.overlay_fonts",
    "ensure_font_resource": "fonts.overlay_fonts",
    # fonts/unicode_cmap.py
    "used_codepoints": "fonts.unicode_cmap",
    "to_unicode_hex": "fonts.unicode_cmap",
    "to_unicode_cmap": "fonts.unicode_cmap",
    # inspect/state.py
    "default_inspection_state": "inspect.state",
    "copy_inspection_state": "inspect.state",
    "move_text_line": "inspect.state",
    "update_inspection_state_from_instruction": "inspect.state",
    "inspection_state_at_operation": "inspect.state",
    # inspect/operands.py
    "operand_name": "inspect.operands",
    "operand_text": "inspect.operands",
    "text_from_show_operands": "inspect.operands",
    "operand_is_text_string": "inspect.operands",
    "text_show_operands_are_simple": "inspect.operands",
    "text_show_encoded_text": "inspect.operands",
    # inspect/editability.py
    "font_display_name": "inspect.editability",
    "base14_font_name": "inspect.editability",
    "inspect_text_editability": "inspect.editability",
    # inspect/helpers.py
    "warn_once": "inspect.helpers",
    "add_inspected_object": "inspect.helpers",
    "pdf_rect_from_payload": "inspect.helpers",
    "union_pdf_rects": "inspect.helpers",
    "json_matrix_close": "inspect.helpers",
    # inspect/text_objects.py
    "inspect_text_objects_can_group": "inspect.text_objects",
    "merge_inspected_text_group": "inspect.text_objects",
    "group_inspected_text_objects": "inspect.text_objects",
    "inspected_text_object": "inspect.text_objects",
    # inspect/paths.py
    "path_paint_flags": "inspect.paths",
    "path_operation_indexes": "inspect.paths",
    "shape_editability_payload": "inspect.paths",
    "ellipse_rect_from_helper_path": "inspect.paths",
    "inspect_painted_path": "inspect.paths",
    # inspect/xobjects.py
    "inspect_xobject": "inspect.xobjects",
    # inspect/preview.py
    "render_preview_page": "inspect.preview",
    "crop_preview_image": "inspect.preview",
    "add_preview_images_to_objects": "inspect.preview",
    # inspect/pymupdf_refine.py
    "_pymupdf_open_page": "inspect.pymupdf_refine",
    "_normalize_obj_pdf_rect": "inspect.pymupdf_refine",
    "_rect_overlap_ratio": "inspect.pymupdf_refine",
    "refine_groups_with_pymupdf": "inspect.pymupdf_refine",
    # inspect/page.py
    "inspect_page": "inspect.page",
    # ocr/fallback.py
    "page_has_only_images": "ocr.fallback",
    "run_ocrmypdf_to_temp": "ocr.fallback",
    "reinspect_with_ocr_layer": "ocr.fallback",
    # apply/io.py
    "load_operations": "apply.io",
    "load_operation": "apply.io",
    "assert_writable_target": "apply.io",
    # apply/instructions.py
    "content_instruction": "apply.instructions",
    "replacement_text_instruction": "apply.instructions",
    # apply/text_native.py
    "ensure_simple_text_encoding": "apply.text_native",
    "moved_text_matrix": "apply.text_native",
    "validate_original_text_edit": "apply.text_native",
    # apply/shapes.py
    "shape_paint_operator": "apply.shapes",
    "local_rect_from_pdf_rect": "apply.shapes",
    "rectangle_pdf_rect_from_instruction": "apply.shapes",
    "ellipse_path_from_instructions": "apply.shapes",
    "shape_replacement_instructions": "apply.shapes",
    "validate_original_shape_edit": "apply.shapes",
    # apply/deletes.py
    "validate_original_delete": "apply.deletes",
    # apply/visual_fallback.py
    "normalized_visual_rect_from_operation": "apply.visual_fallback",
    "render_visual_crop": "apply.visual_fallback",
    "visual_original_operation_streams": "apply.visual_fallback",
    # apply/overlay_streams.py
    "text_decoration_stream": "apply.overlay_streams",
    "text_stream": "apply.overlay_streams",
    "rectangle_stream": "apply.overlay_streams",
    "ellipse_stream": "apply.overlay_streams",
    "line_stream": "apply.overlay_streams",
    "image_stream": "apply.overlay_streams",
    "operation_stream": "apply.overlay_streams",
    # apply/pipeline.py
    "apply_original_edits": "apply.pipeline",
    "apply_operations": "apply.pipeline",
    "apply_operation": "apply.pipeline",
    # cli.py
    "main": "cli",
}


# Per-module imports. Each tuple is (import_statement, comment_optional).
# These are determined by hand based on what each module's functions need.
MODULE_IMPORTS = {
    "constants": [
        "import pikepdf",
    ],
    "optional_deps": [
        "try:",
        "    from fontTools.ttLib import TTFont",
        "except ImportError:",
        "    TTFont = None",
        "",
        "try:",
        "    import fitz as pymupdf",
        "except ImportError:",
        "    pymupdf = None",
        "",
        "try:",
        "    import ocrmypdf",
        "except ImportError:",
        "    ocrmypdf = None",
    ],
    "util.format": [],
    "util.resources": [
        "import pikepdf",
    ],
    "util.ctm": [
        "import math",
        "import pikepdf",
        "from .format import json_number",
    ],
    "util.pdf_state": [
        "import pikepdf",
        "from .ctm import is_identity_matrix, matrix_inverse, page_end_ctm",
        "from .format import format_number",
    ],
    "util.coords": [
        "from .ctm import matrix_transform_point",
        "from .format import json_number",
    ],
    "util.text_metrics": [
        "import math",
        "from .coords import normalized_visual_point_to_pdf, operation_rotation, page_box, visual_page_size",
        "from .format import format_number, json_number",
    ],
    "fonts.overlay_fonts": [
        "import hashlib",
        "import io",
        "import shutil",
        "import subprocess",
        "import tempfile",
        "from pathlib import Path",
        "import pikepdf",
        "from .. import optional_deps",
        "from ..constants import PDF_FONT_VARIANTS",
        "from ..util.format import format_number, pdf_literal",
        "from ..util.resources import ensure_dictionary, ensure_page_resources, pdf_name_fragment",
        "from ..util.text_metrics import approximate_text_width",
        "from .unicode_cmap import to_unicode_cmap, used_codepoints",
    ],
    "fonts.unicode_cmap": [],
    "inspect.state": [
        "from ..util.ctm import matrix_multiply",
        "from ..util.format import color_to_hex",
        "from ..util.text_metrics import approximate_text_width",
        "from .operands import operand_name, text_from_show_operands",
    ],
    "inspect.operands": [
        "import pikepdf",
    ],
    "inspect.editability": [
        "import pikepdf",
        "from ..constants import BASE14_TEXT_FONTS",
        "from ..util.resources import page_resource",
        "from .operands import text_show_operands_are_simple, text_show_encoded_text",
    ],
    "inspect.helpers": [
        "from ..util.coords import pdf_rect_to_json, pdf_rect_to_normalized_rect",
    ],
    "inspect.text_objects": [
        "import math",
        "from ..constants import ELLIPSE_KAPPA",
        "from ..util.coords import bounding_rect, pdf_rect_to_json, pdf_rect_to_normalized_rect",
        "from ..util.ctm import matrix_multiply, matrix_to_json, matrix_transform_point",
        "from ..util.format import json_number",
        "from ..util.text_metrics import approximate_text_width",
        "from .editability import font_display_name, inspect_text_editability",
        "from .helpers import add_inspected_object, json_matrix_close, pdf_rect_from_payload, union_pdf_rects",
        "from .operands import text_from_show_operands, text_show_encoded_text",
    ],
    "inspect.paths": [
        "import math",
        "from ..constants import ELLIPSE_KAPPA, PAINT_OPERATORS",
        "from ..util.coords import bounding_rect, inflate_rect, pdf_rect_to_normalized_rect, rects_close, transformed_rect_points",
        "from ..util.ctm import axis_aligned_ctm, matrix_scale_hint, matrix_to_json",
        "from ..util.format import json_number",
        "from .helpers import add_inspected_object, warn_once",
    ],
    "inspect.xobjects": [
        "import pikepdf",
        "from ..util.coords import bounding_rect",
        "from ..util.ctm import matrix_transform_point",
        "from ..util.resources import page_resource",
        "from .helpers import add_inspected_object, warn_once",
    ],
    "inspect.preview": [
        "import base64",
        "import io",
        "import math",
        "import shutil",
        "import subprocess",
        "import tempfile",
        "from pathlib import Path",
        "from PIL import Image",
        "from .helpers import warn_once",
    ],
    "inspect.pymupdf_refine": [
        "import pikepdf",
        "from .. import optional_deps",
        "from .helpers import warn_once",
        "from .text_objects import merge_inspected_text_group",
    ],
    "inspect.page": [
        "from pathlib import Path",
        "import pikepdf",
        "from .. import optional_deps",
        "from ..constants import PAINT_OPERATORS",
        "from ..util.coords import operation_rotation, visual_page_size",
        "from ..util.ctm import matrix_multiply, matrix_transform_point",
        "from ..util.format import color_to_hex, json_number",
        "from ..util.resources import page_resource",
        "from .editability import inspect_text_editability",
        "from .helpers import add_inspected_object, warn_once",
        "from .operands import operand_name, text_from_show_operands, text_show_operands_are_simple",
        "from .paths import inspect_painted_path",
        "from .preview import add_preview_images_to_objects",
        "from .pymupdf_refine import refine_groups_with_pymupdf",
        "from .state import copy_inspection_state, default_inspection_state, move_text_line",
        "from .text_objects import group_inspected_text_objects, inspected_text_object",
        "from .xobjects import inspect_xobject",
        "from ..ocr.fallback import page_has_only_images, reinspect_with_ocr_layer",
    ],
    "ocr.fallback": [
        "import shutil",
        "import tempfile",
        "from pathlib import Path",
        "from .. import optional_deps",
        "from ..inspect.helpers import warn_once",
    ],
    "apply.io": [
        "import json",
        "import os",
        "from pathlib import Path",
    ],
    "apply.instructions": [
        "import pikepdf",
        "from ..util.format import format_number",
        "from ..inspect.operands import text_from_show_operands",
    ],
    "apply.text_native": [
        "import pikepdf",
        "from ..inspect.editability import inspect_text_editability",
        "from ..inspect.operands import text_from_show_operands",
        "from ..inspect.state import inspection_state_at_operation",
        "from ..util.coords import normalized_rect_to_pdf",
        "from ..util.ctm import matrix_inverse, matrix_transform_vector",
        "from ..util.format import json_number",
        "from .instructions import content_instruction, replacement_text_instruction",
    ],
    "apply.shapes": [
        "import math",
        "import pikepdf",
        "from ..constants import ELLIPSE_KAPPA, PAINT_OPERATORS",
        "from ..inspect.editability import inspect_text_editability",
        "from ..inspect.operands import text_from_show_operands",
        "from ..inspect.paths import ellipse_rect_from_helper_path, path_paint_flags",
        "from ..inspect.state import inspection_state_at_operation",
        "from ..util.coords import bounding_rect, normalized_rect_to_pdf, rects_close, transformed_rect_points",
        "from ..util.ctm import axis_aligned_ctm, matrices_close, matrix_inverse, matrix_to_json, matrix_transform_point",
        "from ..util.format import format_number, json_number, parse_color",
        "from .instructions import content_instruction",
    ],
    "apply.deletes": [
        "import pikepdf",
        "from ..constants import PAINT_OPERATORS",
        "from ..inspect.editability import inspect_text_editability",
        "from ..inspect.operands import operand_name, text_from_show_operands",
        "from ..inspect.state import inspection_state_at_operation",
        "from .text_native import validate_original_text_edit",
    ],
    "apply.visual_fallback": [
        "import hashlib",
        "import json",
        "import math",
        "import shutil",
        "import subprocess",
        "from pathlib import Path",
        "from PIL import Image",
        "import pikepdf",
        "from ..util.coords import normalized_rect_to_pdf, page_box, visual_page_size",
        "from ..util.ctm import matrices_close",
        "from ..util.format import format_number",
        "from ..util.resources import ensure_opacity_resource",
        "from .overlay_streams import operation_stream",
    ],
    "apply.overlay_streams": [
        "import io",
        "from pathlib import Path",
        "import pikepdf",
        "from PIL import Image",
        "from ..constants import ELLIPSE_KAPPA",
        "from ..fonts.overlay_fonts import ensure_font_resource",
        "from ..fonts.unicode_cmap import used_codepoints",
        "from ..util.coords import normalized_point_to_pdf, normalized_rect_to_pdf",
        "from ..util.ctm import matrix_to_json",
        "from ..util.format import color_operator, format_number, json_number, pdf_literal",
        "from ..util.resources import ensure_dictionary, ensure_opacity_resource, ensure_page_resources",
        "from ..util.text_metrics import (",
        "    clip_text_lines_to_visual_rect,",
        "    visual_text_matrix,",
        "    visual_text_padding,",
        "    visual_text_rect_width,",
        "    wrap_text_to_visual_rect,",
        ")",
    ],
    "apply.pipeline": [
        "import os",
        "import shutil",
        "import tempfile",
        "from pathlib import Path",
        "import pikepdf",
        "from ..util.pdf_state import (",
        "    neutralize_inherited_ctm,",
        "    page_content_instruction_slices,",
        "    replace_page_content_stream,",
        ")",
        "from .deletes import validate_original_delete",
        "from .io import assert_writable_target, load_operation, load_operations",
        "from .overlay_streams import operation_stream",
        "from .shapes import validate_original_shape_edit",
        "from .text_native import validate_original_text_edit",
        "from .visual_fallback import visual_original_operation_streams",
    ],
    "cli": [
        "import argparse",
        "import json",
        "import sys",
        "from .apply.pipeline import apply_operation, apply_operations",
        "from .inspect.page import inspect_page",
    ],
}


# Constants defined at module level (lines 37-74 of source).
CONSTANTS_LINES = (37, 74)


def parse_source():
    text = SRC.read_text()
    tree = ast.parse(text)
    lines = text.splitlines()
    func_ranges = {}
    for node in ast.walk(tree):
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef)):
            start = node.lineno
            end = node.end_lineno
            func_ranges[node.name] = (start, end)
    return text, lines, func_ranges


def slice_lines(lines, start_1based, end_1based):
    return "\n".join(lines[start_1based - 1:end_1based])


def write_module(rel_path: str, body: str):
    target = PKG / (rel_path.replace(".", "/") + ".py")
    target.parent.mkdir(parents=True, exist_ok=True)
    header = '"""Module generated by tools/migrate_helper.py — manual edits welcome but mind the layout."""\n\n'
    target.write_text(header + body + "\n")
    print(f"  wrote {target.relative_to(ROOT)}  ({len(body)} chars)")


import re


# Modules where bare references to optional deps must be qualified.
# Without this, `pymupdf` and `ocrmypdf` resolve to the original
# script-level globals which don't exist in the package modules.
_OPTIONAL_DEPS_REWRITES = {
    "inspect.pymupdf_refine": [(r"\bpymupdf\b", "optional_deps.pymupdf")],
    "inspect.page": [
        (r"\bpymupdf is\b", "optional_deps.pymupdf is"),
        (r"\bocrmypdf is\b", "optional_deps.ocrmypdf is"),
    ],
    "fonts.overlay_fonts": [
        # `from optional_deps import TTFont` would defeat lazy loading.
        # Rewrite bare `TTFont` references to `optional_deps.TTFont` and
        # rely on `from .. import optional_deps` at the top of the module.
        (r"\bTTFont\b", "optional_deps.TTFont"),
    ],
    "ocr.fallback": [
        (r"\bocrmypdf\b", "optional_deps.ocrmypdf"),
        # Break circular import okular_pdf_edit_pkg.inspect.page <-> ocr.fallback
        # by lazily importing inspect_page inside the function body.
        (
            r"def reinspect_with_ocr_layer\((pdf_path, page_number, original_objects, warnings, seen_warnings)\):\n",
            "def reinspect_with_ocr_layer(\\1):\n"
            "    from ..inspect.page import inspect_page\n",
        ),
    ],
}


def apply_optional_deps_rewrites(module: str, body: str) -> str:
    """Rewrite bare references to optional deps to `optional_deps.X`.

    Skips identifiers that already have `optional_deps.` prefix.
    """
    rewrites = _OPTIONAL_DEPS_REWRITES.get(module)
    if not rewrites:
        return body
    out = body
    for pattern, replacement in rewrites:
        # Avoid double-prefixing: skip occurrences already preceded by
        # "optional_deps.".
        out = re.sub(
            r"(?<!optional_deps\.)" + pattern,
            replacement,
            out,
        )
    return out


def render_module(module: str, function_bodies: dict[str, str]) -> str:
    """Render a module: imports + function bodies."""
    parts = []
    imports = MODULE_IMPORTS.get(module, [])
    if imports:
        parts.append("\n".join(imports))
        parts.append("")
    for name, body in function_bodies.items():
        parts.append(apply_optional_deps_rewrites(module, body))
        parts.append("")
    return "\n".join(parts)


def main():
    text, lines, func_ranges = parse_source()
    print(f"Parsed {len(lines)} lines, {len(func_ranges)} top-level functions")

    # Sanity: every mapped function exists in source
    missing = [name for name in FUNCTION_MODULE_MAP if name not in func_ranges]
    if missing:
        print(f"ERROR: mapped functions not found in source: {missing}")
        return 1

    # Sanity: every source function is mapped
    extra = [name for name in func_ranges if name not in FUNCTION_MODULE_MAP]
    if extra:
        print(f"WARNING: source functions not mapped: {extra}")

    # Group functions by module
    by_module: dict[str, dict[str, str]] = {}
    for name, module in FUNCTION_MODULE_MAP.items():
        start, end = func_ranges[name]
        body = slice_lines(lines, start, end)
        by_module.setdefault(module, {})[name] = body

    # Write package init
    pkg_init = PKG / "__init__.py"
    pkg_init.parent.mkdir(parents=True, exist_ok=True)
    pkg_init.write_text(
        '"""okular_pdf_edit_pkg — extracted from monolithic tools/okular-pdf-edit (2026-05-08).\n'
        '\n'
        'Public API kept stable for tests via legacy.py.\n'
        '"""\n'
    )

    # Write subpackage __init__.py files
    for sub in ("util", "fonts", "inspect", "ocr", "apply"):
        (PKG / sub / "__init__.py").write_text(f'"""{sub} subpackage."""\n')

    # Write constants.py
    constants_body = slice_lines(lines, *CONSTANTS_LINES)
    write_module("constants", "\n".join(MODULE_IMPORTS["constants"]) + "\n\n" + constants_body)

    # Write optional_deps.py
    write_module("optional_deps", "\n".join(MODULE_IMPORTS["optional_deps"]))

    # Write each function-bearing module
    for module, funcs in sorted(by_module.items()):
        write_module(module, render_module(module, funcs))

    # Write legacy.py — re-exports flat namespace for backwards compat.
    # Optional deps (TTFont, pymupdf, ocrmypdf) are NOT re-exported here
    # because eager access would defeat the lazy loading in optional_deps.
    legacy_lines = [
        '"""Legacy flat namespace re-exporting all public names from the package.',
        "",
        "Used by tests that load the entry script via SourceFileLoader and access",
        "functions as `helper.foo`. New code should import from the proper",
        "submodules directly.",
        '"""',
        "",
        "from .constants import BASE14_TEXT_FONTS, ELLIPSE_KAPPA, PAINT_OPERATORS, PDF_FONT_VARIANTS",
        "from . import optional_deps  # noqa: F401  (exposed for tests)",
        "",
        "# Note: TTFont, pymupdf, and ocrmypdf are NOT eagerly imported here because",
        "# loading them costs hundreds of ms each. Tests that need to introspect",
        "# availability or mock them do so via `okular_pdf_edit_pkg.optional_deps`",
        "# directly. Setting `helper.pymupdf = None` (entry-script namespace) does",
        "# NOT propagate to function bodies — patch `optional_deps.pymupdf` instead.",
        "",
    ]
    # Re-export every mapped function under its bare name
    for module, funcs in sorted(by_module.items()):
        names = sorted(funcs.keys())
        legacy_lines.append(f"from .{module} import {', '.join(names)}")
    (PKG / "legacy.py").write_text("\n".join(legacy_lines) + "\n")
    print(f"  wrote {(PKG / 'legacy.py').relative_to(ROOT)}")

    print("Done.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
