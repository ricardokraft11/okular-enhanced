"""Compatibility entry point for the Track 0.2 render-diff test name."""

from .render_diff import assert_render_diff, compare_pdfs, main, render_pdf_pages


if __name__ == "__main__":
    raise SystemExit(main())
