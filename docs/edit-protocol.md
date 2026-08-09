# Okular PDF Edit Protocol

This document is the stable helper API for the `Editar PDF` feature. The C++ UI keeps session state in `PdfEditModel`; persistent mutation is delegated to `tools/okular-pdf-edit` through this JSON protocol.

## Negotiation

The helper advertises its runtime contract with:

```bash
okular-pdf-edit info --pretty
```

The response includes `helperVersion`, `protocol.currentVersion`, `protocol.supportedVersions`, local telemetry state, and cache sizes. The current protocol version is `1`.

## Commands

```bash
okular-pdf-edit inspect-page FILE.pdf --page 1
okular-pdf-edit apply FILE.pdf --operations operations.json
okular-pdf-edit apply-operation FILE.pdf --operation '{"type":"text","page":1,...}'
okular-pdf-edit info
```

`inspect-page` returns imported objects that the UI may map into `PdfEditItem`. `apply` receives a full operation set and atomically rewrites the target PDF through a temporary file. If `basePdf` is present, the helper reads from that original anchor and writes into the target path.

## Operation Envelope

```json
{
  "version": 1,
  "basePdf": "/optional/original-anchor.pdf",
  "operations": [
    {
      "type": "text",
      "page": 1,
      "rect": [0.1, 0.1, 0.5, 0.2],
      "text": "Example"
    }
  ]
}
```

All rectangles in UI-facing operations use normalized page coordinates `[left, top, right, bottom]`. Original-object operations additionally carry `oldPdfRect` or `pdfRect` in PDF points where needed by the helper.

## Version 1 Operations

| Type | Purpose |
| --- | --- |
| `text` | Add editable text overlay. |
| `shape` | Add rectangle, ellipse, or line overlay. |
| `image` | Add image overlay from a local path. |
| `line` | Add line overlay; legacy alias for a line-shaped overlay. |
| `freehand` | Add freehand path overlay. |
| `whiteout` | Add visual whiteout overlay. |
| `redaction` | Add visual redaction overlay; not sanitizing redaction. |
| `editOriginalText` | Rewrite simple Base14 original text or perform native move. |
| `editOriginalTextRebake` | Re-subset and rebake supported embedded TrueType text. |
| `editOriginalShape` | Rewrite supported original rectangle/ellipse shape operators. |
| `deleteOriginalObject` | Remove a targetable original object from its source content stream. |
| `visualOriginalObject` | Whiteout/move complex original objects through visual fallback. |

Unknown operation types are rejected. Backwards-incompatible changes require a new schema file and a protocol version bump.

## Local Telemetry

When `OKULAR_PDF_EDIT_TELEMETRY=1`, the helper appends local JSONL events to:

```text
~/.cache/okular-pdf-edit/edits.log
```

Each line contains `ts`, `command`, `page`, `op_type`, `ms`, `bytes_added`, `fallback_kind`, and `error`. No PDF path, text content, credentials, or remote upload is recorded.

## Schemas

- `docs/edit-protocol/v1.schema.json`: current envelope and broad operation validation.
- Future `v2` and later schemas must be added beside `v1` and advertised by `okular-pdf-edit info`.
