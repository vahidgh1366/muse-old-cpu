#!/usr/bin/env bash
# Muse for Ubuntu — one-command installer
#
#   curl -fsSL https://raw.githubusercontent.com/vahidgh1366/muse-old-cpu/main/linux/install.sh | bash
#
# Installs a native, independent Muse window (GTK3 + WebKitGTK).
# No Chrome, no Edge, no Electron. The app itself is installed for the
# current user only (~/.local); sudo is used just for system libraries.
set -euo pipefail

REPO="vahidgh1366/muse-old-cpu"
TARBALL="https://github.com/${REPO}/archive/refs/heads/main.tar.gz"
BIN_DIR="${HOME}/.local/bin"
APP_DIR="${HOME}/.local/share/applications"
ICON_DIR="${HOME}/.local/share/icons/hicolor/256x256/apps"

say() { printf '\n==> %s\n' "$*"; }

if [ "$(uname -s)" != "Linux" ]; then
  echo "این نصب‌کننده فقط برای Ubuntu/Linux است." >&2
  exit 1
fi
if ! command -v apt-get >/dev/null 2>&1; then
  echo "apt-get پیدا نشد؛ این نسخه برای Ubuntu/Debian ساخته شده است." >&2
  exit 1
fi

# --- system libraries (runtime + build) -------------------------------
if [ "${MUSE_UBUNTU_SKIP_APT:-0}" != "1" ]; then
  say "نصب کتابخانه‌های سیستمی Ubuntu (رمز sudo ممکن است خواسته شود)…"
  # WebKitGTK package name differs between Ubuntu releases.
  WEBKIT_DEV="libwebkit2gtk-4.1-dev"
  if ! apt-cache show "$WEBKIT_DEV" >/dev/null 2>&1; then
    WEBKIT_DEV="libwebkit2gtk-4.0-dev"
  fi
  sudo apt-get update
  sudo DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    build-essential pkg-config curl ca-certificates \
    libgtk-3-dev "$WEBKIT_DEV"
fi

# --- source ------------------------------------------------------------
WORK=""
cleanup() { [ -n "$WORK" ] && rm -rf "$WORK"; }
trap cleanup EXIT

SCRIPT_DIR=""
if [ -n "${BASH_SOURCE[0]:-}" ] && [ -f "$(dirname "${BASH_SOURCE[0]}")/src/main.c" ]; then
  SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
fi

if [ -n "${MUSE_UBUNTU_SOURCE_DIR:-}" ]; then
  SRC="$MUSE_UBUNTU_SOURCE_DIR"
elif [ -n "$SCRIPT_DIR" ]; then
  SRC="$SCRIPT_DIR"
else
  say "دانلود سورس از GitHub…"
  WORK="$(mktemp -d)"
  curl -fsSL "$TARBALL" -o "$WORK/source.tar.gz"
  tar -xzf "$WORK/source.tar.gz" -C "$WORK"
  SRC="$(find "$WORK" -maxdepth 1 -type d -name 'muse-old-cpu-*' | head -n1)/linux"
  if [ -z "$SRC" ] || [ ! -f "$SRC/src/main.c" ]; then
    echo "دانلود سورس از GitHub کامل نشد." >&2
    exit 1
  fi
fi

# --- build -------------------------------------------------------------
say "ساخت برنامه روی همین سیستم (سازگار با پردازنده‌های قدیمی)…"
make -C "$SRC" clean >/dev/null
make -C "$SRC"

# --- install for this user ---------------------------------------------
say "نصب برنامه و آیکن…"
mkdir -p "$BIN_DIR" "$APP_DIR" "$ICON_DIR"
install -m 0755 "$SRC/muse-ubuntu" "$BIN_DIR/muse-ubuntu"

if [ -f "$SRC/../assets/muse-icon.svg" ]; then
  mkdir -p "${HOME}/.local/share/icons/hicolor/scalable/apps"
  cp "$SRC/../assets/muse-icon.svg" "${HOME}/.local/share/icons/hicolor/scalable/apps/muse-ubuntu.svg"
elif [ -f "$SRC/assets/muse-icon.svg" ]; then
  mkdir -p "${HOME}/.local/share/icons/hicolor/scalable/apps"
  cp "$SRC/assets/muse-icon.svg" "${HOME}/.local/share/icons/hicolor/scalable/apps/muse-ubuntu.svg"
fi

cat > "$APP_DIR/muse-ubuntu.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Muse
Comment=Independent Muse desktop window (unofficial)
Exec=${BIN_DIR}/muse-ubuntu
Icon=muse-ubuntu
Terminal=false
Categories=Network;InstantMessaging;
StartupWMClass=io.github.vahidgh1366.MuseUbuntu
EOF
chmod 0644 "$APP_DIR/muse-ubuntu.desktop"

# Desktop shortcut as well as the app-grid entry.
DESKTOP_DIR="$(xdg-user-dir DESKTOP 2>/dev/null || echo "${HOME}/Desktop")"
if [ -d "$DESKTOP_DIR" ]; then
  cp "$APP_DIR/muse-ubuntu.desktop" "$DESKTOP_DIR/muse-ubuntu.desktop"
  chmod 0755 "$DESKTOP_DIR/muse-ubuntu.desktop"
  command -v gio >/dev/null 2>&1 && \
    gio set "$DESKTOP_DIR/muse-ubuntu.desktop" metadata::trusted true \
      >/dev/null 2>&1 || true
fi

# System-wide entry too, so Muse shows in the app grid / start menu
# for every user (and when the installer itself runs as root).
SUDO=""
if [ "$(id -u)" != "0" ]; then
  SUDO="sudo"
fi
if $SUDO true 2>/dev/null; then
  $SUDO install -m 0755 "$SRC/muse-ubuntu" /usr/local/bin/muse-ubuntu
  $SUDO mkdir -p /usr/share/applications \
    /usr/share/icons/hicolor/256x256/apps
  if [ -f "${HOME}/.local/share/icons/hicolor/scalable/apps/muse-ubuntu.svg" ]; then
    $SUDO mkdir -p /usr/share/icons/hicolor/scalable/apps
    $SUDO install -m 0644 "${HOME}/.local/share/icons/hicolor/scalable/apps/muse-ubuntu.svg" \
      /usr/share/icons/hicolor/scalable/apps/muse-ubuntu.svg
  fi
  sed 's|^Exec=.*|Exec=/usr/local/bin/muse-ubuntu|' \
    "$APP_DIR/muse-ubuntu.desktop" | \
    $SUDO tee /usr/share/applications/muse-ubuntu.desktop >/dev/null
  $SUDO chmod 0644 /usr/share/applications/muse-ubuntu.desktop
  command -v update-desktop-database >/dev/null 2>&1 && \
    $SUDO update-desktop-database /usr/share/applications \
      >/dev/null 2>&1 || true
  command -v gtk-update-icon-cache >/dev/null 2>&1 && \
    $SUDO gtk-update-icon-cache -f -t /usr/share/icons/hicolor \
      >/dev/null 2>&1 || true
  if [ -n "${DESKTOP_DIR:-}" ] && [ -f "$DESKTOP_DIR/muse-ubuntu.desktop" ]; then
    sed -i 's|^Exec=.*|Exec=/usr/local/bin/muse-ubuntu|' \
      "$DESKTOP_DIR/muse-ubuntu.desktop" || true
  fi
fi

command -v update-desktop-database >/dev/null 2>&1 && \
  update-desktop-database "$APP_DIR" >/dev/null 2>&1 || true
command -v gtk-update-icon-cache >/dev/null 2>&1 && \
  gtk-update-icon-cache -f -t "${HOME}/.local/share/icons/hicolor" >/dev/null 2>&1 || true

# Pin to the Ubuntu dock (favorites) so the icon is visible right away.
if command -v gsettings >/dev/null 2>&1 && command -v python3 >/dev/null 2>&1; then
  python3 - <<'PYEOF' >/dev/null 2>&1 || true
import ast, subprocess
try:
    out = subprocess.check_output(
        ["gsettings", "get", "org.gnome.shell", "favorite-apps"],
        text=True).strip()
    apps = ast.literal_eval(out) if out.startswith("[") else []
    if "muse-ubuntu.desktop" not in apps:
        apps.append("muse-ubuntu.desktop")
        subprocess.check_call(
            ["gsettings", "set", "org.gnome.shell", "favorite-apps",
             str(apps)])
except Exception:
    pass
PYEOF
fi

"$BIN_DIR/muse-ubuntu" --version

say "نصب تمام شد ✅"
echo "آیکن Muse در منوی برنامه‌های Ubuntu آمده است؛ از ترمینال هم با دستور muse-ubuntu باز می‌شود."
echo "پروکسی: خودکار پیدا می‌شود؛ فقط v2ray را روشن کن و برنامه را باز کن."
echo "حذف:  curl -fsSL https://raw.githubusercontent.com/${REPO}/main/linux/uninstall.sh | bash"
