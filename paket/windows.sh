#!/bin/sh
# Windows için taşınabilir klasör hazırlar (MSYS2 UCRT64 içinde): paket/windows.sh DERLEME HEDEF
set -e
build=$1 out=$2
root=${MINGW_PREFIX:?MSYS2 UCRT64 kabuğunda çalıştır}
rm -rf "$out"
cmake --install "$build" --prefix "$out"
rm -rf "$out/share/applications"

mkdir -p "$out/lib/qml/org" "$out/lib/plugins"
for module in QtQml QtQuick QtCore Qt; do
  [ -d "$root/share/qt6/qml/$module" ] && cp -r "$root/share/qt6/qml/$module" "$out/lib/qml/"
done
cp -r "$root/share/qt6/qml/org/kde" "$out/lib/qml/org/"
for plugin in platforms styles imageformats iconengines tls kf6; do
  [ -d "$root/share/qt6/plugins/$plugin" ] && cp -r "$root/share/qt6/plugins/$plugin" "$out/lib/plugins/"
done
# Kullanılmayan büyük parçalar
rm -rf "$out"/lib/qml/QtQuick/{VirtualKeyboard,Scene2D,Scene3D,Timeline,Studio,Pdf} "$out"/lib/plugins/kf6/{kio,parts,purpose,kded}
find "$out/lib" -name '*.dll.a' -o -name '*.debug' | xargs -r rm -f
printf '[Paths]\nPrefix=..\nPlugins=lib/plugins\nQmlImports=lib/qml\nTranslations=share/translations\n' > "$out/bin/qt.conf"
cp "$root/bin/ffmpeg.exe" "$root/bin/ffprobe.exe" "$out/bin/"

# yt-dlp'nin resmi tek dosyalık sürümü, yayımlanan özetle doğrulanarak
base=https://github.com/yt-dlp/yt-dlp/releases/latest/download
curl -fsSL -o "$out/bin/yt-dlp.exe" "$base/yt-dlp.exe"
sum=$(curl -fsSL "$base/SHA2-256SUMS" | tr -d '\r' | awk '$2=="yt-dlp.exe"{print $1}')
[ -n "$sum" ] && echo "$sum *$out/bin/yt-dlp.exe" | sha256sum -c -

# Gereken DLL'ler: yeni DLL çıkmayana kadar bağımlılıklar izlenir.
while :; do
  before=$(ls "$out/bin" | wc -l)
  find "$out" \( -name '*.exe' -o -name '*.dll' \) ! -name yt-dlp.exe -exec objdump -p {} + 2>/dev/null |
    sed -n 's/^[[:space:]]*DLL Name: //p' | tr -d '\r' | sort -u | while read -r dll; do
      [ -e "$out/bin/$dll" ] || [ ! -e "$root/bin/$dll" ] || cp "$root/bin/$dll" "$out/bin/"
    done
  [ "$(ls "$out/bin" | wc -l)" = "$before" ] && break
done
mkdir -p "$out/share/translations"
cp "$root/share/qt6/translations/qtbase_tr.qm" "$out/share/translations/"
cp LICENSE "$out/"
[ -d "$root/share/licenses" ] && cp -r "$root/share/licenses" "$out/lisanslar"  # pakete giren kitaplıkların lisansları
du -sh "$out"; du -sh "$out"/*/* | sort -h | tail -8

surum=$(sed -n 's/^project(kepce VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
makensis -V2 "-DKAYNAK=$(cygpath -w "$PWD/$out")" "-DCIKTI=$(cygpath -w "$PWD/Kepce-$surum-kurulum.exe")" "-DSURUM=$surum" paket/kepce.nsi
ls -la Kepce-*-kurulum.exe
