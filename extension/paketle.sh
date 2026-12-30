#!/bin/sh
# Eklentiyi hazırlar: dist/kepce-firefox.xpi (Zen, Firefox) ve dist/chrome (klasörden yüklenir).
set -e
cd "$(dirname "$0")"
for target in firefox chrome; do
  rm -rf "dist/$target"
  mkdir -p "dist/$target"
  cp src/* "dist/$target/"
  cp "manifest.$target.json" "dist/$target/manifest.json"
done
rm -f dist/kepce-firefox.xpi
(cd dist/firefox && zip -q -X ../kepce-firefox.xpi *)
echo "Hazır: $PWD/dist"
