#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

set -euo pipefail

if [[ $# -ne 2 ]]; then
    printf 'Usage: %s <crafted KDE Connect.app> <DMG output directory>\n' "$0" >&2
    exit 2
fi

source_bundle="$1"
release_dir="$2"
script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
expected_version="$(cat "$script_dir/../RAKSHAK_VERSION.txt")"

if [[ ! -d "$source_bundle" ]]; then
    printf 'Provide a packaged app.\n' >&2
    exit 2
fi

mkdir -p "$release_dir"
work_dir="$(mktemp -d "${TMPDIR:-/tmp}/rakshak-release.XXXXXX")"
trap 'rm -rf "$work_dir"' EXIT
mkdir "$work_dir/disk"
app="$work_dir/disk/Rakshak.app"

ditto --norsrc --noextattr "$source_bundle" "$app"

# Refuse to ship local development files or device state accidentally staged with the app.
unexpected_file="$(find "$app" \( \
    -name '.git' -o -name '.vscode' -o -name '.idea' -o -name '*.dSYM' \
    -o -name 'CMakeCache.txt' -o -name 'compile_commands.json' \
    -o -name '*.cpp' -o -name '*.mm' -o -name '*.go' -o -name '*.o' -o -name '*.a' \
    -o -name '.env' -o -name '.env.*' -o -name '*.key' -o -name '*.p12' -o -name '*.pfx' \
    -o -name 'privateKey.pem' -o -name 'tailscaled.state' -o -name 'server-state.conf' \
    -o -name 'rakshak-relay-offline-text' \
    -o \( -type d -name 'rakshak-tailnet' \) \
    \) -print -quit)"
if [[ -n "$unexpected_file" ]]; then
    printf 'Release contains a development file or device state: %s\n' "${unexpected_file#"$app/"}" >&2
    exit 1
fi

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
signing_identity="${RAKSHAK_SIGN_IDENTITY:--}"
notary_profile="${RAKSHAK_NOTARY_PROFILE:-}"
if [[ "$signing_identity" == - ]]; then
    if [[ -n "$notary_profile" ]]; then
        printf 'Notarization requires a Developer ID Application identity.\n' >&2
        exit 2
    fi
    codesign --force --deep --sign - "$app"
else
    if [[ "$signing_identity" != 'Developer ID Application: '* ]]; then
        printf 'Use the full Developer ID Application identity.\n' >&2
        exit 2
    fi
    codesign --force --deep --options runtime --timestamp --sign "$signing_identity" "$app"
fi
codesign --verify --deep --strict "$app"

dmg_name="Rakshak-$version.dmg"
destination="$release_dir/$dmg_name"
if [[ -e "$destination" ]]; then
    printf 'An installer for Rakshak %s already exists in this folder.\n' "$display_version" >&2
    exit 2
fi

ln -s /Applications "$work_dir/disk/Applications"
hdiutil create -quiet -volname "Rakshak $display_version" -srcfolder "$work_dir/disk" -format UDZO "$work_dir/$dmg_name"
if [[ "$signing_identity" != - ]]; then
    codesign --force --timestamp --sign "$signing_identity" "$work_dir/$dmg_name"
fi
if [[ -n "$notary_profile" ]]; then
    xcrun notarytool submit "$work_dir/$dmg_name" --keychain-profile "$notary_profile" --wait
    xcrun stapler staple "$work_dir/$dmg_name"
    xcrun stapler validate "$work_dir/$dmg_name"
fi
hdiutil verify "$work_dir/$dmg_name" >/dev/null
mv -n "$work_dir/$dmg_name" "$destination"
if [[ -e "$work_dir/$dmg_name" ]]; then
    printf 'The destination installer already exists.\n' >&2
    exit 2
fi
printf '%s\n' "$destination"
