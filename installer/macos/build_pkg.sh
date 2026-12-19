#!/usr/bin/env bash
# Builds an unsigned macOS installer that puts RIDDIMIZER.vst3 into
# /Library/Audio/Plug-Ins/VST3.
# usage: build_pkg.sh <path/to/RIDDIMIZER.vst3> <version> <out-dir>
set -euo pipefail

VST3="$1"
VERSION="$2"
OUT="$3"
HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="$(mktemp -d)"

mkdir -p "$OUT" "$WORK/root/Library/Audio/Plug-Ins/VST3" "$WORK/resources"
cp -R "$VST3" "$WORK/root/Library/Audio/Plug-Ins/VST3/"
cp "$HERE/welcome.html" "$WORK/resources/"

pkgbuild \
  --root "$WORK/root" \
  --identifier "com.silentone.riddimizer.vst3" \
  --version "$VERSION" \
  --install-location "/" \
  "$WORK/RIDDIMIZER-vst3.pkg"

sed "s/@VERSION@/$VERSION/g" "$HERE/distribution.xml" > "$WORK/distribution.xml"

productbuild \
  --distribution "$WORK/distribution.xml" \
  --resources "$WORK/resources" \
  --package-path "$WORK" \
  "$OUT/RIDDIMIZER-$VERSION-macOS-Installer.pkg"

rm -rf "$WORK"
echo "Built $OUT/RIDDIMIZER-$VERSION-macOS-Installer.pkg"
