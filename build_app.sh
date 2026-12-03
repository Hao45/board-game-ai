#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"

APP_NAME="弈策AI棋盘"
APP_DIR="dist/${APP_NAME}.app"
CONTENTS="${APP_DIR}/Contents"
MACOS_DIR="${CONTENTS}/MacOS"
RES_DIR="${CONTENTS}/Resources"

echo "[1/5] Building native C++17 board engine (-O3)..."
./build.sh

echo "[2/5] Preparing .app bundle structure..."
rm -rf "${APP_DIR}"
mkdir -p "${MACOS_DIR}" "${RES_DIR}"

echo "[3/5] Compiling native macOS Cocoa + WKWebView launcher..."
clang++ -std=c++17 -O2 -fobjc-arc \
    -framework Cocoa -framework WebKit \
    -o "${MACOS_DIR}/YiceBoardAI" \
    mac/AppMain.mm

echo "[4/5] Generating high-resolution macOS AppIcon.icns..."
TMP_ICON_DIR="dist/icon_tmp"
rm -rf "${TMP_ICON_DIR}"
mkdir -p "${TMP_ICON_DIR}/AppIcon.iconset"
clang++ -O2 -fobjc-arc -framework Cocoa -o "${TMP_ICON_DIR}/make_icon" mac/make_icon.mm
"${TMP_ICON_DIR}/make_icon" "${TMP_ICON_DIR}/icon_1024.png"

for sz in 16 32 64 128 256 512; do
    sips -z "${sz}" "${sz}" "${TMP_ICON_DIR}/icon_1024.png" --out "${TMP_ICON_DIR}/icon_${sz}.png" >/dev/null
done
cp "${TMP_ICON_DIR}/icon_1024.png" "${TMP_ICON_DIR}/icon_1024_r.png"

python3 - "${TMP_ICON_DIR}" "${RES_DIR}/AppIcon.icns" <<'PY'
import os, struct, sys

src_dir, out_icns = sys.argv[1], sys.argv[2]
# Official macOS PNG-in-ICNS OSType chunks (supported natively since OS X 10.8 -> macOS 15+)
specs = [
    (b"icp4", "icon_16.png"),     # 16x16
    (b"icp5", "icon_32.png"),     # 32x32
    (b"icp6", "icon_64.png"),     # 64x64
    (b"ic07", "icon_128.png"),    # 128x128
    (b"ic08", "icon_256.png"),    # 256x256
    (b"ic09", "icon_512.png"),    # 512x512
    (b"ic10", "icon_1024_r.png"), # 1024x1024 (512@2x)
    (b"ic11", "icon_32.png"),     # 16@2x
    (b"ic12", "icon_64.png"),     # 32@2x
    (b"ic13", "icon_256.png"),    # 128@2x
    (b"ic14", "icon_512.png"),    # 256@2x
]
chunks = []
for tag, fname in specs:
    with open(os.path.join(src_dir, fname), "rb") as f:
        data = f.read()
    chunks.append(tag + struct.pack(">I", 8 + len(data)) + data)
body = b"".join(chunks)
with open(out_icns, "wb") as out:
    out.write(b"icns" + struct.pack(">I", 8 + len(body)) + body)
PY
rm -rf "${TMP_ICON_DIR}" "dist/.icon_tmp"

echo "[5/5] Bundling engine, server, web assets, and signing..."
cp mac/Info.plist "${CONTENTS}/Info.plist"
cp board_engine "${RES_DIR}/board_engine"
chmod +x "${RES_DIR}/board_engine"
cp server.py "${RES_DIR}/server.py"
cp -R web "${RES_DIR}/web"

if [ -x "./pikafish" ] && [ -f "./pikafish.nnue" ]; then
    echo "      Bundling Pikafish NNUE engine + network..."
    cp pikafish "${RES_DIR}/pikafish"
    chmod +x "${RES_DIR}/pikafish"
    cp pikafish.nnue "${RES_DIR}/pikafish.nnue"
fi

# Ad-hoc sign so macOS Apple Silicon launches cleanly without code-signature errors
codesign --force --deep --sign - "${APP_DIR}"

echo "App bundle built successfully: $(pwd)/${APP_DIR}"
