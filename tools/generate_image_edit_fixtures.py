#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate reproducible image-edit examples and inspection expectations."""
import json
from pathlib import Path
from PIL import Image, ImageDraw
from reportlab.pdfgen import canvas
from reportlab.lib.utils import ImageReader
from okular_pdf_edit_pkg.apply.pipeline import apply_operations
from okular_pdf_edit_pkg.inspect.page import inspect_page
from okular_pdf_edit_pkg.qa.fixture_matrix import _expected_for_pdf


def generate(destination):
    destination.mkdir(parents=True, exist_ok=True)
    image = Image.new('RGBA', (400, 240), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    draw.rectangle((0, 0, 199, 119), fill=(26, 120, 170, 255))
    draw.rectangle((200, 0, 399, 119), fill=(210, 80, 35, 255))
    draw.rectangle((0, 120, 199, 239), fill=(240, 190, 40, 255))
    draw.ellipse((210, 130, 389, 229), fill=(100, 190, 120, 128))
    for name, crop, rotation, rect in (
        ('images-cropped', [.5, 0, 1, 1], 0, [.5, .25, .75, .49]),
        ('images-rotated', [0, 0, 1, 1], 90, [.25, .25, .55, .65]),
    ):
        path = destination / (name + '.pdf')
        c = canvas.Canvas(str(path), pagesize=(400, 500), invariant=1)
        c.drawString(35, 455, 'Okular: lossless image editing')
        c.drawImage(ImageReader(image), 100, 255, 200, 120, mask='auto')
        c.drawString(35, 70, 'Searchable text preserved; crop is not redaction.')
        c.showPage()
        c.drawString(35, 455, 'Untouched second page')
        c.save()
        obj = next(o for o in inspect_page(path, 1)['objects'] if o['type'] == 'image')
        operation = dict(obj, type='editOriginalImage', page=1, oldRect=obj['rect'], imageCrop=crop, rotation=rotation, rect=rect)
        operation.pop('previewImage', None)
        apply_operations(path, {'operations':[operation]})
        expected = _expected_for_pdf(path)
        expected.update({'scenario': name, 'operation': operation, 'expectedPageCount':2, 'expectedImageRect':rect, 'nativeImagePreserved': True})
        path.with_suffix('.expected.json').write_text(json.dumps(expected, indent=2)+'\n')


if __name__ == '__main__':
    generate(Path(__file__).resolve().parent.parent / 'fixtures/pdfs/objects')
