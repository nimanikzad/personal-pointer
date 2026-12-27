#!/usr/bin/env bash
# For release candidates only. The ad hoc signature confers no publisher trust.
set -euo pipefail
cd "$(dirname "$0")/.."
version="$(python3 scripts/candidate.py version)"
base="$PWD/dist/native"
stage="$base/stage"
app="$stage/Personal Pointer.app"
archive="$base/personal-pointer-$version-macos-universal.zip"
[[ ! -e "$stage" && ! -e "$base/unpacked" ]]
mkdir -p "$stage"
ditto "build/native/Personal Pointer.app" "$app"
macdeployqt "$app" -no-translations -codesign=-
# Seal the top-level resources after embedding Qt frameworks and plugins.
codesign --force --sign - --timestamp=none "$app"
cp -R packaging/licenses "$stage/"
cp LICENSE THIRD_PARTY_NOTICES.md docs/NATIVE.md docs/NATIVE.fa.md "$stage/"
codesign --verify --deep --strict --verbose=2 "$app"
ditto -c -k --norsrc "$stage" "$archive"
ditto -x -k "$archive" "$base/unpacked"
app="$base/unpacked/Personal Pointer.app"
plutil -lint "$app/Contents/Info.plist"
codesign --verify --deep --strict --verbose=2 "$app"
while IFS= read -r -d '' binary; do
    if file -b "$binary" | grep -q 'Mach-O'; then
        lipo "$binary" -verify_arch arm64 x86_64
        if otool -L "$binary" | tail -n +2 | grep -Eq '^[[:space:]]+/(Users|opt|usr/local|Volumes)/'; then
            echo 'A development dependency leaked into the bundle' >&2
            exit 1
        fi
    fi
done < <(find "$app/Contents" -type f -print0)
unset QT_PLUGIN_PATH QT_QPA_PLATFORM_PLUGIN_PATH DYLD_FRAMEWORK_PATH DYLD_LIBRARY_PATH
"$app/Contents/MacOS/Personal Pointer" --self-test
echo "Tested $archive"
