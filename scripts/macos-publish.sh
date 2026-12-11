#!/usr/bin/env bash
# QT_ROOT_DIR=<Qt kit> bash scripts/macos-publish.sh build <destination.zip>
set -euo pipefail
build=${1:?Expected the build directory containing TransAI.app}
archive=${2:?Expected the destination ZIP path}
root=$(cd "$(dirname "$0")/.." && pwd)
deploy=${QT_ROOT_DIR:?Set QT_ROOT_DIR to the Qt kit used for the build}/bin/macdeployqt
[[ -x "$deploy" && -x "$build/TransAI.app/Contents/MacOS/TransAI" ]] || {
    echo 'Missing macdeployqt or built TransAI.app' >&2; exit 1; }
[[ ! -e "$archive" ]] || { echo "Refusing to overwrite $archive" >&2; exit 1; }

# Deploy a copy: macdeployqt rewrites Mach-O load commands and signatures.
stage=$(mktemp -d "$(dirname "$archive")/.transai-macos.XXXXXX")
trap 'rm -rf -- "$stage"' EXIT
app="$stage/TransAI.app"
ditto "$build/TransAI.app" "$app"
"$deploy" "$app" "-qmldir=$root/qml" -codesign=-
contents="$app/Contents"
for resource in Resources/logo.icns Resources/qt.conf Resources/qml/QtQuick/Controls/Material/qmldir \
    Resources/qml/Qt/labs/platform/qmldir PlugIns/platforms/libqcocoa.dylib PlugIns/imageformats/libqjpeg.dylib \
    Resources/licenses/{Qt-LGPL-3.0.txt,GPL-3.0.txt,QHotkey-BSD-3-Clause.txt,THIRD-PARTY-NOTICES.md}; do
    [[ -s "$contents/$resource" ]] || { echo "Bundle missing $resource" >&2; exit 1; }
done
lipo "$contents/MacOS/TransAI" -verify_arch arm64 x86_64
for framework in "$contents"/Frameworks/*.framework; do
    name=${framework##*/}
    lipo "$framework/${name%.framework}" -verify_arch arm64 x86_64
done
while IFS= read -r -d '' plugin; do
    lipo "$plugin" -verify_arch arm64 x86_64
done < <(find "$contents" -type f -name '*.dylib' -print0)
codesign --verify --deep --strict "$app"
# ditto retains framework symlinks, executable bits and the .app root.
ditto -c -k --keepParent "$app" "$stage/app.zip"
mv "$stage/app.zip" "$archive"
