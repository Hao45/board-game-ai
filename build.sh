#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
echo "Compiling native C++17 board game engines (-O3)..."
clang++ -std=c++17 -O3 -Wall -Wextra -Wno-unused-function -o board_engine engine/main.cpp
echo "Build complete: $(pwd)/board_engine"
