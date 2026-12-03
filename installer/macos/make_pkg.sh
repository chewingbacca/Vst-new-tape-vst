#!/usr/bin/env bash
# Builds <Name>-<version>-macOS.pkg (VST3 + AU + Standalone) and a zip for manual install.
#   make_pkg.sh <artefacts dir> <version> <output dir> [product name, default Quicksilver]
# The bundles are ad-hoc signed. Set SIGN_APP / SIGN_PKG to Developer ID identities to sign properly.
set -euo pipefail
ART=$(cd "$1" && pwd); VERSION=$2; OUT=$3; NAME=${4:-Quicksilver}
LOWER=$(echo "$NAME" | tr "[:upper:]" "[:lower:]")
HERE=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
WORK=$(mktemp -d)
ROOT="$WORK/root"
mkdir -p "$ROOT/Library/Audio/Plug-Ins/VST3" "$ROOT/Library/Audio/Plug-Ins/Components" "$ROOT/Applications"
cp -R "$ART/VST3/$NAME.vst3"      "$ROOT/Library/Audio/Plug-Ins/VST3/"
cp -R "$ART/AU/$NAME.component"   "$ROOT/Library/Audio/Plug-Ins/Components/"
cp -R "$ART/Standalone/$NAME.app" "$ROOT/Applications/"

for b in "$ROOT/Library/Audio/Plug-Ins/VST3/$NAME.vst3" "$ROOT/Library/Audio/Plug-Ins/Components/$NAME.component" "$ROOT/Applications/$NAME.app"; do
  xattr -cr "$b"
  codesign --force --deep --timestamp=none -s "${SIGN_APP:--}" "$b"
  codesign --verify --deep "$b"
  lipo -archs "$b/Contents/MacOS/$NAME"
done

# Install exactly where staged, never "relocate" to another copy found on disk.
pkgbuild --analyze --root "$ROOT" "$WORK/components.plist"
PB=/usr/libexec/PlistBuddy
for ((i = 0; i < 16; i++)); do
  "$PB" -c "Print :$i:RootRelativeBundlePath" "$WORK/components.plist" >/dev/null 2>&1 || break
  "$PB" -c "Set :$i:BundleIsRelocatable false" "$WORK/components.plist" 2>/dev/null \
    || "$PB" -c "Add :$i:BundleIsRelocatable bool false" "$WORK/components.plist"
done
cat "$WORK/components.plist"

PKG="$OUT/$NAME-$VERSION-macOS.pkg"
SIGN_ARGS=(); [ -n "${SIGN_PKG:-}" ] && SIGN_ARGS=(--sign "$SIGN_PKG")
pkgbuild --root "$ROOT" --component-plist "$WORK/components.plist" --scripts "$HERE/scripts" \
         --identifier audio.meniscus.$LOWER.pkg --version "$VERSION" --install-location / \
         ${SIGN_ARGS[@]+"${SIGN_ARGS[@]}"} "$PKG"

# Manual-install zip with the same bundles.
MAN="$WORK/$NAME-$VERSION-macOS-manual"
mkdir -p "$MAN"
cp -R "$ROOT/Library/Audio/Plug-Ins/VST3/$NAME.vst3" "$ROOT/Library/Audio/Plug-Ins/Components/$NAME.component" "$ROOT/Applications/$NAME.app" "$MAN/"
(cd "$WORK" && ditto -c -k --keepParent "$(basename "$MAN")" "$OUT/$NAME-$VERSION-macOS-manual.zip")
ls -la "$OUT"
