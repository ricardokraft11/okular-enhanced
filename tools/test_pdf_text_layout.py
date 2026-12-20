"""Regressions for visible text selection and block geometry."""
import tempfile
import unittest
from pathlib import Path
import pikepdf
import pymupdf
from okular_pdf_edit_pkg.inspect.pymupdf_refine import pymupdf_text_blocks
from okular_pdf_edit_pkg.inspect.page import inspect_page

class TextLayoutTest(unittest.TestCase):
    def blocks(self, path):
        with pikepdf.open(path) as pdf:
            return pymupdf_text_blocks(path, 1, pdf.pages[0], [], set())

    def test_multiline_preserves_font_size_and_color(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/'text.pdf'
            doc = pymupdf.open(); p = doc.new_page()
            p.insert_text((50, 80), 'First line\nSecond line', fontname='cour', fontsize=10, color=(1,0,0))
            doc.save(path); doc.close()
            blocks = self.blocks(path)
            self.assertEqual(len(blocks), 1)
            self.assertEqual(blocks[0]['fontSize'], 10)
            self.assertEqual(blocks[0]['color'], '#ff0000')

    def test_covered_text_is_not_selectable_but_later_text_is(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/'covered.pdf'
            doc = pymupdf.open(); p = doc.new_page()
            p.insert_text((50,80), 'Hidden text', fontsize=12)
            p.draw_rect(pymupdf.Rect(40,60,180,90), color=None, fill=(1,1,1))
            p.insert_text((50,80), 'Visible text', fontsize=12)
            doc.save(path); doc.close()
            texts = [b['text'] for b in self.blocks(path)]
            self.assertEqual(texts, ['Visible text'])
            objects = inspect_page(path,1)['objects']
            self.assertEqual([o['text'] for o in objects if o['type']=='text'], ['Visible text'])

    def test_repeated_text_at_same_origin_is_not_duplicated(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/'repeat.pdf'
            doc = pymupdf.open(); p = doc.new_page()
            p.insert_text((50,80), 'Repeat', fontsize=12)
            p.draw_rect(pymupdf.Rect(40,60,180,90), color=None, fill=(1,1,1))
            p.insert_text((50,80), 'Repeat', fontsize=12)
            doc.save(path); doc.close()
            self.assertEqual([b['text'] for b in self.blocks(path)], ['Repeat'])

    def test_transparent_cover_keeps_text_selectable(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/'transparent.pdf'
            doc = pymupdf.open(); p = doc.new_page()
            p.insert_text((50,80), 'Still visible', fontsize=12)
            p.draw_rect(pymupdf.Rect(40,60,180,90), color=None, fill=(1,1,1), fill_opacity=.5)
            doc.save(path); doc.close()
            self.assertEqual([b['text'] for b in self.blocks(path)], ['Still visible'])

    def test_fully_covered_page_has_no_text_selection(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/'covered-all.pdf'
            doc = pymupdf.open(); p = doc.new_page()
            p.insert_text((50,80), 'Hidden', fontsize=12)
            p.draw_rect(pymupdf.Rect(40,60,180,90), color=None, fill=(1,1,1))
            doc.save(path); doc.close()
            self.assertFalse(any(o['type']=='text' for o in inspect_page(path,1)['objects']))

    def test_distinct_paragraphs_and_same_row_are_not_merged(self):
        from okular_pdf_edit_pkg.inspect.text_objects import inspect_text_lines_can_form_block
        upper = dict(type='text', font='Helvetica', fontSize=10, text='Line one\nLine two', rect=[.1,.1,.4,.126])
        lower = dict(upper, text='Next paragraph', rect=[.1,.145,.4,.157])
        self.assertFalse(inspect_text_lines_can_form_block(upper,lower))
        self.assertFalse(inspect_text_lines_can_form_block(upper,upper))

    def test_whitespace_does_not_create_selection_boxes(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/'spaces.pdf'
            doc = pymupdf.open(); p = doc.new_page()
            p.insert_text((50,80), '   ')
            p.insert_text((50,120), 'Visible')
            doc.save(path); doc.close()
            objects = inspect_page(path,1)['objects']
            self.assertFalse(any(o['type']=='text' and not o.get('text','').strip() for o in objects))

if __name__ == '__main__':
    unittest.main()
