#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

echo "[1/3] Cloning official Pikafish source..."
rm -rf .pikafish_src
git clone --depth 1 https://github.com/official-pikafish/Pikafish.git .pikafish_src

echo "[2/3] Downloading official pikafish.nnue neural network..."
curl -fL --retry 2 --max-time 240 \
  -o .pikafish_src/src/pikafish.nnue \
  https://github.com/official-pikafish/Networks/releases/download/master-net/pikafish.nnue

echo "[3/3] Compiling Pikafish natively..."
ARCH_TARGET="native"
if [ "$(uname -s)" = "Darwin" ] && [ "$(uname -m)" = "arm64" ]; then
  ARCH_TARGET="apple-silicon"
fi
make -C .pikafish_src/src -j "$(sysctl -n hw.ncpu 2>/dev/null || nproc || echo 4)" build ARCH="${ARCH_TARGET}" COMP=clang

cp .pikafish_src/src/pikafish ./pikafish
cp .pikafish_src/src/pikafish.nnue ./pikafish.nnue
chmod +x ./pikafish
rm -rf .pikafish_src

echo "Pikafish NNUE installed cleanly! Run ./build_app.sh to bundle into macOS app."
