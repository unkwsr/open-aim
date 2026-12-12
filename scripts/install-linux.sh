#!/usr/bin/env bash
set -euo pipefail

if [[ "$(uname -s)" != Linux ]]; then
  echo "openVaim's Linux installer only runs on Linux." >&2
  exit 1
fi
for command in curl python3 sha256sum; do
  if ! command -v "$command" >/dev/null 2>&1; then
    echo "Missing required command: $command" >&2
    exit 1
  fi
done

desktop_name="${XDG_CURRENT_DESKTOP:-${DESKTOP_SESSION:-unknown}}"
desktop_key="$(printf '%s' "$desktop_name" | tr '[:upper:]' '[:lower:]')"
case "$desktop_key" in
  *kde*|*plasma*) desktop_name="KDE Plasma" ;;
  *gnome*) desktop_name="GNOME" ;;
  *xfce*) desktop_name="Xfce" ;;
  *cinnamon*) desktop_name="Cinnamon" ;;
  *mate*) desktop_name="MATE" ;;
  *lxqt*) desktop_name="LXQt" ;;
  *cosmic*) desktop_name="COSMIC" ;;
esac
echo "Detected desktop: $desktop_name"

temporary_dir="$(mktemp -d)"
trap 'rm -rf "$temporary_dir"' EXIT
curl --fail --location --silent --show-error \
  https://api.github.com/repos/unkwsr/open-aim/releases/latest \
  --output "$temporary_dir/release.json"
asset_info="$(python3 - "$temporary_dir/release.json" <<'PY'
import json, re, sys

with open(sys.argv[1], encoding="utf-8") as source:
    release = json.load(source)
version = release.get("tag_name", "").removeprefix("v")
asset_name = f"openVaim-{version}.AppImage"
asset = next((item for item in release.get("assets", []) if item.get("name") == asset_name and item.get("state") == "uploaded"), None)
if not asset:
    raise SystemExit("The latest GitHub release has no Linux AppImage yet. Check back after its Linux build is published.")
url = asset.get("browser_download_url", "")
digest = asset.get("digest", "")
expected = f"https://github.com/unkwsr/open-aim/releases/download/{release['tag_name']}/{asset_name}"
if url != expected or not re.fullmatch(r"sha256:[a-f0-9]{64}", digest):
    raise SystemExit("The Linux release download is missing its official URL or SHA-256 digest.")
print(url)
print(digest.removeprefix("sha256:"))
PY
)"
mapfile -t asset_fields <<< "$asset_info"
asset_url="${asset_fields[0]}"
asset_sha256="${asset_fields[1]}"
curl --fail --location --silent --show-error "$asset_url" --output "$temporary_dir/openVaim.AppImage"
printf '%s  %s\n' "$asset_sha256" "$temporary_dir/openVaim.AppImage" | sha256sum --check --status
chmod 755 "$temporary_dir/openVaim.AppImage"

data_home="${XDG_DATA_HOME:-$HOME/.local/share}"
install_dir="$HOME/.local/opt/openvaim"
applications_dir="$data_home/applications"
icons_dir="$data_home/icons/hicolor/256x256/apps"
mkdir -p "$install_dir" "$applications_dir" "$icons_dir"
curl --fail --location --silent --show-error \
  https://raw.githubusercontent.com/unkwsr/open-aim/linux/app/build/icon.png \
  --output "$temporary_dir/openvaim.png"
mv "$temporary_dir/openVaim.AppImage" "$install_dir/openVaim.AppImage"
mv "$temporary_dir/openvaim.png" "$icons_dir/openvaim.png"

desktop_exec="$(python3 - "$install_dir/openVaim.AppImage" <<'PY'
import sys
print('"' + sys.argv[1].replace('\\', '\\\\').replace('"', '\\"').replace('%', '%%') + '"')
PY
)"
cat > "$applications_dir/openvaim.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=openVaim
Comment=VALORANT aim trainer
Exec=$desktop_exec
Icon=openvaim
Terminal=false
Categories=Game;
StartupWMClass=openVaim
EOF
chmod 644 "$applications_dir/openvaim.desktop"

if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database "$applications_dir" >/dev/null 2>&1 || true
fi
case "$desktop_key" in
  *kde*|*plasma*)
    if command -v kbuildsycoca6 >/dev/null 2>&1; then kbuildsycoca6 --noincremental >/dev/null 2>&1 || true
    elif command -v kbuildsycoca5 >/dev/null 2>&1; then kbuildsycoca5 --noincremental >/dev/null 2>&1 || true
    fi
    ;;
esac
echo "Installed openVaim for $desktop_name. Find it in your applications menu."
