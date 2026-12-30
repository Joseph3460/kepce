#!/bin/sh
# Derler ve bütün testleri çalıştırır. Kullanım: tests/run_all.sh [derleme klasörü] [sanitizer]
set -e
dir=${1:-build}
cmake -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DKEPCE_SANITIZE="${2:-}" > /dev/null
cmake --build "$dir"
if [ "${2:-}" = thread ]; then
  reports=$(mktemp -d "$PWD/$dir/tsan.XXXXXX")
  export TSAN_OPTIONS="exitcode=0 log_path=$reports/rapor"
fi
ctest --test-dir "$dir" --output-on-failure -j 8
if [ "${2:-}" = thread ]; then
  python3 tests/check_tsan.py /dev/null $(find "$reports" -type f)
fi
