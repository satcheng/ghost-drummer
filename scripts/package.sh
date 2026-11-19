#!/bin/bash
# Compila en Release y crea el instalador de macOS (VST3 + AU) en dist/.
#
# Para distribuirlo fuera de tu Mac hace falta una cuenta de Apple Developer:
#   DEV_ID_APP="Developer ID Application: Nombre (TEAMID)"
#   DEV_ID_INSTALLER="Developer ID Installer: Nombre (TEAMID)"
#   NOTARY_PROFILE=perfil creado con `xcrun notarytool store-credentials`
# Sin esas variables se crea un instalador sin firmar (solo para pruebas).
set -euo pipefail
cd "$(dirname "$0")/.."

VERSION=$(grep -m1 'project(DeGuevaraDrummer VERSION' CMakeLists.txt | sed -E 's/.*VERSION ([0-9.]+).*/\1/')
BUILD=build-release
STAGE=$(mktemp -d)
mkdir -p dist

cmake -B "$BUILD" -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" ${DG_BUY_URL:+-DDG_BUY_URL="$DG_BUY_URL"}
cmake --build "$BUILD" --target DeGuevaraDrummer_VST3 DeGuevaraDrummer_AU Tests -j8
"$BUILD/Tests_artefacts/Release/Tests" > /dev/null

ART="$BUILD/DeGuevaraDrummer_artefacts/Release"
mkdir -p "$STAGE/vst3" "$STAGE/au"
cp -R "$ART/VST3/deGuevara Drummer.vst3" "$STAGE/vst3/"
cp -R "$ART/AU/deGuevara Drummer.component" "$STAGE/au/"

if [ -n "${DEV_ID_APP:-}" ]; then
  for b in "$STAGE/vst3/deGuevara Drummer.vst3" "$STAGE/au/deGuevara Drummer.component"; do
    codesign --force --deep --options runtime --timestamp --sign "$DEV_ID_APP" "$b"
  done
fi

pkgbuild --root "$STAGE/vst3" --install-location "/Library/Audio/Plug-Ins/VST3" \
         --identifier com.deguevara.drummer.vst3 --version "$VERSION" "$STAGE/vst3.pkg"
pkgbuild --root "$STAGE/au" --install-location "/Library/Audio/Plug-Ins/Components" \
         --identifier com.deguevara.drummer.au --version "$VERSION" "$STAGE/au.pkg"

OUT="dist/deGuevara-Drummer-$VERSION.pkg"
productbuild --package "$STAGE/vst3.pkg" --package "$STAGE/au.pkg" \
             ${DEV_ID_INSTALLER:+--sign "$DEV_ID_INSTALLER"} "$OUT"

if [ -n "${NOTARY_PROFILE:-}" ] && [ -n "${DEV_ID_INSTALLER:-}" ]; then
  xcrun notarytool submit "$OUT" --keychain-profile "$NOTARY_PROFILE" --wait
  xcrun stapler staple "$OUT"
else
  echo "Aviso: instalador sin firmar ni notarizar; macOS lo bloqueará en otros ordenadores."
fi

rm -rf "$STAGE"
echo "Instalador: $OUT"
