"""Legacy flat namespace re-exporting all public names from the package.

Used by tests that load the entry script via SourceFileLoader and access
functions as `helper.foo`. New code should import from the proper
submodules directly.
"""

from .constants import BASE14_TEXT_FONTS, ELLIPSE_KAPPA, PAINT_OPERATORS, PDF_FONT_VARIANTS
from . import optional_deps  # noqa: F401  (exposed for tests)

# Note: TTFont, pymupdf, and ocrmypdf are NOT eagerly imported here because
# loading them costs hundreds of ms each. Tests that need to introspect
# availability or mock them do so via `okular_pdf_edit_pkg.optional_deps`
# directly. Setting `helper.pymupdf = None` (entry-script namespace) does
# NOT propagate to function bodies — patch `optional_deps.pymupdf` instead.

from .apply.deletes import validate_original_delete
from .apply.instructions import content_instruction, replacement_text_instruction
from .apply.io import assert_writable_target, load_operation, load_operations
from .apply.overlay_streams import ellipse_stream, image_stream, line_stream, operation_stream, rectangle_stream, text_decoration_stream, text_stream
from .apply.pipeline import apply_operation, apply_operations, apply_original_edits
from .apply.shapes import ellipse_path_from_instructions, local_rect_from_pdf_rect, rectangle_pdf_rect_from_instruction, shape_paint_operator, shape_replacement_instructions, validate_original_shape_edit
from .apply.text_native import ensure_simple_text_encoding, moved_text_matrix, validate_original_text_edit
from .apply.visual_fallback import normalized_visual_rect_from_operation, render_visual_crop, visual_original_operation_streams
from .cli import main
from .fonts.overlay_fonts import embedded_font_resource, ensure_font_resource, ensure_standard_font_resource, font_bbox, font_flags, font_weight_class, fontconfig_pattern, normalized_font_weight, resolve_system_font_path, save_font_bytes, scaled_font_metric, standard_font_for_operation, style_for_operation
from .fonts.unicode_cmap import to_unicode_cmap, to_unicode_hex, used_codepoints
from .inspect.editability import base14_font_name, font_display_name, inspect_text_editability
from .inspect.helpers import add_inspected_object, json_matrix_close, pdf_rect_from_payload, union_pdf_rects, warn_once
from .inspect.operands import operand_is_text_string, operand_name, operand_text, text_from_show_operands, text_show_encoded_text, text_show_operands_are_simple
from .inspect.page import inspect_page
from .inspect.paths import ellipse_rect_from_helper_path, inspect_painted_path, path_operation_indexes, path_paint_flags, shape_editability_payload
from .inspect.preview import add_preview_images_to_objects, crop_preview_image, render_preview_page
from .inspect.pymupdf_refine import _normalize_obj_pdf_rect, _pymupdf_open_page, _rect_overlap_ratio, refine_groups_with_pymupdf
from .inspect.state import copy_inspection_state, default_inspection_state, inspection_state_at_operation, move_text_line, update_inspection_state_from_instruction
from .inspect.text_objects import group_inspected_text_objects, inspect_text_objects_can_group, inspected_text_object, merge_inspected_text_group
from .inspect.xobjects import inspect_xobject
from .ocr.fallback import page_has_only_images, reinspect_with_ocr_layer, run_ocrmypdf_to_temp
from .util.coords import bounding_rect, inflate_rect, normalized_point_to_pdf, normalized_rect_to_pdf, normalized_visual_point_to_pdf, operation_rotation, page_box, pdf_point_to_normalized_visual, pdf_rect_to_json, pdf_rect_to_normalized_rect, rects_close, transformed_rect_points, visual_page_size
from .util.ctm import axis_aligned_ctm, is_identity_matrix, matrices_close, matrix_inverse, matrix_multiply, matrix_scale_hint, matrix_to_json, matrix_transform_point, matrix_transform_vector, page_end_ctm
from .util.format import color_operator, color_to_hex, format_number, json_number, parse_color, pdf_literal
from .util.pdf_state import neutralize_inherited_ctm, page_content_instruction_slices, page_content_streams, replace_page_content_stream
from .util.resources import ensure_dictionary, ensure_opacity_resource, ensure_page_resources, page_resource, pdf_name_fragment
from .util.text_metrics import approximate_text_width, clip_text_lines_to_visual_rect, visual_text_ascent_ratio, visual_text_matrix, visual_text_padding, visual_text_rect_width, wrap_text_line_to_width, wrap_text_to_visual_rect
