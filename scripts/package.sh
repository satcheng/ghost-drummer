#!/bin/bash
# Compila en Release y crea el instalador de macOS (VST3 + AU + ghost-drummer-mcp) en dist/.
# El puente MCP se instala en /Library/Application Support/Ghost Drummer/bin.
#
# Para distribuirlo fuera de tu Mac hace falta una cuenta de Apple Developer:
#   DEV_ID_APP="Developer ID Application: Nombre (TEAMID)"
#   DEV_ID_INSTALLER="Developer ID Installer: Nombre (TEAMID)"
#   NOTARY_PROFILE=perfil creado con `xcrun notarytool store-credentials`
# Sin esas variables se crea un instalador sin firmar (solo para pruebas).
set -euo pipefail
cd "$(dirname "$0")/.."

VERSION=$(grep -m1 'project(GhostDrummer VERSION' CMakeLists.txt | sed -E 's/.*VERSION ([0-9.]+).*/\1/')
BUILD=build-release
STAGE=$(mktemp -d)
mkdir -p dist

# Sin copias en ~/Library: con las de /Library que pone el instalador, el DAW vería el plugin dos veces
cmake -B "$BUILD" -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DDG_COPY_AFTER_BUILD=OFF
cmake --build "$BUILD" --target GhostDrummer_VST3 GhostDrummer_AU ghost-drummer-mcp Tests -j8
"$BUILD/Tests_artefacts/Release/Tests" > /dev/null

ART="$BUILD/GhostDrummer_artefacts/Release"
mkdir -p "$STAGE/vst3" "$STAGE/au" "$STAGE/mcp/bin"
cp -R "$ART/VST3/Ghost Drummer.vst3" "$STAGE/vst3/"
cp -R "$ART/AU/Ghost Drummer.component" "$STAGE/au/"
cp "$BUILD/ghost-drummer-mcp_artefacts/Release/ghost-drummer-mcp" "$STAGE/mcp/bin/"

if [ -n "${DEV_ID_APP:-}" ]; then
  for b in "$STAGE/vst3/Ghost Drummer.vst3" "$STAGE/au/Ghost Drummer.component" "$STAGE/mcp/bin/ghost-drummer-mcp"; do
    codesign --force --deep --options runtime --timestamp --sign "$DEV_ID_APP" "$b"
  done
fi

pkgbuild --root "$STAGE/vst3" --install-location "/Library/Audio/Plug-Ins/VST3" \
         --identifier com.ghostdrummer.vst3 --version "$VERSION" "$STAGE/vst3.pkg"
pkgbuild --root "$STAGE/au" --install-location "/Library/Audio/Plug-Ins/Components" \
         --identifier com.ghostdrummer.au --version "$VERSION" "$STAGE/au.pkg"
pkgbuild --root "$STAGE/mcp" --install-location "/Library/Application Support/Ghost Drummer" \
         --identifier com.ghostdrummer.mcp --version "$VERSION" "$STAGE/mcp.pkg"

OUT="dist/Ghost-Drummer-$VERSION.pkg"
productbuild --package "$STAGE/vst3.pkg" --package "$STAGE/au.pkg" --package "$STAGE/mcp.pkg" \
             ${DEV_ID_INSTALLER:+--sign "$DEV_ID_INSTALLER"} "$OUT"

if [ -n "${NOTARY_PROFILE:-}" ] && [ -n "${DEV_ID_INSTALLER:-}" ]; then
  xcrun notarytool submit "$OUT" --keychain-profile "$NOTARY_PROFILE" --wait
  xcrun stapler staple "$OUT"
else
  echo "Aviso: instalador sin firmar ni notarizar; macOS lo bloqueará en otros ordenadores."
fi

rm -rf "$STAGE"
echo "Instalador: $OUT"
