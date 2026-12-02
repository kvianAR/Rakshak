#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

set -euo pipefail

if [[ $# -ne 2 ]]; then
    printf 'Usage: %s <crafted KDE Connect.app> <new release directory>\n' "$0" >&2
    exit 2
fi

source_bundle="$1"
release_dir="$2"
script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
expected_version="$(cat "$script_dir/../RAKSHAK_VERSION.txt")"

if [[ ! -d "$source_bundle" || -e "$release_dir" ]]; then
    printf 'Provide a packaged app and a new destination.\n' >&2
    exit 2
fi

mkdir -p "$(dirname "$release_dir")"
work_dir="$(mktemp -d "${TMPDIR:-/tmp}/rakshak-release.XXXXXX")"
trap 'rm -rf "$work_dir"' EXIT
mkdir "$work_dir/release" "$work_dir/disk"
app="$work_dir/release/Rakshak.app"

ditto --norsrc --noextattr "$source_bundle" "$app"
plist="$app/Contents/Info.plist"
bundle_name="$(/usr/libexec/PlistBuddy -c 'Print CFBundleName' "$plist")"
version="$(/usr/libexec/PlistBuddy -c 'Print CFBundleShortVersionString' "$plist")"
display_version="$(/usr/libexec/PlistBuddy -c 'Print CFBundleLongVersionString' "$plist")"
if [[ ! "$expected_version" =~ ^[0-9]+[.][0-9]+[.][0-9]+$ || "$bundle_name" != Rakshak || "$version" != "$expected_version" || "$display_version" != "${expected_version}v" ]]; then
    printf 'Expected Rakshak %sv bundle metadata. Rebuild the app for this release.\n' "$expected_version" >&2
    exit 1
fi

/usr/libexec/PlistBuddy -c 'Set LSMinimumSystemVersion 14.4' "$plist" 2>/dev/null ||
    /usr/libexec/PlistBuddy -c 'Add LSMinimumSystemVersion string 14.4' "$plist"

xattr -cr "$app"
codesign --force --deep --sign - "$app"
codesign --verify --deep --strict "$app"

ditto --norsrc "$app" "$work_dir/disk/Rakshak.app"
ln -s /Applications "$work_dir/disk/Applications"
hdiutil create -quiet -volname "Rakshak $display_version" -srcfolder "$work_dir/disk" -format UDZO "$work_dir/release/Rakshak-$version.dmg"

(
    cd "$work_dir/release"
    shasum -a 256 "Rakshak-$version.dmg" > SHA256SUMS
)
mv "$work_dir/release" "$release_dir"
codesign --verify --deep --strict "$release_dir/Rakshak.app"
printf '%s\n' "$release_dir/Rakshak.app" "$release_dir/Rakshak-$version.dmg"
