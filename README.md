# Okular Enhanced

[![CI](https://github.com/ricardokraft11/okular-enhanced/actions/workflows/ci.yml/badge.svg)](https://github.com/ricardokraft11/okular-enhanced/actions/workflows/ci.yml)
[![License: GPL-2.0-or-later](https://img.shields.io/badge/License-GPL--2.0--or--later-blue.svg)](LICENSE)

*Read in [Português (Brasil)](README.pt-BR.md).*

An independent experimental fork of [KDE Okular](https://okular.kde.org/) focused on academic reading and native PDF manipulation on Linux. It keeps Okular's C++/Qt6/KDE Frameworks 6 viewer intact while incrementally adding four capabilities typically missing from open-source Linux PDF readers: **native PDF content editing**, **visual page organization**, **native PDF outline/bookmark editing**, and **optional AI reading assistance**.

> **Project status:** working prototype in active development. No binary packages are published yet; test on copies of important documents.

This repository is not an official KDE product and does not imply endorsement by the Okular team. Canonical upstream lives at [invent.kde.org/graphics/okular](https://invent.kde.org/graphics/okular).

## Key Features

| Area | Status | What is implemented |
| --- | --- | --- |
| **Native PDF editing** | Experimental | Add and edit text, shapes, images, whiteout, and visual masks; formatting panel (`PdfTextFormatPanel`) with font/style persistence; native image cropping and rotation; font subset embedding; duplicate text-block deduplication; OCR helper; clipboard and undo/redo; conservative editing of existing PDF objects with visual fallback for complex structures. |
| **Native bookmarks / outlines** | Functional | Create, rename, delete, and drag-and-drop reorder outlines written directly into the PDF's own outline tree. |
| **Visual page organization** | Functional / experimental | Thumbnail dashboard with multi-selection; insert, delete, extract, duplicate, rotate, reorder, replace, split, interleave, crop, and resize pages. |
| **Tabbed reading & AI assistance** | Experimental | Opens PDFs in tabs by default with a persistent tab bar; local summarization plus optional OpenAI and Gemini chat with context budgets, cost estimates, and KWallet secret storage (Claude UI hooks are scaffolded and ready for network integration). |

## Important Limitations

- **Not a drop-in replacement for Acrobat or Foxit.** Semantic editing of existing PDF objects is intentionally conservative to avoid corrupting documents.
- **Visual masks are not secure redaction.** They cover content visually but do not guarantee removal of underlying PDF objects or text streams.
- Complex fonts, custom CMaps, Form XObjects, clipping paths, gradients, and arbitrary vector paths may fall back to visual/raster overlays and lose text selectability.
- Mutations operate only on local writable files; encrypted, remote, or read-only PDFs fail safely without partial writes.
- External AI integrations never send document content until explicitly triggered by the user. See [SECURITY.md](SECURITY.md) before enabling remote providers.

## Architecture

The desktop UI stays in C++/Qt6/KF6, while PDF inspection and mutation live in isolated, schema-validated Python helpers:

```text
part/
  aichatdialog.*          AI conversation UI
  aiconfigdialog.*        providers, context budgets, and privacy settings
  aicontext.*             PDF context preparation
  pdfeditmodel.*          edit state model and undo/redo history
  pdftextformatpanel.*    text formatting controls and font/style persistence
  pdfeditcontroller.*     bridge between Qt UI and the Python edit helper
  pageview.*              interactive editing and visual page organization
  toc.*                   native PDF outline/bookmark editor

docs/edit-protocol/
  v1.schema.json          versioned JSON protocol between C++ UI and Python helper
  image-editing.md        image crop/rotate persistence contract

tools/
  okular-native-bookmark  outlines and page operations (pikepdf)
  okular-pdf-edit         CLI entrypoint for PDF inspection and mutation
  okular_pdf_edit_pkg/    modular PDF engine (inspect, apply, fonts, images, OCR)
```

Keeping PDF parsing and rewriting out of the GUI process isolates crashes and makes every mutation layer independently testable with synthetic PDF fixtures.

## Local Build

Tested on Arch Linux / CachyOS with Qt 6 and KDE Frameworks 6. On other Linux distributions, install the equivalent development packages.

Core dependencies:

- Build: CMake, Ninja, Extra CMake Modules, Qt 6, KDE Frameworks 6
- PDF processing: Poppler/Qt 6, qpdf, pikepdf, PyMuPDF, Pillow, ReportLab
- Font & OCR helpers: fontTools, fontconfig, Tesseract (+ language packs), OCRmyPDF, unpaper
- Tests: Python 3, pytest

Configure and build the plugin and fork unit tests:

```bash
git clone https://github.com/ricardokraft11/okular-enhanced.git
cd okular-enhanced

cmake -S . -B build -G Ninja \
  -DBUILD_TESTING=ON \
  -DFORCE_NOT_REQUIRED_DEPENDENCIES=KF6DocTools

cmake --build build --target okularpart pdfeditmodeltest pdftextformatpaneltest aicontexttest -j "$(nproc)"
```

An Arch-oriented local build helper is also included:

```bash
tools/build-okularpart-local.sh
```

## Tests

See [TEST_MATRIX.md](TEST_MATRIX.md) for the full validation matrix. Core suites run in GitHub Actions on every push inside an Arch Linux container:

```bash
/usr/bin/python tools/test_okular_native_bookmark_cross_device.py
/usr/bin/python tools/test_okular_pdf_edit.py
/usr/bin/python tools/test_okular_pdf_images.py
/usr/bin/python tools/test_pdf_text_layout.py
/usr/bin/python tools/test_font_subset_embedding.py
/usr/bin/python tools/test_okular_pdf_edit_ocr.py

QT_QPA_PLATFORM=offscreen ctest --test-dir build \
  -R '^(pdfeditmodeltest|pdftextformatpaneltest|aicontexttest)$' --output-on-failure
```

## User-Local Plugin Installation

Test the compiled plugin without touching the system Okular package:

```bash
mkdir -p ~/.local/lib/qt6/plugins/kf6/parts
install -m 755 build/bin/kf6/parts/okularpart.so \
  ~/.local/lib/qt6/plugins/kf6/parts/okularpart.so
export QT_PLUGIN_PATH="$HOME/.local/lib/qt6/plugins:/usr/lib/qt6/plugins"
```

Sync the runtime Python helpers into your user prefix:

```bash
tools/sync-okular-pdf-edit-runtime.sh
```

Close all Okular instances before relaunching. To revert, remove or rename `~/.local/lib/qt6/plugins/kf6/parts/okularpart.so`.

## Documentation

- [CHANGELOG.md](CHANGELOG.md) — notable public changes
- [CONTRIBUTING.md](CONTRIBUTING.md) — contribution and test guidelines
- [SECURITY.md](SECURITY.md) — privacy boundaries, external AI providers, and vulnerability reporting
- [TEST_MATRIX.md](TEST_MATRIX.md) — layer-by-layer validation checklist
- [PDF_EDITING_DEVELOPMENT_PLAN.md](PDF_EDITING_DEVELOPMENT_PLAN.md) — technical roadmap for the PDF editor
- [FORK_TODO.md](FORK_TODO.md) — current limitations and engineering priorities
- [UPSTREAM_REBASE.md](UPSTREAM_REBASE.md) — KDE upstream synchronization policy

## Contributing and Upstream Issues

Small, focused pull requests and reproducible bug reports with synthetic or redistributable PDFs are welcome (never attach confidential documents as fixtures). See [CONTRIBUTING.md](CONTRIBUTING.md).

For bugs present in stock Okular, please report them through [KDE's official bug tracker](https://bugs.kde.org/). Issues in this repository should focus on the fork's extensions.

## License and Attribution

This project is derived from KDE Okular and is primarily distributed under the **GNU General Public License v2.0 or later** ([`LICENSE`](LICENSE)), preserving all upstream SPDX headers and copyright notices. Individual files carry their exact SPDX license identifiers, with full license texts collected under [`LICENSES/`](LICENSES/).
