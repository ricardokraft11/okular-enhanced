#!/bin/sh
# SPDX-FileCopyrightText: 2026 Ricardo CSC
# SPDX-License-Identifier: GPL-2.0-or-later

set -eu

root_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
stamp=${OKULAR_PDF_EDIT_SYNC_STAMP:-$(date +%Y%m%d-%H%M%S)}

for base in "$HOME/.local/bin" "$HOME/.local/share/okular-ai"; do
    mkdir -p "$base"

    if [ -f "$base/okular-pdf-edit" ]; then
        cp -a "$base/okular-pdf-edit" "$base/okular-pdf-edit.backup-before-runtime-sync-$stamp"
    fi
    if [ -d "$base/okular_pdf_edit_pkg" ]; then
        cp -a "$base/okular_pdf_edit_pkg" "$base/okular_pdf_edit_pkg.backup-before-runtime-sync-$stamp"
    fi

    install -m 755 "$root_dir/tools/okular-pdf-edit" "$base/okular-pdf-edit"
    rm -rf "$base/okular_pdf_edit_pkg"
    cp -a "$root_dir/tools/okular_pdf_edit_pkg" "$base/okular_pdf_edit_pkg"
    find "$base/okular_pdf_edit_pkg" -type d -name __pycache__ -prune -exec rm -rf {} +
done

printf 'okular-pdf-edit runtime synced: %s\n' "$stamp"
