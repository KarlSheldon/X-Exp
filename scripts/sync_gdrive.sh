#!/usr/bin/env bash
set -euo pipefail

# Sync AmigaDev source archive and verified releases to Google Drive AmigaDev/
# NEVER modifies or deletes AmigaDev/Books/ (1_pDP-yugHACCj5zb2Bg620M8ua6wo0LX).

AMIGADEV_ID="1ep0xO00VADvGZq6roLgswfl2EsZjSvX5"
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DRY_RUN=0
USB_IMG=""
VBOX_VDI=""
VBOX_OVA=""
VBOX_ZIP=""
LIVE_ISO=""
VMWARE_ZIP=""
QCOW2_IMG=""
SCREENSHOT=""

while [[ $# -gt 0 ]]; do
  case "$1" in
    --dry-run) DRY_RUN=1; shift ;;
    --usb-img) USB_IMG="$2"; shift 2 ;;
    --vdi) VBOX_VDI="$2"; shift 2 ;;
    --vbox-ova) VBOX_OVA="$2"; shift 2 ;;
    --vbox-zip) VBOX_ZIP="$2"; shift 2 ;;
    --live-iso) LIVE_ISO="$2"; shift 2 ;;
    --vmware-zip) VMWARE_ZIP="$2"; shift 2 ;;
    --qcow2) QCOW2_IMG="$2"; shift 2 ;;
    --screenshot) SCREENSHOT="$2"; shift 2 ;;
    *) echo "Unknown arg: $1" >&2; exit 2 ;;
  esac
done

ensure_folder() {
  local parent_id="$1"
  local name="$2"
  local existing
  existing="$(gdrive readonly ls "$parent_id" --json | python3 -c "
import json, sys
raw = sys.stdin.read().strip()
items = json.loads(raw) if raw else []
for it in items:
    if it.get('name') == '$name' and it.get('mimeType') == 'application/vnd.google-apps.folder':
        print(it['id'])
        break
")"
  if [[ -n "$existing" ]]; then
    echo "$existing"
  elif [[ "$DRY_RUN" -eq 1 ]]; then
    echo "DRY_RUN_FOLDER_$name"
  else
    gdrive mutate mkdir "$name" --parent "$parent_id" >/dev/null
    gdrive readonly ls "$parent_id" --json | python3 -c "
import json, sys
raw = sys.stdin.read().strip()
items = json.loads(raw) if raw else []
for it in items:
    if it.get('name') == '$name' and it.get('mimeType') == 'application/vnd.google-apps.folder':
        print(it['id'])
        break
"
  fi
}

upload_or_update() {
  local parent_id="$1"
  local local_file="$2"
  local base
  base="$(basename "$local_file")"
  if [[ "$DRY_RUN" -eq 1 ]]; then
    echo "[DRY-RUN] Would sync $local_file -> parent $parent_id ($base)"
    return 0
  fi
  local existing
  existing="$(gdrive readonly ls "$parent_id" --json | python3 -c "
import json, sys
raw = sys.stdin.read().strip()
items = json.loads(raw) if raw else []
for it in items:
    if it.get('name') == '$base':
        print(it['id'])
        break
")"
  if [[ -n "$existing" ]]; then
    echo "Updating existing Drive file $base ($existing)..."
    gdrive mutate update "$existing" "$local_file"
  else
    echo "Uploading new Drive file $base to $parent_id..."
    gdrive mutate upload "$local_file" --parent "$parent_id"
  fi
}

echo "Checking Google Drive AmigaDev ($AMIGADEV_ID)..."
gdrive readonly ls "$AMIGADEV_ID" --max 50

SRC_FOLDER_ID="$(ensure_folder "$AMIGADEV_ID" "src")"
REL_FOLDER_ID="$(ensure_folder "$AMIGADEV_ID" "releases")"
echo "src folder ID: $SRC_FOLDER_ID"
echo "releases folder ID: $REL_FOLDER_ID"

TMP_TAR="/tmp/AmigaDev-src-amigados-checkin.tar.gz"
tar --exclude='build' --exclude='.git' --exclude='*.img' --exclude='*.tar.gz' \
    --exclude='*.ova' --exclude='*.vdi' --exclude='*.vmdk' --exclude='*.vbox' --exclude='*.zip' \
    --exclude='*.iso' --exclude='*.qcow2' --exclude='*.vmx' --exclude='*.sha256' \
    -czf "$TMP_TAR" -C "$(dirname "$REPO_ROOT")" "$(basename "$REPO_ROOT")"
sha256sum "$TMP_TAR" > "${TMP_TAR}.sha256"

upload_or_update "$SRC_FOLDER_ID" "$TMP_TAR"
upload_or_update "$SRC_FOLDER_ID" "${TMP_TAR}.sha256"
upload_or_update "$SRC_FOLDER_ID" "$REPO_ROOT/docs/BUILD_WINDOWS_VS.md"
upload_or_update "$SRC_FOLDER_ID" "$REPO_ROOT/docs/INSTALL_USB_HDD.md"
upload_or_update "$SRC_FOLDER_ID" "$REPO_ROOT/docs/VIRTUALBOX_VM.md"
if [[ -f "$REPO_ROOT/docs/VM_FORMATS.md" ]]; then
  upload_or_update "$SRC_FOLDER_ID" "$REPO_ROOT/docs/VM_FORMATS.md"
fi
for ddoc in DEVELOPER_GUIDE.md API_REFERENCE.md DRIVERS_AND_PLUGINS.md TOOLCHAIN_AND_TESTING.md PRINTER_DRIVERS.md MIDI_DRIVER.md SCANNER_DRIVERS.md WEB_BROWSER_AND_SCRIPTING.md MUI_GUIDE.md HIGH_MEMORY.md GDRIVE_CONNECTOR.md PASCAL_GUIDE.md THEMES_GUIDE.md AMINET_SEARCH_GUIDE.md IDE_AND_CONVERTER_GUIDE.md; do
  if [[ -f "$REPO_ROOT/docs/$ddoc" ]]; then
    upload_or_update "$SRC_FOLDER_ID" "$REPO_ROOT/docs/$ddoc"
  fi
done
if [[ -f "$REPO_ROOT/README.md" ]]; then
  upload_or_update "$SRC_FOLDER_ID" "$REPO_ROOT/README.md"
fi
if [[ -d "$REPO_ROOT/docs/pdf" ]]; then
  PDF_FOLDER_ID="$(ensure_folder "$AMIGADEV_ID" "PDF_Manuals")"
  for pf in "$REPO_ROOT"/docs/pdf/*.pdf "$REPO_ROOT"/docs/pdf/catalog.txt; do
    if [[ -f "$pf" ]]; then
      upload_or_update "$PDF_FOLDER_ID" "$pf"
    fi
  done
fi

if [[ -n "$USB_IMG" && -f "$USB_IMG" ]]; then
  sha256sum "$USB_IMG" > "${USB_IMG}.sha256"
  upload_or_update "$REL_FOLDER_ID" "$USB_IMG"
  upload_or_update "$REL_FOLDER_ID" "${USB_IMG}.sha256"
fi

if [[ -n "$VBOX_VDI" && -f "$VBOX_VDI" ]]; then
  sha256sum "$VBOX_VDI" > "${VBOX_VDI}.sha256"
  upload_or_update "$REL_FOLDER_ID" "$VBOX_VDI"
  upload_or_update "$REL_FOLDER_ID" "${VBOX_VDI}.sha256"
fi

if [[ -n "$VBOX_OVA" && -f "$VBOX_OVA" ]]; then
  sha256sum "$VBOX_OVA" > "${VBOX_OVA}.sha256"
  upload_or_update "$REL_FOLDER_ID" "$VBOX_OVA"
  upload_or_update "$REL_FOLDER_ID" "${VBOX_OVA}.sha256"
fi

if [[ -n "$VBOX_ZIP" && -f "$VBOX_ZIP" ]]; then
  sha256sum "$VBOX_ZIP" > "${VBOX_ZIP}.sha256"
  upload_or_update "$REL_FOLDER_ID" "$VBOX_ZIP"
  upload_or_update "$REL_FOLDER_ID" "${VBOX_ZIP}.sha256"
fi

if [[ -n "$LIVE_ISO" && -f "$LIVE_ISO" ]]; then
  sha256sum "$LIVE_ISO" > "${LIVE_ISO}.sha256"
  upload_or_update "$REL_FOLDER_ID" "$LIVE_ISO"
  upload_or_update "$REL_FOLDER_ID" "${LIVE_ISO}.sha256"
fi

if [[ -n "$VMWARE_ZIP" && -f "$VMWARE_ZIP" ]]; then
  sha256sum "$VMWARE_ZIP" > "${VMWARE_ZIP}.sha256"
  upload_or_update "$REL_FOLDER_ID" "$VMWARE_ZIP"
  upload_or_update "$REL_FOLDER_ID" "${VMWARE_ZIP}.sha256"
fi

if [[ -n "$QCOW2_IMG" && -f "$QCOW2_IMG" ]]; then
  sha256sum "$QCOW2_IMG" > "${QCOW2_IMG}.sha256"
  upload_or_update "$REL_FOLDER_ID" "$QCOW2_IMG"
  upload_or_update "$REL_FOLDER_ID" "${QCOW2_IMG}.sha256"
fi

if [[ -n "$SCREENSHOT" && -f "$SCREENSHOT" ]]; then
  upload_or_update "$REL_FOLDER_ID" "$SCREENSHOT"
fi

echo "Sync complete (Books folder untouched)."
