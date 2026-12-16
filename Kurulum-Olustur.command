#!/bin/bash
# Glue-Forge (Beatolog) - Mac'te çift tıkla: AU + VST3 + CLAP içeren PKG ve DMG kurulum dosyasını üretir.
cd "$(dirname "$0")"
set -e
echo "=== Glue-Forge kurulum dosyası hazırlanıyor ==="

# 1) Apple derleyici araçları (Command Line Tools)
if ! xcode-select -p >/dev/null 2>&1; then
  echo "Apple derleyici araçları yüklü değil. Açılan pencerede 'Yükle'ye bas,"
  echo "kurulum bitince bu dosyaya tekrar çift tıkla."
  xcode-select --install || true
  read -n 1 -s -r -p "Kapatmak için bir tuşa bas..."; exit 1
fi

# 2) CMake (yoksa geçici olarak indirilir, sisteme bir şey kurulmaz)
if ! command -v cmake >/dev/null 2>&1; then
  if command -v brew >/dev/null 2>&1; then brew install cmake
  else
    V=3.30.5; T="$HOME/.beatolog-cmake"
    if [[ ! -x "$T/CMake.app/Contents/bin/cmake" ]]; then
      echo "CMake indiriliyor..."
      mkdir -p "$T"
      curl -L --fail "https://github.com/Kitware/CMake/releases/download/v$V/cmake-$V-macos-universal.tar.gz" | tar -xz -C "$T" --strip-components 1
    fi
    export PATH="$T/CMake.app/Contents/bin:$PATH"
  fi
fi

# 3) Derle ve paketle (ilk seferde 5-15 dakika sürebilir; internet gerekir)
chmod +x installer/build_pkg.sh
./installer/build_pkg.sh

echo
echo "=== Bitti. PKG ve DMG şu klasörde: installer/out ==="
open installer/out
read -n 1 -s -r -p "Kapatmak için bir tuşa bas..."
