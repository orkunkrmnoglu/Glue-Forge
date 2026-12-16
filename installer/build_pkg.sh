#!/bin/bash
# Glue-Forge — Beatolog : build a free, unsigned macOS installer (PKG + DMG).
# Run on a Mac with Xcode command line tools and CMake:
#     ./installer/build_pkg.sh                 # AU + VST3
#     AAX_SDK_PATH=/path/to/aax-sdk ./installer/build_pkg.sh   # + AAX (see note below)
# Output: installer/out/Beatolog-Glue-Forge-<version>.pkg and .dmg
set -euo pipefail

cd "$(dirname "$0")/.."
ROOT="$(pwd)"
VERSION="$(grep -Eo 'project\(GlueForge VERSION [0-9.]+' CMakeLists.txt | awk '{print $3}')"
BUILD="$ROOT/build-mac"
OUT="$ROOT/installer/out"
STAGE="$OUT/stage"
ID="com.beatolog.glueforge"

echo "== Building Glue-Forge $VERSION (universal: arm64 + x86_64)"
EXTRA=()
if [[ -n "${AAX_SDK_PATH:-}" ]]; then EXTRA+=("-DAAX_SDK_PATH=$AAX_SDK_PATH"); fi
# Full Xcode -> Xcode generator; Command Line Tools only -> Makefiles (same universal result)
if xcodebuild -version >/dev/null 2>&1; then
  cmake -B "$BUILD" -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" "${EXTRA[@]+"${EXTRA[@]}"}"
else
  cmake -B "$BUILD" -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" "${EXTRA[@]+"${EXTRA[@]}"}"
fi
cmake --build "$BUILD" --config Release -j "$(sysctl -n hw.ncpu)" --target GlueForge_AU GlueForge_VST3 GlueForge_CLAP $( [[ -n "${AAX_SDK_PATH:-}" ]] && echo GlueForge_AAX )

ART="$BUILD/GlueForge_artefacts/Release"
rm -rf "$STAGE"; mkdir -p "$STAGE"/{au,vst3,clap,aax} "$OUT"

cp -R "$ART/AU/Glue-Forge.component" "$STAGE/au/"
cp -R "$ART/VST3/Glue-Forge.vst3"    "$STAGE/vst3/"
cp -R "$ART/CLAP/Glue-Forge.clap"    "$STAGE/clap/"
[[ -d "$ART/AAX/Glue-Forge.aaxplugin" ]] && cp -R "$ART/AAX/Glue-Forge.aaxplugin" "$STAGE/aax/"

# ad-hoc signature (no Apple Developer account needed): keeps Apple-silicon hosts happy
for b in "$STAGE"/*/*; do codesign --force --deep --sign - "$b"; done

echo "== Component packages"
pkgbuild --root "$STAGE/au"   --identifier "$ID.au"   --version "$VERSION" --install-location "/Library/Audio/Plug-Ins/Components" "$OUT/Glue-Forge-AU.pkg"
pkgbuild --root "$STAGE/vst3" --identifier "$ID.vst3" --version "$VERSION" --install-location "/Library/Audio/Plug-Ins/VST3"       "$OUT/Glue-Forge-VST3.pkg"
pkgbuild --root "$STAGE/clap" --identifier "$ID.clap" --version "$VERSION" --install-location "/Library/Audio/Plug-Ins/CLAP"       "$OUT/Glue-Forge-CLAP.pkg"
CHOICE_AAX=""; LINE_AAX=""
if [[ -n "$(ls -A "$STAGE/aax")" ]]; then
  pkgbuild --root "$STAGE/aax" --identifier "$ID.aax" --version "$VERSION" --install-location "/Library/Application Support/Avid/Audio/Plug-Ins" "$OUT/Glue-Forge-AAX.pkg"
  CHOICE_AAX='<choice id="aax" title="Glue-Forge AAX (Pro Tools)"><pkg-ref id="'$ID'.aax"/></choice>'
  LINE_AAX='<line choice="aax"/>'
  REF_AAX='<pkg-ref id="'$ID'.aax" version="'$VERSION'">Glue-Forge-AAX.pkg</pkg-ref>'
fi

cat > "$OUT/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
  <title>Beatolog Glue-Forge $VERSION</title>
  <options customize="always" require-scripts="false" hostArchitectures="arm64,x86_64"/>
  <domains enable_localSystem="true"/>
  <choices-outline>
    <line choice="au"/><line choice="vst3"/><line choice="clap"/>$LINE_AAX
  </choices-outline>
  <choice id="au"   title="Glue-Forge AU (Logic, GarageBand, ...)"><pkg-ref id="$ID.au"/></choice>
  <choice id="vst3" title="Glue-Forge VST3"><pkg-ref id="$ID.vst3"/></choice>
  <choice id="clap" title="Glue-Forge CLAP (Bitwig, Reaper, ...)"><pkg-ref id="$ID.clap"/></choice>
  $CHOICE_AAX
  <pkg-ref id="$ID.au"   version="$VERSION">Glue-Forge-AU.pkg</pkg-ref>
  <pkg-ref id="$ID.vst3" version="$VERSION">Glue-Forge-VST3.pkg</pkg-ref>
  <pkg-ref id="$ID.clap" version="$VERSION">Glue-Forge-CLAP.pkg</pkg-ref>
  ${REF_AAX:-}
</installer-gui-script>
XML

PKG="$OUT/Beatolog-Glue-Forge-$VERSION.pkg"
productbuild --distribution "$OUT/distribution.xml" --package-path "$OUT" "$PKG"

echo "== DMG"
DMGDIR="$OUT/dmg"; rm -rf "$DMGDIR"; mkdir -p "$DMGDIR"
cp "$PKG" "$DMGDIR/"
cat > "$DMGDIR/READ ME FIRST.txt" <<TXT
Beatolog Glue-Forge $VERSION (free)

1. Double-click the .pkg. macOS may say it is from an unidentified developer
   (the installer is not notarised). Then: System Settings > Privacy & Security >
   "Open Anyway", or right-click the .pkg > Open.
2. Choose AU / VST3 / CLAP (/ AAX) and install.
3. Restart your DAW and rescan plug-ins. Glue-Forge is listed under "Beatolog".
User presets: ~/Library/Audio/Presets/Beatolog/Glue-Forge
TXT
hdiutil create -volname "Beatolog Glue-Forge" -srcfolder "$DMGDIR" -ov -format UDZO "$OUT/Beatolog-Glue-Forge-$VERSION.dmg"

echo "Done: $PKG"
