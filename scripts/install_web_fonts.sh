#!/usr/bin/env bash
set -euo pipefail

# Install Microsoft TrueType Core Fonts for the Web + Curated Google Web Fonts Pack
# onto the build host so image/build_wb_assets.py stages them into SYS:Fonts/
# with full Amiga .otag descriptors. (Proprietary MS TTFs are NOT committed to Git.)

PKGS=(
    ttf-mscorefonts-installer cabextract
    fonts-crosextra-carlito fonts-crosextra-caladea
    fonts-roboto fonts-open-sans fonts-lato fonts-montserrat
    fonts-inter fonts-ubuntu fonts-firacode fonts-jetbrains-mono
    fonts-inconsolata fonts-noto-mono fonts-ebgaramond fonts-paratype
)
MISSING=()
for p in "${PKGS[@]}"; do
    if ! dpkg -s "$p" >/dev/null 2>&1; then
        MISSING+=("$p")
    fi
done
if [ "${#MISSING[@]}" -gt 0 ]; then
    echo "[web-fonts] Accepting MS Core Fonts EULA and installing missing apt font packages: ${MISSING[*]}"
    echo "ttf-mscorefonts-installer msttcorefonts/accepted-mscorefonts-eula select true" | sudo debconf-set-selections
    if ! apt-cache show "${MISSING[@]}" >/dev/null 2>&1; then
        sudo DEBIAN_FRONTEND=noninteractive apt-get -o APT::Update::Post-Invoke-Success::= update -qq
    fi
    sudo DEBIAN_FRONTEND=noninteractive apt-get -o DPkg::Post-Invoke::= install -y --no-install-recommends "${MISSING[@]}"
else
    echo "[web-fonts] All apt font packages already installed."
fi

GF_DIR="/usr/local/share/fonts/google-web-fonts"
sudo mkdir -p "$GF_DIR"

echo "[web-fonts] Downloading additional static Google Web Fonts from github.com/google/fonts..."
download_gf() {
    local rel="$1"
    local out="$2"
    local url="https://github.com/google/fonts/raw/main/${rel}"
    if [ ! -s "${GF_DIR}/${out}" ]; then
        if sudo curl -fsSL --max-time 30 "$url" -o "${GF_DIR}/${out}.tmp"; then
            sudo mv "${GF_DIR}/${out}.tmp" "${GF_DIR}/${out}"
            echo "  OK  ${out}"
        else
            sudo rm -f "${GF_DIR}/${out}.tmp"
            echo "  SKIP ${out} (not available at ${rel})"
        fi
    else
        echo "  HAVE ${out}"
    fi
}

# Poppins (OFL)
download_gf "ofl/poppins/Poppins-Regular.ttf"          "Poppins-Regular.ttf"
download_gf "ofl/poppins/Poppins-Bold.ttf"             "Poppins-Bold.ttf"
download_gf "ofl/poppins/Poppins-Italic.ttf"           "Poppins-Italic.ttf"
download_gf "ofl/poppins/Poppins-BoldItalic.ttf"       "Poppins-BoldItalic.ttf"
# Source Sans 3 / Nunito / Work Sans / Oswald / Raleway / Merriweather / Playfair / Lora
download_gf "ofl/sourcesans3/SourceSans3%5Bwght%5D.ttf" "SourceSans3.ttf"
download_gf "ofl/oswald/Oswald%5Bwght%5D.ttf"           "Oswald.ttf"
download_gf "ofl/raleway/Raleway%5Bwght%5D.ttf"         "Raleway.ttf"
download_gf "ofl/nunito/Nunito%5Bwght%5D.ttf"           "Nunito.ttf"
download_gf "ofl/worksans/WorkSans%5Bwght%5D.ttf"       "WorkSans.ttf"
download_gf "ofl/lora/Lora%5Bwght%5D.ttf"               "Lora.ttf"
download_gf "ofl/playfairdisplay/PlayfairDisplay%5Bwght%5D.ttf" "PlayfairDisplay.ttf"
download_gf "ofl/merriweather/Merriweather%5Bopsz%2Cwdth%2Cwght%5D.ttf" "Merriweather.ttf"
download_gf "ofl/notosans/NotoSans%5Bwdth%2Cwght%5D.ttf"        "NotoSans.ttf"
download_gf "ofl/notoserif/NotoSerif%5Bwdth%2Cwght%5D.ttf"      "NotoSerif.ttf"

sudo fc-cache -f >/dev/null 2>&1 || true
echo "[web-fonts] Done! MS Core Fonts + Google Web Fonts installed."
ls -lh "$GF_DIR"
