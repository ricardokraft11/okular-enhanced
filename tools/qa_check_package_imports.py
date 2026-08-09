#!/usr/bin/python3.14
"""Find names referenced in package modules but not defined/imported.

Walks each .py in tools/okular_pdf_edit_pkg/, collects names defined or
imported, then walks the AST to find Name nodes loaded but not in scope.
Reports unresolved names per module.
"""

import ast
from pathlib import Path

PKG = Path(__file__).resolve().parent / "okular_pdf_edit_pkg"

# Names always available in Python (subset of builtins we expect to use).
BUILTINS = set(dir(__builtins__)) | {
    "isinstance", "issubclass", "hasattr", "getattr", "setattr", "callable",
    "min", "max", "sum", "abs", "any", "all", "len", "list", "dict", "set",
    "tuple", "frozenset", "str", "int", "float", "bool", "bytes", "bytearray",
    "object", "type", "range", "enumerate", "zip", "map", "filter", "sorted",
    "reversed", "iter", "next", "print", "open", "input", "vars", "dir",
    "id", "hash", "repr", "format", "ord", "chr", "hex", "oct", "bin", "round",
    "pow", "divmod", "complex", "True", "False", "None", "Exception",
    "ValueError", "TypeError", "KeyError", "IndexError", "AttributeError",
    "RuntimeError", "FileNotFoundError", "PermissionError", "NotImplementedError",
    "StopIteration", "ZeroDivisionError", "OverflowError", "OSError",
    "ArithmeticError", "AssertionError", "LookupError", "ImportError",
    "ModuleNotFoundError", "EOFError", "GeneratorExit", "KeyboardInterrupt",
    "MemoryError", "NameError", "RecursionError", "SystemExit", "UnicodeError",
    "UnicodeDecodeError", "UnicodeEncodeError", "Warning", "DeprecationWarning",
    "FutureWarning", "ImportWarning", "RuntimeWarning", "UserWarning",
    "PendingDeprecationWarning", "ResourceWarning",
    "__name__", "__file__", "__doc__", "__package__", "__loader__", "__spec__",
    "__builtins__", "__import__", "self", "cls",
    "staticmethod", "classmethod", "property",
}


class Scope:
    """A simple lexical scope analyzer."""

    def __init__(self):
        self.defined: set[str] = set()
        self.referenced: set[str] = set()


def collect_top_level_names(tree: ast.Module) -> set[str]:
    """Names defined at module level (functions, classes, assignments, imports)."""
    names = set()
    for node in tree.body:
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
            names.add(node.name)
        elif isinstance(node, ast.Assign):
            for target in node.targets:
                if isinstance(target, ast.Name):
                    names.add(target.id)
                elif isinstance(target, (ast.Tuple, ast.List)):
                    for elt in target.elts:
                        if isinstance(elt, ast.Name):
                            names.add(elt.id)
        elif isinstance(node, ast.AnnAssign) and isinstance(node.target, ast.Name):
            names.add(node.target.id)
        elif isinstance(node, ast.Import):
            for alias in node.names:
                names.add(alias.asname or alias.name.split(".")[0])
        elif isinstance(node, ast.ImportFrom):
            for alias in node.names:
                if alias.name == "*":
                    continue
                names.add(alias.asname or alias.name)
        elif isinstance(node, ast.Try):
            for sub in ast.walk(node):
                if isinstance(sub, ast.Assign):
                    for t in sub.targets:
                        if isinstance(t, ast.Name):
                            names.add(t.id)
                elif isinstance(sub, ast.Import):
                    for a in sub.names:
                        names.add(a.asname or a.name.split(".")[0])
                elif isinstance(sub, ast.ImportFrom):
                    for a in sub.names:
                        if a.name != "*":
                            names.add(a.asname or a.name)
    return names


def collect_referenced_names(tree: ast.Module) -> set[str]:
    """All Name nodes loaded anywhere in the module."""
    names = set()
    for node in ast.walk(tree):
        if isinstance(node, ast.Name) and isinstance(node.ctx, ast.Load):
            names.add(node.id)
        # Function args become defined within their scope; ignore for
        # simplicity — this is a coarse check.
    return names


def collect_all_definitions(tree: ast.Module) -> set[str]:
    """All names assigned anywhere (including in nested scopes)."""
    names = set()
    for node in ast.walk(tree):
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
            names.add(node.name)
            # Function args
            if hasattr(node, "args"):
                for arg in node.args.args + node.args.kwonlyargs:
                    names.add(arg.arg)
                if node.args.vararg:
                    names.add(node.args.vararg.arg)
                if node.args.kwarg:
                    names.add(node.args.kwarg.arg)
        elif isinstance(node, ast.Lambda):
            for arg in node.args.args + node.args.kwonlyargs:
                names.add(arg.arg)
        elif isinstance(node, ast.Name) and isinstance(node.ctx, ast.Store):
            names.add(node.id)
        elif isinstance(node, ast.For) and isinstance(node.target, ast.Name):
            names.add(node.target.id)
        elif isinstance(node, ast.For) and isinstance(node.target, (ast.Tuple, ast.List)):
            for elt in node.target.elts:
                if isinstance(elt, ast.Name):
                    names.add(elt.id)
        elif isinstance(node, ast.comprehension):
            if isinstance(node.target, ast.Name):
                names.add(node.target.id)
            elif isinstance(node.target, (ast.Tuple, ast.List)):
                for elt in node.target.elts:
                    if isinstance(elt, ast.Name):
                        names.add(elt.id)
        elif isinstance(node, ast.ExceptHandler) and node.name:
            names.add(node.name)
        elif isinstance(node, ast.Import):
            for alias in node.names:
                names.add(alias.asname or alias.name.split(".")[0])
        elif isinstance(node, ast.ImportFrom):
            for alias in node.names:
                if alias.name != "*":
                    names.add(alias.asname or alias.name)
        elif isinstance(node, ast.withitem) and isinstance(node.optional_vars, ast.Name):
            names.add(node.optional_vars.id)
    return names


def main():
    issues = {}
    for path in sorted(PKG.rglob("*.py")):
        rel = path.relative_to(PKG.parent)
        text = path.read_text()
        try:
            tree = ast.parse(text)
        except SyntaxError as exc:
            print(f"{rel}: SYNTAX ERROR — {exc}")
            continue
        defined = collect_all_definitions(tree)
        referenced = collect_referenced_names(tree)
        unresolved = referenced - defined - BUILTINS
        if unresolved:
            issues[str(rel)] = sorted(unresolved)

    if not issues:
        print("All names resolved.")
        return 0

    for module, names in issues.items():
        print(f"\n{module}:")
        for name in names:
            print(f"  {name}")
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
