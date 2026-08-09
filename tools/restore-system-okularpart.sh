#!/usr/bin/env sh
set -eu

dst=/usr/lib/qt6/plugins/kf6/parts/okularpart.so
backup=$(ls -1t "${dst}".backup-ricardo-ai-* 2>/dev/null | head -n 1 || true)

if [ -z "$backup" ]; then
    echo "Nenhum backup ${dst}.backup-ricardo-ai-* encontrado." >&2
    exit 1
fi

SUDO_ASKPASS="${SUDO_ASKPASS:-$(dirname "$0")/sudo-askpass-kdialog.sh}" sudo -A install -m 755 "$backup" "$dst"
echo "Restaurado: $backup -> $dst"
