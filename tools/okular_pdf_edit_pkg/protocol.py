"""Versioned JSON protocol metadata for the Okular PDF edit helper."""

from pathlib import Path


HELPER_VERSION = "0.9.1-text-selection"
CURRENT_PROTOCOL_VERSION = 1
SUPPORTED_PROTOCOL_VERSIONS = [1]

SUPPORTED_OPERATION_TYPES = {
    "deleteoriginalobject",
    "editoriginalshape",
    "editoriginalimage",
    "editoriginaltext",
    "editoriginaltextrebake",
    "freehand",
    "image",
    "line",
    "redaction",
    "shape",
    "text",
    "visualoriginalobject",
    "whiteout",
}


def schema_directory():
    package_path = Path(__file__).resolve()
    candidates = [
        package_path.parents[2] / "docs" / "edit-protocol",
        package_path.parents[1] / "docs" / "edit-protocol",
        Path.home() / ".local" / "share" / "okular-ai" / "docs" / "edit-protocol",
    ]
    for candidate in candidates:
        if candidate.is_dir():
            return candidate
    return candidates[0]


def schema_path(version=CURRENT_PROTOCOL_VERSION):
    return schema_directory() / f"v{int(version)}.schema.json"


def normalize_operation_type(operation):
    return str(operation.get("type", "") or "").strip().lower()


def operation_fallback_kind(operation):
    op_type = normalize_operation_type(operation)
    if op_type == "visualoriginalobject" or bool(operation.get("visualFallback")):
        return "visual"
    if op_type == "editoriginaltextrebake":
        return "rebake"
    if op_type in {"editoriginaltext", "editoriginalshape", "editoriginalimage", "deleteoriginalobject"}:
        return "native"
    return "overlay"


def validate_operations_payload(data):
    if not isinstance(data, dict):
        raise ValueError("operations payload must be a JSON object")

    version = int(data.get("version", CURRENT_PROTOCOL_VERSION))
    if version not in SUPPORTED_PROTOCOL_VERSIONS:
        raise ValueError("unsupported operations version")

    operations = data.get("operations", [])
    if not isinstance(operations, list) or not operations:
        raise ValueError("operations must contain at least one operation")

    for index, operation in enumerate(operations):
        if not isinstance(operation, dict):
            raise ValueError(f"operation {index} must be a JSON object")
        op_type = normalize_operation_type(operation)
        if op_type not in SUPPORTED_OPERATION_TYPES:
            raise ValueError(f"operation {index} has unsupported type: {operation.get('type')!r}")
        if int(operation.get("page", 1) or 1) < 1:
            raise ValueError(f"operation {index} has invalid page")
    return version, operations


def protocol_info():
    schema_dir = schema_directory()
    schemas = {}
    for version in SUPPORTED_PROTOCOL_VERSIONS:
        path = schema_path(version)
        schemas[str(version)] = str(path) if path.is_file() else ""
    return {
        "helperVersion": HELPER_VERSION,
        "protocol": {
            "currentVersion": CURRENT_PROTOCOL_VERSION,
            "supportedVersions": SUPPORTED_PROTOCOL_VERSIONS,
            "schemas": schemas,
        },
    }
