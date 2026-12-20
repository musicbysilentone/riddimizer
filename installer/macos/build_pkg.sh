#!/usr/bin/env bash
# Builds an unsigned macOS installer that puts the given .vst3 bundles into
# /Library/Audio/Plug-Ins/VST3.
# usage: build_pkg.sh <version> <out-dir> <a.vst3> [b.vst3 ...]
set -euo pipefail

VERSION="$1"
OUT="$2"
shift 2
HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="$(mktemp -d)"

mkdir -p "$OUT" "$WORK/root/Library/Audio/Plug-Ins/VST3" "$WORK/resources"
for VST3 in "$@"; do cp -R "$VST3" "$WORK/root/Library/Audio/Plug-Ins/VST3/"; done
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
