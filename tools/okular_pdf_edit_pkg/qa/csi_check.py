"""Content-stream invariant checks for PDFs produced by the edit helper."""

import argparse
import json
from pathlib import Path

import pikepdf

from ..util.pdf_state import page_content_streams


def _operator_name(instruction):
    return str(instruction.operator)


def check_content_stream_invariants(pdf_path):
    pdf_path = Path(pdf_path)
    errors = []
    warnings = []
    pages = []
    try:
        pdf = pikepdf.open(pdf_path)
    except Exception as exc:
        return {
            "ok": False,
            "pdf": str(pdf_path),
            "errors": [f"open failed: {type(exc).__name__}: {exc}"],
            "warnings": warnings,
            "pages": pages,
        }

    with pdf:
        for page_index, page in enumerate(pdf.pages, start=1):
            page_errors = []
            page_warnings = []
            stream_count = 0
            instruction_count = 0
            graphics_state_depth = 0
            min_graphics_state_depth = 0
            streams = page_content_streams(page)
            if not streams:
                page_warnings.append("page has no content streams")
            for stream_index, stream in enumerate(streams):
                stream_count += 1
                try:
                    instructions = list(pikepdf.parse_content_stream(stream))
                except Exception as exc:
                    page_errors.append(f"stream {stream_index}: parse failed: {type(exc).__name__}: {exc}")
                    continue
                instruction_count += len(instructions)
                for instruction in instructions:
                    operator = _operator_name(instruction)
                    if operator == "q":
                        graphics_state_depth += 1
                    elif operator == "Q":
                        graphics_state_depth -= 1
                        min_graphics_state_depth = min(min_graphics_state_depth, graphics_state_depth)
            if min_graphics_state_depth < 0:
                page_errors.append("graphics state underflow: Q appeared before matching q")
            if graphics_state_depth != 0:
                page_errors.append(f"graphics state leak: final q/Q depth is {graphics_state_depth}")
            errors.extend(f"page {page_index}: {message}" for message in page_errors)
            warnings.extend(f"page {page_index}: {message}" for message in page_warnings)
            pages.append({
                "page": page_index,
                "streams": stream_count,
                "instructions": instruction_count,
                "graphicsStateFinalDepth": graphics_state_depth,
                "ok": not page_errors,
                "warnings": page_warnings,
                "errors": page_errors,
            })

    return {
        "ok": not errors,
        "pdf": str(pdf_path),
        "errors": errors,
        "warnings": warnings,
        "pages": pages,
    }


def main(argv=None):
    parser = argparse.ArgumentParser(description="Check basic PDF content-stream invariants.")
    parser.add_argument("pdf")
    parser.add_argument("--pretty", action="store_true")
    args = parser.parse_args(argv)
    result = check_content_stream_invariants(args.pdf)
    print(json.dumps(result, ensure_ascii=False, indent=2 if args.pretty else None))
    return 0 if result.get("ok") else 1


if __name__ == "__main__":
    raise SystemExit(main())
