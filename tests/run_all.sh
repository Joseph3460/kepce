#!/bin/sh
# Derler ve bütün testleri çalıştırır. Kullanım: tests/run_all.sh [derleme klasörü] [sanitizer]
set -e
dir=${1:-build}
cmake -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DKEPCE_SANITIZE="${2:-}" > /dev/null
cmake --build "$dir"
ctest --test-dir "$dir" --output-on-failure -j 8
