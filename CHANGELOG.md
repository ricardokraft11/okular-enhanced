# Changelog

This file summarizes notable public changes in `okular-enhanced`. The project does not yet ship stable binary releases; entries below describe the `main` branch.

## Unreleased

### PDF Editing, Layout & UI (2026-09 – 2026-12)

- **Native image cropping and rotation:** Added persistent PDF image crop/rotate operations (`tools/okular_pdf_edit_pkg/apply/images.py`), updated edit protocol v1 schema (`docs/edit-protocol/v1.schema.json`, `docs/edit-protocol/image-editing.md`), synthetic fixtures, and automated regression tests (`tools/test_okular_pdf_images.py`).
- **Text formatting panel and style persistence:** Added `PdfTextFormatPanel` (`part/pdftextformatpanel.*`) with Qt unit tests (`autotests/pdftextformatpaneltest.cpp`) to edit and persist fonts and text styles in native PDF output.
- **Visible text layout refinement:** Fixed duplicate text block detection and improved visible text extraction in `pymupdf_refine.py` / `text_objects.py`, with new layout tests (`tools/test_pdf_text_layout.py`).
- **Tabbed browsing by default:** Enabled opening PDFs in tabs by default while keeping the tab bar visible (`conf/okular.kcfg`, `shell/shell.cpp`, `autotests/mainshelltest.cpp`).
- **Licensing & documentation:** Added root [`LICENSE`](LICENSE) (`GPL-2.0-or-later`, matching `LICENSES/GPL-2.0-or-later.txt`) for standard OSI license detection, added an English-first [`README.md`](README.md) alongside [`README.pt-BR.md`](README.pt-BR.md), and expanded GitHub Actions CI to cover image, text-layout, and text-format-panel tests.

### Initial Public Snapshot (2026-08)

- Public snapshot of the experimental Okular fork with explicit scope, limitations, architecture, local build/install instructions, and security policy.
- Native PDF outline/bookmark creation, renaming, deletion, and drag-and-drop reordering (`okular-native-bookmark`).
- Visual thumbnail page organizer (insert, delete, extract, duplicate, rotate, reorder, replace, split, interleave, crop, resize).
- Experimental PDF content editor (`okular-pdf-edit` / `okular_pdf_edit_pkg`) with font subset embedding, OCR support, overlays, conservative existing-object edits, and automated test suites.
- Optional AI reading assistant dialog (local summary, OpenAI, and Gemini; KWallet credential storage).

For deeper architectural decisions and ongoing plans, see [PDF_EDITING_DEVELOPMENT_PLAN.md](PDF_EDITING_DEVELOPMENT_PLAN.md).
