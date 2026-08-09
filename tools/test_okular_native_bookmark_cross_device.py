#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Ricardo CSC
# SPDX-License-Identifier: GPL-2.0-or-later

import importlib.machinery
import importlib.util
import os
import tempfile
import unittest
from pathlib import Path

import pikepdf
from pikepdf import Dictionary, Name, String


HELPER_PATH = Path(__file__).with_name("okular-native-bookmark")


def load_helper():
    loader = importlib.machinery.SourceFileLoader("okular_native_bookmark_helper", str(HELPER_PATH))
    spec = importlib.util.spec_from_loader(loader.name, loader)
    module = importlib.util.module_from_spec(spec)
    loader.exec_module(module)
    return module


class NativeBookmarkCrossDeviceTest(unittest.TestCase):
    def make_pdf_on_home_filesystem(self, name):
        if os.stat("/tmp").st_dev == os.stat(Path.home()).st_dev:
            self.skipTest("/tmp and $HOME are on the same filesystem on this machine")

        workdir = Path(tempfile.mkdtemp(prefix="okular-native-bookmark-test-", dir=Path.home()))
        pdf_path = workdir / name
        pdf = pikepdf.Pdf.new()
        pdf.add_blank_page(page_size=(200, 200))
        pdf.save(pdf_path)
        return workdir, pdf_path

    def remove_workdir(self, workdir):
        for child in workdir.iterdir() if workdir.exists() else []:
            child.unlink()
        if workdir.exists():
            workdir.rmdir()

    def test_add_bookmark_writes_pdf_when_tmp_is_on_another_filesystem(self):
        """Regression test for Errno 18: os.replace cannot cross filesystem devices."""
        helper = load_helper()
        workdir, pdf_path = self.make_pdf_on_home_filesystem("cross-device-add.pdf")
        try:
            helper.add_bookmark(pdf_path, "Bookmark que atravessa filesystems", 1)

            data = helper.read_outline(pdf_path)
            self.assertEqual(data["outline"][-1]["title"], "Bookmark que atravessa filesystems")
            self.assertEqual(data["outline"][-1]["page"], 1)
        finally:
            self.remove_workdir(workdir)

    def test_write_outline_writes_pdf_when_tmp_is_on_another_filesystem(self):
        """The explicit write command uses the same atomic replacement path as add."""
        helper = load_helper()
        workdir, pdf_path = self.make_pdf_on_home_filesystem("cross-device-write.pdf")
        try:
            helper.write_outline(pdf_path, [{"title": "Outline reescrito", "page": 1, "children": []}])

            data = helper.read_outline(pdf_path)
            self.assertEqual(data["outline"], [{"title": "Outline reescrito", "page": 1, "children": []}])
        finally:
            self.remove_workdir(workdir)

    def test_outline_tree_can_be_renamed_removed_and_nested_by_paths(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-bookmark-tree-") as workdir_name:
            pdf_path = Path(workdir_name) / "tree.pdf"
            pdf = pikepdf.Pdf.new()
            for _ in range(3):
                pdf.add_blank_page(page_size=(200, 200))
            pdf.save(pdf_path)

            helper.write_outline(pdf_path, [
                {"title": "Capítulo 1", "page": 1, "children": []},
                {"title": "Capítulo 2", "page": 2, "children": [
                    {"title": "Seção 2.1", "page": 2, "children": []},
                ]},
                {"title": "Apêndice", "page": 3, "children": []},
            ])

            helper.rename_bookmark(pdf_path, [1, 0], "Seção renomeada")
            helper.move_bookmark_into(pdf_path, [2], [1])
            helper.remove_bookmark(pdf_path, [0])

            data = helper.read_outline(pdf_path)
            self.assertEqual(data["outline"], [
                {"title": "Capítulo 2", "page": 2, "children": [
                    {"title": "Seção renomeada", "page": 2, "children": []},
                    {"title": "Apêndice", "page": 3, "children": []},
                ]},
            ])

    def test_bookmark_can_be_promoted_to_root_before_another_bookmark(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-bookmark-promote-") as workdir_name:
            pdf_path = Path(workdir_name) / "promote.pdf"
            pdf = pikepdf.Pdf.new()
            for _ in range(4):
                pdf.add_blank_page(page_size=(200, 200))
            pdf.save(pdf_path)

            helper.write_outline(pdf_path, [
                {"title": "Primeiro", "page": 1, "children": []},
                {"title": "Pai", "page": 2, "children": [
                    {"title": "CONTENTS", "page": 3, "children": []},
                ]},
                {"title": "Depois", "page": 4, "children": []},
            ])

            helper.move_bookmark_before(pdf_path, [1, 0], [1])

            data = helper.read_outline(pdf_path)
            self.assertEqual(data["outline"], [
                {"title": "Primeiro", "page": 1, "children": []},
                {"title": "CONTENTS", "page": 3, "children": []},
                {"title": "Pai", "page": 2, "children": []},
                {"title": "Depois", "page": 4, "children": []},
            ])

    def test_bookmark_can_be_moved_after_another_bookmark_without_becoming_child(self):
        helper = load_helper()
        outline = [
            {"title": "A", "page": 1, "children": []},
            {"title": "B", "page": 1, "children": [
                {"title": "C", "page": 1, "children": []},
            ]},
            {"title": "D", "page": 1, "children": []},
        ]

        helper.move_outline_node_after(outline, [1, 0], [2])

        self.assertEqual([node["title"] for node in outline], ["A", "B", "D", "C"])
        self.assertEqual(outline[1]["children"], [])

    def test_bookmark_cannot_be_moved_into_or_around_itself_or_its_descendant(self):
        helper = load_helper()
        outline = [
            {"title": "Pai", "page": 1, "children": [
                {"title": "Filho", "page": 1, "children": []},
            ]},
        ]

        with self.assertRaises(ValueError):
            helper.move_outline_node_into(outline, [0], [0])
        with self.assertRaises(ValueError):
            helper.move_outline_node_into(outline, [0], [0, 0])
        with self.assertRaises(ValueError):
            helper.move_outline_node_before(outline, [0], [0, 0])
        with self.assertRaises(ValueError):
            helper.move_outline_node_after(outline, [0], [0])

    def test_remove_outline_items_many_drops_all_paths_in_one_pass(self):
        helper = load_helper()
        outline = [
            {"title": "A", "page": 1, "children": []},
            {"title": "B", "page": 1, "children": [
                {"title": "B1", "page": 1, "children": []},
                {"title": "B2", "page": 1, "children": []},
            ]},
            {"title": "C", "page": 1, "children": []},
            {"title": "D", "page": 1, "children": []},
        ]

        helper.remove_outline_nodes_many(outline, ["0", "1/0", "3"])

        self.assertEqual([node["title"] for node in outline], ["B", "C"])
        self.assertEqual([child["title"] for child in outline[0]["children"]], ["B2"])

    def test_remove_outline_items_many_tolerates_ancestor_and_descendant_together(self):
        helper = load_helper()
        outline = [
            {"title": "Parent", "page": 1, "children": [
                {"title": "Child", "page": 1, "children": []},
            ]},
            {"title": "Other", "page": 1, "children": []},
        ]

        helper.remove_outline_nodes_many(outline, ["0", "0/0"])

        self.assertEqual([node["title"] for node in outline], ["Other"])

    def test_move_outline_items_many_preserves_original_order(self):
        helper = load_helper()
        outline = [
            {"title": "A", "page": 1, "children": []},
            {"title": "B", "page": 1, "children": []},
            {"title": "Target", "page": 1, "children": []},
            {"title": "C", "page": 1, "children": []},
            {"title": "D", "page": 1, "children": []},
        ]

        helper.move_outline_nodes_after_many(outline, ["3", "0"], "2")

        self.assertEqual([node["title"] for node in outline], ["B", "Target", "A", "C", "D"])

    def test_move_outline_items_many_inserts_before_target_in_order(self):
        helper = load_helper()
        outline = [
            {"title": "A", "page": 1, "children": []},
            {"title": "B", "page": 1, "children": []},
            {"title": "Target", "page": 1, "children": []},
            {"title": "C", "page": 1, "children": []},
        ]

        helper.move_outline_nodes_before_many(outline, ["0", "3"], "2")

        self.assertEqual([node["title"] for node in outline], ["B", "A", "C", "Target"])

    def test_move_outline_items_many_into_target_keeps_order(self):
        helper = load_helper()
        outline = [
            {"title": "A", "page": 1, "children": []},
            {"title": "B", "page": 1, "children": []},
            {"title": "Target", "page": 1, "children": [
                {"title": "Existing", "page": 1, "children": []},
            ]},
        ]

        helper.move_outline_nodes_into_many(outline, ["0", "1"], "2")

        self.assertEqual([node["title"] for node in outline], ["Target"])
        self.assertEqual(
            [child["title"] for child in outline[0]["children"]],
            ["Existing", "A", "B"],
        )

    def test_move_outline_items_many_rejects_ancestor_descendant_combo(self):
        helper = load_helper()
        outline = [
            {"title": "Parent", "page": 1, "children": [
                {"title": "Child", "page": 1, "children": []},
            ]},
            {"title": "Target", "page": 1, "children": []},
        ]

        with self.assertRaises(ValueError):
            helper.move_outline_nodes_into_many(outline, ["0", "0/0"], "1")

    def test_move_outline_items_many_rejects_target_inside_a_source(self):
        helper = load_helper()
        outline = [
            {"title": "Source", "page": 1, "children": [
                {"title": "Inner", "page": 1, "children": []},
            ]},
        ]

        with self.assertRaises(ValueError):
            helper.move_outline_nodes_before_many(outline, ["0"], "0/0")

    def test_remove_bookmarks_many_persists_through_helper_cli_layer(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-bookmark-remove-many-") as workdir_name:
            pdf_path = Path(workdir_name) / "tree.pdf"
            pdf = pikepdf.Pdf.new()
            for _ in range(4):
                pdf.add_blank_page(page_size=(200, 200))
            pdf.save(pdf_path)

            helper.write_outline(pdf_path, [
                {"title": "Keep A", "page": 1, "children": []},
                {"title": "Drop B", "page": 2, "children": [
                    {"title": "Drop B1", "page": 2, "children": []},
                    {"title": "Keep B2", "page": 2, "children": []},
                ]},
                {"title": "Drop C", "page": 3, "children": []},
                {"title": "Keep D", "page": 4, "children": []},
            ])

            helper.remove_bookmarks(pdf_path, ["1/0", "2"])

            data = helper.read_outline(pdf_path)
            self.assertEqual(
                [node["title"] for node in data["outline"]],
                ["Keep A", "Drop B", "Keep D"],
            )
            self.assertEqual(
                [child["title"] for child in data["outline"][1]["children"]],
                ["Keep B2"],
            )

    def test_move_bookmarks_after_many_preserves_action_destinations(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-bookmark-move-many-") as workdir_name:
            pdf_path = Path(workdir_name) / "tree.pdf"
            pdf = pikepdf.Pdf.new()
            for _ in range(3):
                pdf.add_blank_page(page_size=(200, 200))
            uri_action = Dictionary({"/S": Name("/URI"), "/URI": String("https://example.com")})
            with pdf.open_outline() as outline:
                outline.root.append(pikepdf.OutlineItem("Link", None, action=uri_action))
                outline.root.append(pikepdf.OutlineItem("Cap A", 0, page_location=pikepdf.PageLocation.Fit))
                outline.root.append(pikepdf.OutlineItem("Target", 1, page_location=pikepdf.PageLocation.Fit))
                outline.root.append(pikepdf.OutlineItem("Cap B", 2, page_location=pikepdf.PageLocation.Fit))
            pdf.save(pdf_path)

            helper.move_bookmarks_after(pdf_path, ["0", "1"], "2")

            data = helper.read_outline(pdf_path)
            self.assertEqual(
                [(node["title"], node["page"]) for node in data["outline"]],
                [
                    ("Target", 2),
                    ("Link", None),
                    ("Cap A", 1),
                    ("Cap B", 3),
                ],
            )

    def test_edit_operations_preserve_action_only_bookmarks_with_no_page_destination(self):
        """Regression test for PDFs whose outline contains URI/action entries with page=None."""
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-bookmark-action-") as workdir_name:
            pdf_path = Path(workdir_name) / "action-outline.pdf"
            pdf = pikepdf.Pdf.new()
            for _ in range(2):
                pdf.add_blank_page(page_size=(200, 200))
            uri_action = Dictionary({"/S": Name("/URI"), "/URI": String("https://example.com")})
            with pdf.open_outline() as outline:
                outline.root.append(pikepdf.OutlineItem("Link externo", None, action=uri_action))
                outline.root.append(pikepdf.OutlineItem("Capítulo", 0, page_location=pikepdf.PageLocation.Fit))
                outline.root.append(pikepdf.OutlineItem("Apêndice", 1, page_location=pikepdf.PageLocation.Fit))
            pdf.save(pdf_path)

            helper.rename_bookmark(pdf_path, [1], "Capítulo renomeado")
            helper.move_bookmark_into(pdf_path, [2], [1])
            helper.remove_bookmark(pdf_path, [1, 0])

            data = helper.read_outline(pdf_path)
            self.assertEqual(data["outline"], [
                {"title": "Link externo", "page": None, "children": []},
                {"title": "Capítulo renomeado", "page": 1, "children": []},
            ])

    def test_insert_pages_from_pdf_adds_pages_after_current_page(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-insert-file-") as workdir_name:
            workdir = Path(workdir_name)
            target_path = workdir / "target.pdf"
            source_path = workdir / "source.pdf"

            target_pdf = pikepdf.Pdf.new()
            target_pdf.add_blank_page(page_size=(200, 200))
            target_pdf.add_blank_page(page_size=(220, 220))
            target_pdf.save(target_path)

            source_pdf = pikepdf.Pdf.new()
            source_pdf.add_blank_page(page_size=(310, 310))
            source_pdf.add_blank_page(page_size=(320, 320))
            source_pdf.save(source_path)

            helper.insert_pages_from_pdf(target_path, source_path, after_page=1)

            with pikepdf.open(target_path) as pdf:
                self.assertEqual(len(pdf.pages), 4)
                self.assertEqual(tuple(pdf.pages[0].MediaBox), (0, 0, 200, 200))
                self.assertEqual(tuple(pdf.pages[1].MediaBox), (0, 0, 310, 310))
                self.assertEqual(tuple(pdf.pages[2].MediaBox), (0, 0, 320, 320))
                self.assertEqual(tuple(pdf.pages[3].MediaBox), (0, 0, 220, 220))

    def test_insert_pages_from_pdf_can_insert_selected_source_range(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-insert-source-range-") as workdir_name:
            workdir = Path(workdir_name)
            target_path = workdir / "target.pdf"
            source_path = workdir / "source.pdf"

            target_pdf = pikepdf.Pdf.new()
            for size in (200, 220):
                target_pdf.add_blank_page(page_size=(size, size))
            target_pdf.save(target_path)

            source_pdf = pikepdf.Pdf.new()
            for size in (310, 320, 330, 340):
                source_pdf.add_blank_page(page_size=(size, size))
            source_pdf.save(source_path)

            helper.insert_pages_from_pdf(target_path, source_path, after_page=1, source_page_ranges="2,4")

            with pikepdf.open(target_path) as pdf:
                self.assertEqual([int(page.MediaBox[2]) for page in pdf.pages], [200, 320, 340, 220])

    def test_insert_blank_page_uses_neighbor_page_size(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-insert-blank-") as workdir_name:
            pdf_path = Path(workdir_name) / "target.pdf"
            pdf = pikepdf.Pdf.new()
            pdf.add_blank_page(page_size=(240, 360))
            pdf.save(pdf_path)

            helper.insert_blank_page(pdf_path, after_page=1)

            with pikepdf.open(pdf_path) as reopened:
                self.assertEqual(len(reopened.pages), 2)
                self.assertEqual(tuple(reopened.pages[1].MediaBox), (0, 0, 240, 360))

    def test_move_page_after_reorders_single_page(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-move-") as workdir_name:
            pdf_path = Path(workdir_name) / "target.pdf"
            pdf = pikepdf.Pdf.new()
            for size in (200, 210, 220, 230):
                pdf.add_blank_page(page_size=(size, size))
            pdf.save(pdf_path)

            helper.move_page_after(pdf_path, source_page=2, after_page=4)

            with pikepdf.open(pdf_path) as reopened:
                self.assertEqual([int(page.MediaBox[2]) for page in reopened.pages], [200, 220, 230, 210])

    def test_move_page_after_zero_moves_page_to_beginning(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-move-begin-") as workdir_name:
            pdf_path = Path(workdir_name) / "target.pdf"
            pdf = pikepdf.Pdf.new()
            for size in (200, 210, 220):
                pdf.add_blank_page(page_size=(size, size))
            pdf.save(pdf_path)

            helper.move_page_after(pdf_path, source_page=3, after_page=0)

            with pikepdf.open(pdf_path) as reopened:
                self.assertEqual([int(page.MediaBox[2]) for page in reopened.pages], [220, 200, 210])

    def test_page_ranges_are_unique_ordered_and_validated(self):
        helper = load_helper()

        self.assertEqual(helper.parse_page_ranges("1,3-5,3", 6), [1, 3, 4, 5])
        with self.assertRaises(ValueError):
            helper.parse_page_ranges("4-2", 6)
        with self.assertRaises(ValueError):
            helper.parse_page_ranges("1,7", 6)

    def test_move_pages_after_reorders_multiple_selected_pages(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-move-many-") as workdir_name:
            pdf_path = Path(workdir_name) / "target.pdf"
            pdf = pikepdf.Pdf.new()
            for size in (200, 210, 220, 230, 240):
                pdf.add_blank_page(page_size=(size, size))
            pdf.save(pdf_path)

            helper.move_pages_after(pdf_path, "2,4-5", after_page=3)

            with pikepdf.open(pdf_path) as reopened:
                self.assertEqual([int(page.MediaBox[2]) for page in reopened.pages], [200, 220, 210, 230, 240])

    def test_delete_pages_removes_selected_pages_but_keeps_one_page(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-delete-") as workdir_name:
            pdf_path = Path(workdir_name) / "target.pdf"
            pdf = pikepdf.Pdf.new()
            for size in (200, 210, 220, 230):
                pdf.add_blank_page(page_size=(size, size))
            pdf.save(pdf_path)

            helper.delete_pages(pdf_path, "2,4")

            with pikepdf.open(pdf_path) as reopened:
                self.assertEqual([int(page.MediaBox[2]) for page in reopened.pages], [200, 220])

            with self.assertRaises(ValueError):
                helper.delete_pages(pdf_path, "1-2")

    def test_rotate_pages_updates_selected_page_rotation(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-rotate-") as workdir_name:
            pdf_path = Path(workdir_name) / "target.pdf"
            pdf = pikepdf.Pdf.new()
            for _ in range(3):
                pdf.add_blank_page(page_size=(200, 300))
            pdf.save(pdf_path)

            helper.rotate_pages(pdf_path, "1,3", 90)
            helper.rotate_pages(pdf_path, "3", 270)

            with pikepdf.open(pdf_path) as reopened:
                self.assertEqual(int(reopened.pages[0].get("/Rotate", 0)), 90)
                self.assertEqual(int(reopened.pages[1].get("/Rotate", 0)), 0)
                self.assertEqual(int(reopened.pages[2].get("/Rotate", 0)), 0)

    def test_extract_pages_writes_new_pdf_without_mutating_source(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-extract-") as workdir_name:
            workdir = Path(workdir_name)
            pdf_path = workdir / "target.pdf"
            output_path = workdir / "selected.pdf"
            pdf = pikepdf.Pdf.new()
            for size in (200, 210, 220, 230):
                pdf.add_blank_page(page_size=(size, size))
            pdf.save(pdf_path)

            helper.extract_pages(pdf_path, "2,4", output_path)

            with pikepdf.open(pdf_path) as source:
                self.assertEqual([int(page.MediaBox[2]) for page in source.pages], [200, 210, 220, 230])
            with pikepdf.open(output_path) as extracted:
                self.assertEqual([int(page.MediaBox[2]) for page in extracted.pages], [210, 230])

    def test_duplicate_pages_inserts_copies_after_last_selected_page(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-duplicate-") as workdir_name:
            pdf_path = Path(workdir_name) / "target.pdf"
            pdf = pikepdf.Pdf.new()
            for size in (200, 210, 220, 230, 240):
                pdf.add_blank_page(page_size=(size, size))
            pdf.save(pdf_path)

            helper.duplicate_pages(pdf_path, "2,4")

            with pikepdf.open(pdf_path) as reopened:
                self.assertEqual([int(page.MediaBox[2]) for page in reopened.pages], [200, 210, 220, 230, 210, 230, 240])

    def test_reverse_pages_reorders_selection_in_place(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-reverse-") as workdir_name:
            pdf_path = Path(workdir_name) / "target.pdf"
            pdf = pikepdf.Pdf.new()
            for size in (200, 210, 220, 230, 240):
                pdf.add_blank_page(page_size=(size, size))
            pdf.save(pdf_path)

            helper.reverse_pages(pdf_path, "2,4-5")

            with pikepdf.open(pdf_path) as reopened:
                self.assertEqual([int(page.MediaBox[2]) for page in reopened.pages], [200, 240, 220, 230, 210])

    def test_swap_pages_requires_exactly_two_pages(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-swap-") as workdir_name:
            pdf_path = Path(workdir_name) / "target.pdf"
            pdf = pikepdf.Pdf.new()
            for size in (200, 210, 220, 230):
                pdf.add_blank_page(page_size=(size, size))
            pdf.save(pdf_path)

            helper.swap_pages(pdf_path, "1,4")

            with pikepdf.open(pdf_path) as reopened:
                self.assertEqual([int(page.MediaBox[2]) for page in reopened.pages], [230, 210, 220, 200])

            with self.assertRaises(ValueError):
                helper.swap_pages(pdf_path, "1,2,3")

    def test_replace_pages_splices_source_pdf_at_first_selected_page(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-replace-") as workdir_name:
            workdir = Path(workdir_name)
            target_path = workdir / "target.pdf"
            source_path = workdir / "source.pdf"
            target = pikepdf.Pdf.new()
            for size in (200, 210, 220, 230, 240):
                target.add_blank_page(page_size=(size, size))
            target.save(target_path)
            source = pikepdf.Pdf.new()
            for size in (310, 320):
                source.add_blank_page(page_size=(size, size))
            source.save(source_path)

            helper.replace_pages(target_path, "2,4", source_path)

            with pikepdf.open(target_path) as reopened:
                self.assertEqual([int(page.MediaBox[2]) for page in reopened.pages], [200, 310, 320, 220, 240])

    def test_split_pages_writes_one_pdf_per_selected_page(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-split-") as workdir_name:
            workdir = Path(workdir_name)
            pdf_path = workdir / "target.pdf"
            output_dir = workdir / "split"
            pdf = pikepdf.Pdf.new()
            for size in (200, 210, 220):
                pdf.add_blank_page(page_size=(size, size))
            pdf.save(pdf_path)

            helper.split_pages(pdf_path, "1,3", output_dir, "saida")

            outputs = sorted(output_dir.glob("*.pdf"))
            self.assertEqual([path.name for path in outputs], ["saida-pagina-0001.pdf", "saida-pagina-0003.pdf"])
            with pikepdf.open(outputs[0]) as first, pikepdf.open(outputs[1]) as second:
                self.assertEqual([int(page.MediaBox[2]) for page in first.pages], [200])
                self.assertEqual([int(page.MediaBox[2]) for page in second.pages], [220])

    def test_interleave_pages_inserts_source_pages_after_each_selected_page(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-interleave-") as workdir_name:
            workdir = Path(workdir_name)
            target_path = workdir / "target.pdf"
            source_path = workdir / "source.pdf"
            target = pikepdf.Pdf.new()
            for size in (200, 210, 220, 230):
                target.add_blank_page(page_size=(size, size))
            target.save(target_path)
            source = pikepdf.Pdf.new()
            for size in (310, 320):
                source.add_blank_page(page_size=(size, size))
            source.save(source_path)

            helper.interleave_pages(target_path, "2,4", source_path)

            with pikepdf.open(target_path) as reopened:
                self.assertEqual([int(page.MediaBox[2]) for page in reopened.pages], [200, 210, 310, 220, 230, 320])

    def test_crop_pages_sets_cropbox_margins(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-crop-") as workdir_name:
            pdf_path = Path(workdir_name) / "target.pdf"
            pdf = pikepdf.Pdf.new()
            pdf.add_blank_page(page_size=(200, 300))
            pdf.save(pdf_path)

            helper.crop_pages(pdf_path, "1", left=10, top=20, right=30, bottom=40)

            with pikepdf.open(pdf_path) as reopened:
                self.assertEqual(tuple(int(value) for value in reopened.pages[0].CropBox), (10, 40, 170, 280))

    def test_resize_pages_scales_page_box(self):
        helper = load_helper()
        with tempfile.TemporaryDirectory(prefix="okular-native-page-resize-") as workdir_name:
            pdf_path = Path(workdir_name) / "target.pdf"
            pdf = pikepdf.Pdf.new()
            pdf.add_blank_page(page_size=(200, 300))
            pdf.save(pdf_path)

            helper.resize_pages(pdf_path, "1", width=100, height=150)

            with pikepdf.open(pdf_path) as reopened:
                self.assertEqual(tuple(int(value) for value in reopened.pages[0].MediaBox), (0, 0, 100, 150))
                self.assertEqual(tuple(int(value) for value in reopened.pages[0].CropBox), (0, 0, 100, 150))


if __name__ == "__main__":
    unittest.main(verbosity=2)
