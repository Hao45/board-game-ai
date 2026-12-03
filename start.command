#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"

# Rebuild native engine automatically if missing or sources are newer
if [ ! -x "./board_engine" ] || \
   [ "engine/main.cpp" -nt "./board_engine" ] || \
   [ "engine/xiangqi.hpp" -nt "./board_engine" ] || \
   [ "engine/gomoku.hpp" -nt "./board_engine" ] || \
   [ "engine/checkers.hpp" -nt "./board_engine" ] || \
   [ "engine/common.hpp" -nt "./board_engine" ]; then
    ./build.sh
fi

exec python3 server.py "$@"
