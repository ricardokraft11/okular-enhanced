# SPDX-License-Identifier: GPL-2.0-or-later
"""Lossless image clipping and quarter turns in visual page coordinates."""
import math
import pikepdf
from ..util.coords import normalized_point_to_pdf, normalized_rect_to_pdf
from ..util.ctm import matrix_transform_point, matrix_inverse
from ..util.resources import page_resource
from ..inspect.state import inspection_state_at_operation
from .deletes import validate_original_delete
from .instructions import content_instruction


def image_transform(operation):
    crop = operation.get('imageCrop', [0, 0, 1, 1])
    if not isinstance(crop, (list, tuple)) or len(crop) != 4:
        raise ValueError('imageCrop must be [left, top, right, bottom]')
    l, t, r, b = map(float, crop)
    if not (0 <= l < r <= 1 and 0 <= t < b <= 1):
        raise ValueError('imageCrop must be a non-empty normalized rectangle')
    rotation = float(operation.get('rotation', 0))
    if not math.isfinite(rotation) or rotation % 90 != 0:
        raise ValueError('image rotation must be a multiple of 90 degrees')
    return (l, t, r, b), int(rotation) % 360


def image_matrix(page, operation, source_points=None):
    crop, rotation = image_transform(operation)
    normalized_rect_to_pdf(page, operation['rect'], operation)  # Validate before mapping.
    l, t, r, b = crop
    left, top, right, bottom = operation['rect']
    def map_point(point):
        x, y = (point[0] - l) / (r - l), (point[1] - t) / (b - t)
        if rotation == 90:
            x, y = 1-y, x
        elif rotation == 180:
            x, y = 1-x, 1-y
        elif rotation == 270:
            x, y = y, 1-x
        # Cropping deliberately maps some image corners outside the page.
        # Interpolate from validated target corners rather than clamping them.
        p0 = normalized_point_to_pdf(page, [left, top], operation)
        px = normalized_point_to_pdf(page, [right, top], operation)
        py = normalized_point_to_pdf(page, [left, bottom], operation)
        return (p0[0] + x*(px[0]-p0[0]) + y*(py[0]-p0[0]), p0[1] + x*(px[1]-p0[1]) + y*(py[1]-p0[1]))
    # PDF image unit coordinates have their origin at the bottom left.
    p0, px, py = map(map_point, source_points or [(0, 1), (1, 1), (0, 0)])
    return (px[0]-p0[0], px[1]-p0[1], py[0]-p0[0], py[1]-p0[1], *p0)


def image_edit_wrapper(instructions, target):
    start = target - 7
    if start < 0 or target + 2 >= len(instructions):
        return None
    block = instructions[start:target+3]
    if [str(i.operator) for i in block] != ['BDC', 'q', 'cm', 're', 'W', 'n', 'cm', 'Do', 'Q', 'EMC']:
        return None
    operands = block[0].operands
    if len(operands) != 2 or str(operands[0]) != '/OkularImageEdit':
        return None
    bbox = list(operands[1].get('/BBox', []))
    if len(bbox) != 4 or list(block[3].operands) != bbox:
        raise ValueError('invalid Okular image edit clipping metadata')
    return start, target+2, tuple(map(float, bbox))


def validate_original_image_edit(page, instructions, operation):
    start, end, _ = validate_original_delete(page, instructions, dict(operation, originalType='image'))
    instruction = instructions[start]
    if len(instruction.operands) != 1:
        raise ValueError('invalid image Do operands')
    image = page_resource(page, '/XObject', str(instruction.operands[0]))
    if image is None or image.get('/Subtype') != pikepdf.Name('/Image'):
        raise ValueError('target is not an image XObject')
    state = inspection_state_at_operation(instructions, start)
    wrapper = image_edit_wrapper(instructions, start)
    baseline = inspection_state_at_operation(instructions, wrapper[0]) if wrapper else state
    if baseline.get('imageClipActive'):
        raise ValueError('image transformation with an existing clipping path is not supported')
    ctm = state['ctm']
    origin = normalized_point_to_pdf(page, [0, 0], operation)
    vx = normalized_point_to_pdf(page, [1, 0], operation)
    vy = normalized_point_to_pdf(page, [0, 1], operation)
    visual_inverse = matrix_inverse((vx[0]-origin[0], vx[1]-origin[1], vy[0]-origin[0], vy[1]-origin[1], *origin))
    points = [matrix_transform_point(visual_inverse, *matrix_transform_point(ctm, x, y)) for x, y in [(0, 0), (1, 0), (0, 1), (1, 1)]]
    l, t = min(p[0] for p in points), min(p[1] for p in points)
    r, b = max(p[0] for p in points), max(p[1] for p in points)
    if wrapper:
        x, y, w, h = wrapper[2]
        corners = [matrix_transform_point(visual_inverse, px, py) for px, py in [(x, y), (x+w, y), (x, y+h), (x+w, y+h)]]
        l, t = min(p[0] for p in corners), min(p[1] for p in corners)
        r, b = max(p[0] for p in corners), max(p[1] for p in corners)
        start, end = wrapper[:2]
    if r <= l or b <= t:
        raise ValueError('image has empty visual bounds')
    old_rect = operation.get('oldRect')
    if old_rect is not None and (len(old_rect) != 4 or any(abs(float(a)-v) > 1e-4 for a, v in zip(old_rect, [l, t, r, b]))):
        raise ValueError('original image bounds are stale')
    source = [((x-l)/(r-l), (y-t)/(b-t)) for x, y in points[:3]]
    matrix = image_matrix(page, operation, source)
    clip = normalized_rect_to_pdf(page, operation['rect'], operation)
    return start, end, [content_instruction('BDC', [pikepdf.Name('/OkularImageEdit'), pikepdf.Dictionary({'/BBox': pikepdf.Array(clip)})]), content_instruction('q'), content_instruction('cm', matrix_inverse(baseline['ctm'])), content_instruction('re', clip), content_instruction('W'), content_instruction('n'), content_instruction('cm', matrix), instruction, content_instruction('Q'), content_instruction('EMC')]
