"""Text encoding for Phase A subset rebake operations."""

from enum import Enum


class EncodingStrategy(Enum):
    WINANSI = "winansi"
    MACROMAN = "macroman"
    IDENTITY_H = "identity_h"
    CUSTOM_DIFFERENCES = "differences"


class UnencodableError(ValueError):
    def __init__(self, unicode_codepoint, message=None):
        self.unicode_codepoint = int(unicode_codepoint)
        super().__init__(message or f"U+{self.unicode_codepoint:04X} is not encodable with this subset")


def encode_text(text, subset, strategy):
    strategy = strategy if isinstance(strategy, EncodingStrategy) else EncodingStrategy(str(strategy))
    encoded = bytearray()
    for char in str(text):
        codepoint = ord(char)
        if codepoint not in subset.unicodes_present:
            raise UnencodableError(codepoint)
        if strategy == EncodingStrategy.WINANSI:
            try:
                encoded.extend(char.encode("cp1252"))
            except UnicodeEncodeError as exc:
                raise UnencodableError(codepoint) from exc
        else:
            raise UnencodableError(codepoint, f"encoding strategy {strategy.value!r} is not implemented in Phase A")
    return bytes(encoded)
