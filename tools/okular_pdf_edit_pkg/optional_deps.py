"""Optional runtime dependencies, lazily resolved.

The helper supports three optional libraries: `fontTools`, `pymupdf` (PyMuPDF),
and `ocrmypdf`. Importing each takes hundreds of ms (PyMuPDF in particular
pulls a large native library), so we resolve them on first attribute access
via PEP 562 `__getattr__`. The result is cached on the module so subsequent
accesses skip the import.

Tests override individual deps by setting the attribute directly:

    from okular_pdf_edit_pkg import optional_deps
    optional_deps.pymupdf = None  # mocks unavailable

Setting an attribute shadows the lazy resolver because module-level
`__getattr__` only runs when the attribute is *not* present in the module's
namespace.

Important: do NOT use `from .optional_deps import TTFont` (or pymupdf/ocrmypdf)
anywhere in the package. That triggers the lazy resolver eagerly at import
time, defeating the purpose. Always go via `optional_deps.TTFont` from inside
function bodies.
"""

import sys
from importlib import import_module

_module = sys.modules[__name__]


def _resolve(name, dotted):
    try:
        if "." in dotted:
            base, attr = dotted.rsplit(".", 1)
            mod = import_module(base)
            value = getattr(mod, attr, None)
        else:
            value = import_module(dotted)
    except ImportError:
        value = None
    setattr(_module, name, value)
    return value


def __getattr__(name):
    if name == "TTFont":
        return _resolve("TTFont", "fontTools.ttLib.TTFont")
    if name == "pymupdf":
        value = _resolve("pymupdf", "pymupdf")
        if value is None:
            value = _resolve("pymupdf", "fitz")  # Compatibility with older PyMuPDF.
        return value
    if name == "ocrmypdf":
        return _resolve("ocrmypdf", "ocrmypdf")
    raise AttributeError(f"module {_module.__name__!r} has no attribute {name!r}")
