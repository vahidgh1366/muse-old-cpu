#!/usr/bin/env bash
# Muse for Ubuntu — uninstaller
#   curl -fsSL https://raw.githubusercontent.com/vahidgh1366/muse-ubuntu/main/uninstall.sh | bash
# Add --purge to also delete the saved login/session data.
set -euo pipefail

rm -f "${HOME}/.local/bin/muse-ubuntu"
rm -f "${HOME}/.local/share/applications/muse-ubuntu.desktop"
rm -f "${HOME}/.local/share/icons/hicolor/scalable/apps/muse-ubuntu.svg"

if [ "${1:-}" = "--purge" ]; then
  rm -rf "${HOME}/.local/share/muse-ubuntu" \
         "${HOME}/.cache/muse-ubuntu" \
         "${HOME}/.config/muse-ubuntu"
  echo "Muse و داده‌های ورودش حذف شد."
else
  echo "Muse حذف شد. داده‌های ورود نگه داشته شد (برای حذف کامل: uninstall.sh --purge)."
fi

command -v update-desktop-database >/dev/null 2>&1 && \
  update-desktop-database "${HOME}/.local/share/applications" >/dev/null 2>&1 || true
