#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Image edits: independent rendered references and native-resource invariants."""
import tempfile
import unittest
from pathlib import Path

import pikepdf
from PIL import Image
from reportlab.pdfgen import canvas
from reportlab.lib.utils import ImageReader

from okular_pdf_edit_pkg.apply.pipeline import apply_operations
from okular_pdf_edit_pkg.inspect.page import inspect_page
from okular_pdf_edit_pkg.qa.render_diff import compare_pdfs, render_pdf_pages
from okular_pdf_edit_pkg.qa.pdf_assert import assert_pdf_integrity, assert_text_searchable


class PdfImagesTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.image = Image.new('RGBA', (80, 60), (255, 0, 0, 255))
        self.image.paste((0, 255, 0, 128), (40, 0, 80, 30))
        self.image.paste((0, 0, 255, 0), (0, 30, 40, 60))
        self.image.paste((255, 255, 0, 255), (40, 30, 80, 60))
        self.path = self.root / 'source.png'
        self.image.save(self.path)

    def make_pdf(self, name, image=None, rect=(40, 120, 80, 60)):
        path = self.root / name
        c = canvas.Canvas(str(path), pagesize=(200, 300), invariant=1)
        c.setFillColorRGB(.2, .4, .6)
        c.rect(0, 0, 200, 300, fill=1, stroke=0)
        c.drawString(10, 280, 'Preserved text')
        if image is not None:
            c.drawImage(ImageReader(image), *rect, mask='auto')
        c.showPage()
        c.drawString(10, 280, 'Untouched page')
        c.save()
        return path

    def assert_render(self, expected, actual):
        result = compare_pdfs(expected, actual, tolerance=.003, dpi=144, channel_threshold=3)
        self.assertTrue(result['ok'], result)
        assert_pdf_integrity(actual)
        assert_text_searchable(actual, 'Preserved text')
        assert_text_searchable(actual, 'Untouched page')

    def test_overlay_preserves_alpha(self):
        actual = self.make_pdf('actual.pdf')
        expected = self.make_pdf('expected.pdf', self.image)
        apply_operations(actual, {'operations': [{'type': 'image', 'page': 1, 'path': str(self.path), 'rect': [.2, .4, .6, .6]}]})
        self.assert_render(expected, actual)

    def test_overlay_crop_then_clockwise_rotation(self):
        actual = self.make_pdf('actual.pdf')
        expected = self.make_pdf('expected.pdf', self.image.crop((40, 0, 80, 60)).transpose(Image.Transpose.ROTATE_270), (40, 120, 60, 40))
        apply_operations(actual, {'operations': [{'type': 'image', 'page': 1, 'path': str(self.path), 'rect': [.2, 140/300, .5, .6], 'imageCrop': [.5, 0, 1, 1], 'rotation': 90}]})
        self.assert_render(expected, actual)

    def test_native_crop_rotation_preserves_image_samples(self):
        actual = self.make_pdf('actual.pdf', self.image)
        expected = self.make_pdf('expected.pdf', self.image.crop((40, 0, 80, 60)).transpose(Image.Transpose.ROTATE_270), (40, 120, 60, 40))
        obj = next(o for o in inspect_page(actual, 1)['objects'] if o['type'] == 'image')
        with pikepdf.open(actual) as pdf:
            original = pdf.pages[0].Resources.XObject[obj['imageName']].read_bytes()
        op = dict(obj, type='editOriginalImage', page=1, oldRect=obj['rect'], rect=[.2, 140/300, .5, .6], imageCrop=[.5, 0, 1, 1], rotation=90)
        apply_operations(actual, {'operations': [op]})
        self.assert_render(expected, actual)
        with pikepdf.open(actual) as pdf:
            self.assertEqual(pdf.pages[0].Resources.XObject[obj['imageName']].read_bytes(), original)

    def test_native_image_can_be_edited_again_after_reopen(self):
        actual = self.make_pdf('actual.pdf', self.image)
        obj = next(o for o in inspect_page(actual, 1)['objects'] if o['type'] == 'image')
        apply_operations(actual, {'operations': [dict(obj, type='editOriginalImage', page=1, oldRect=obj['rect'], rect=[.2, .4, .4, .6], imageCrop=[.5, 0, 1, 1], rotation=0)]})
        obj = next(o for o in inspect_page(actual, 1)['objects'] if o['type'] == 'image')
        self.assertTrue(obj.get('imageTransformable'))
        self.assertEqual([round(x, 5) for x in obj['rect']], [.2, .4, .4, .6])
        apply_operations(actual, {'operations': [dict(obj, type='editOriginalImage', page=1, oldRect=obj['rect'], rect=[.2, 140/300, .5, .6], rotation=90)]})
        expected = self.make_pdf('expected.pdf', self.image.crop((40, 0, 80, 60)).transpose(Image.Transpose.ROTATE_270), (40, 120, 60, 40))
        self.assert_render(expected, actual)

    def test_overlay_orientation_with_page_rotation_cropbox_and_view_rotation(self):
        for rotation in (0, 90, 180, 270):
            for view in (0, 90):
                with self.subTest(rotation=rotation, view=view):
                    actual = self.root / 'rotated.pdf'
                    with pikepdf.Pdf.new() as pdf:
                        page = pdf.add_blank_page(page_size=(260, 360))
                        page.CropBox = [30, 40, 230, 340]
                        page.Rotate = rotation
                        pdf.save(actual)
                    apply_operations(actual, {'operations': [dict(type='image', page=1, path=str(self.path), rect=[.2, .2, .8, .8], viewRotation=view)]})
                    rendered = render_pdf_pages(actual, dpi=72)[0]
                    if view:
                        rendered = rendered.transpose(Image.Transpose.ROTATE_270)
                    for x, y, color in ((.35, .35, (255, 0, 0)), (.65, .35, (127, 255, 127)), (.35, .65, (255, 255, 255)), (.65, .65, (255, 255, 0))):
                        pixel = rendered.getpixel((int(x*rendered.width), int(y*rendered.height)))
                        self.assertTrue(all(abs(a-b) <= 2 for a, b in zip(pixel, color)), (pixel, color))

    def test_sequential_insertions_do_not_replace_existing_image_resource(self):
        actual = self.make_pdf('actual.pdf')
        first = dict(type='image', page=1, path=str(self.path), rect=[.2, .4, .6, .6])
        apply_operations(actual, {'operations': [first]})
        replacement = self.root / 'other.png'
        Image.new('RGB', (5, 5), 'magenta').save(replacement)
        apply_operations(actual, {'operations': [dict(first, path=str(replacement), rect=[.7, .1, .9, .2])]})
        rendered = render_pdf_pages(actual, dpi=72)[0]
        self.assertEqual(rendered.getpixel((50, 130)), (255, 0, 0))
        self.assertEqual(rendered.getpixel((150, 40)), (255, 0, 255))

    def test_stale_native_target_or_external_clip_is_rejected_atomically(self):
        for clipped in (False, True):
            actual = self.make_pdf('actual.pdf', self.image)
            if clipped:
                with pikepdf.open(actual, allow_overwriting_input=True) as pdf:
                    pdf.pages[0].contents_add(b'0 0 100 300 re W n\n', prepend=True)
                    pdf.save(actual)
            obj = next(o for o in inspect_page(actual, 1)['objects'] if o['type'] == 'image')
            op = dict(obj, type='editOriginalImage', page=1, oldRect=obj['rect'], rotation=90)
            if not clipped:
                op['imageName'] = '/Missing'
            before = actual.read_bytes()
            with self.assertRaises(ValueError):
                apply_operations(actual, {'operations': [op]})
            self.assertEqual(actual.read_bytes(), before)

    def test_native_rotation_changes_only_one_shared_image_occurrence(self):
        actual = self.root / 'shared.pdf'
        c = canvas.Canvas(str(actual), pagesize=(200, 300), invariant=1)
        c.drawImage(ImageReader(self.image), 20, 180, 80, 60, mask='auto')
        c.drawImage(ImageReader(self.image), 110, 180, 80, 60, mask='auto')
        c.save()
        objects = [o for o in inspect_page(actual, 1)['objects'] if o['type'] == 'image']
        self.assertEqual(objects[0]['imageName'], objects[1]['imageName'])
        before = render_pdf_pages(actual, dpi=72)[0]
        op = dict(objects[0], type='editOriginalImage', page=1, oldRect=objects[0]['rect'], rotation=180)
        apply_operations(actual, {'operations': [op]})
        after = render_pdf_pages(actual, dpi=72)[0]
        self.assertEqual(before.crop((110, 60, 190, 120)).tobytes(), after.crop((110, 60, 190, 120)).tobytes())
        self.assertNotEqual(before.crop((20, 60, 100, 120)).tobytes(), after.crop((20, 60, 100, 120)).tobytes())

    def test_native_rotation_preserves_jpeg_codestream(self):
        image_path = self.root / 'photo.jpg'
        self.image.convert('RGB').save(image_path, quality=87)
        actual = self.root / 'jpeg.pdf'
        c = canvas.Canvas(str(actual), pagesize=(200, 300), invariant=1)
        c.drawImage(str(image_path), 40, 120, 80, 60)
        c.save()
        # Normalize ReportLab's ASCII85 transport; DCT pixels stay compressed.
        with pikepdf.open(actual, allow_overwriting_input=True) as pdf:
            pdf.save(actual)
        obj = next(o for o in inspect_page(actual, 1)['objects'] if o['type'] == 'image')
        with pikepdf.open(actual) as pdf:
            image = pdf.pages[0].Resources.XObject[obj['imageName']]
            original = image.read_raw_bytes()
            self.assertIn('/DCTDecode', str(image.Filter))
        apply_operations(actual, {'operations': [dict(obj, type='editOriginalImage', page=1, oldRect=obj['rect'], rotation=180)]})
        with pikepdf.open(actual) as pdf:
            self.assertEqual(pdf.pages[0].Resources.XObject[obj['imageName']].read_raw_bytes(), original)

    def test_native_rotation_on_rotated_pages(self):
        for rotation in (0, 90, 180, 270):
            with self.subTest(rotation=rotation):
                actual = self.make_pdf('actual.pdf', self.image)
                with pikepdf.open(actual, allow_overwriting_input=True) as pdf:
                    pdf.pages[0].Rotate = rotation
                    pdf.save(actual)
                obj = next(o for o in inspect_page(actual, 1)['objects'] if o['type'] == 'image')
                before = render_pdf_pages(actual, dpi=144)[0]
                l, t, r, b = obj['rect']
                box = tuple(round(v*s) for v, s in zip((l,t,r,b), (before.width,before.height,before.width,before.height)))
                expected = before.crop(box).transpose(Image.Transpose.ROTATE_180)
                apply_operations(actual, {'operations': [dict(obj, type='editOriginalImage', page=1, oldRect=obj['rect'], rotation=180)]})
                result = render_pdf_pages(actual, dpi=144)[0].crop(box)
                for x, y in ((.25,.25),(.75,.25),(.25,.75),(.75,.75)):
                    pos = (int(x*result.width), int(y*result.height))
                    self.assertEqual(result.getpixel(pos), expected.getpixel(pos))

    def test_invalid_crop_or_rotation_leaves_file_untouched(self):
        for patch in ({'imageCrop': [0, 0, 0, 1]}, {'imageCrop': [-.1, 0, 1, 1]}, {'rotation': 45}, {'rotation': float('nan')}):
            with self.subTest(patch=patch):
                actual = self.make_pdf('actual.pdf')
                before = actual.read_bytes()
                with self.assertRaises(ValueError):
                    apply_operations(actual, {'operations': [dict(type='image', page=1, path=str(self.path), rect=[.2, .4, .6, .6], **patch)]})
                self.assertEqual(actual.read_bytes(), before)


if __name__ == '__main__':
    unittest.main()
