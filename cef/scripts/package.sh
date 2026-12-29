#!/usr/bin/env bash
# Makes the zip file and the installer from a finished build. Needs CMake, Node and NSIS.
#
#   scripts/package.sh <build folder> <version>
set -euo pipefail
build=$(cd "$1" && pwd)
version=$2
cd "$(dirname "$0")/.."

name=SpaceminWeb-$version-windows-x64
files=$build/package
rm -rf "$files" "$build/downloads"
mkdir -p "$files" "$build/downloads"
cp -r "$build/out/SpaceminWeb.vst3" "$build/out/SpaceminWeb.clap" installer/INSTALL.txt "$files"
cp ../LICENSE "$files/LICENSE.txt"

licenses=$files/SpaceminWeb.vst3/Contents/Resources/Licenses
mkdir -p "$licenses"
cp ../LICENSE "$licenses/Spacemin Web.txt"
cp installer/NOTICES.txt "installer/Bungalow Sans.txt" "$licenses"
cp ../native/resources/licenses/Apache-2.0.txt "$licenses/Apache License 2.0.txt"
cp dependencies/iPlug2/LICENSE.txt "$licenses/iPlug2.txt"
cp dependencies/vst3sdk/LICENSE.txt "$licenses/VST3 SDK.txt"
cp dependencies/clap/LICENSE "$licenses/CLAP.txt"
cp dependencies/clap-helpers/LICENSE "$licenses/CLAP helpers.txt"
cp dependencies/cef-runtime/LICENSE.txt "$licenses/Chromium Embedded Framework.txt"
webview=$files/SpaceminWeb.vst3/Contents/Resources/WebView
cp "$webview/web/licenses.txt" "$licenses/Web app.txt"
node scripts/chromium-credits.mjs "$webview/resources.pak" "$licenses/Chromium.html"
# The exact versions, with where their source code is.
grep -E -A1 '^(CEF|Chromium) (Version|URL):' dependencies/cef-runtime/README.txt | grep -v '^--' \
  > "$licenses/Versions.txt"

(cd "$files" && cmake -E tar cf "../downloads/$name.zip" --format=zip .)
# Relative paths: they mean the same to Windows and to Git's bash.
cd "$build"
script=$(cd - > /dev/null && pwd)/installer/SpaceminWeb.nsi
command -v cygpath > /dev/null && script=$(cygpath -w "$script")
makensis -V2 -NOCD -DVERSION="$version" -DFILES=package -DOUTPUT="downloads/$name-setup.exe" \
  "$script"
ls -l downloads
