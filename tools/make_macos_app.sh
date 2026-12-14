#!/bin/bash
# Makes "Digimon Rumble Arena 2.app" next to this repository (macOS).
# The app's program is a copy of build/dra2: opened from inside an app it reads
# settings.txt in the folder above the repository and starts the game there (see
# runtime/overrides/dra2_macos_app.cpp). Game files, saves, settings and the disc
# image stay where they are. Run this again after rebuilding the game.
# Optional icon: .cache/app-icon/AppIcon.icns (game artwork, never in git).
set -eu
REPO="$(cd "$(dirname "$0")/.." && pwd)"
ROOT="$(dirname "$REPO")"
APP="$ROOT/Digimon Rumble Arena 2.app"
IDENTIFIER="local.dra2.macport"
ICON="$REPO/.cache/app-icon/AppIcon.icns"

[ -x "$REPO/build/dra2" ] || { echo "Build the game first: $REPO/build/dra2 is missing."; exit 1; }
[ -f "$ROOT/settings.txt" ] || { echo "Missing: $ROOT/settings.txt"; exit 1; }
# Only replace an app that this script made.
if [ -e "$APP" ] && ! grep -q "<string>$IDENTIFIER</string>" "$APP/Contents/Info.plist" 2>/dev/null; then
    echo "Not replacing $APP: it was not made by this script."
    exit 1
fi

NEW="$(mktemp -d)/app"
mkdir -p "$NEW/Contents/MacOS" "$NEW/Contents/Resources"
cp "$REPO/build/dra2" "$NEW/Contents/MacOS/dra2"
if [ -f "$ICON" ]; then
    cp "$ICON" "$NEW/Contents/Resources/AppIcon.icns"
elif [ -f "$APP/Contents/Resources/AppIcon.icns" ]; then
    cp "$APP/Contents/Resources/AppIcon.icns" "$NEW/Contents/Resources/AppIcon.icns"
fi

PLIST="$NEW/Contents/Info.plist"
cat > "$PLIST" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleName</key><string>Digimon Rumble Arena 2</string>
    <key>CFBundleDisplayName</key><string>Digimon Rumble Arena 2</string>
    <key>CFBundleIdentifier</key><string>$IDENTIFIER</string>
    <key>CFBundleExecutable</key><string>dra2</string>
    <key>CFBundleIconFile</key><string>AppIcon</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleShortVersionString</key><string>1.0</string>
    <key>CFBundleVersion</key><string>1</string>
    <key>LSApplicationCategoryType</key><string>public.app-category.games</string>
    <key>NSHighResolutionCapable</key><true/>
    <key>NSDesktopFolderUsageDescription</key><string>The game's files, saves and settings are in its folder on your Desktop.</string>
</dict>
</plist>
EOF
# Used if the app is moved away from the project folder.
plutil -insert DRA2ProjectFolder -string "$ROOT" "$PLIST"
plutil -lint -s "$PLIST"
codesign --force --sign - --identifier "$IDENTIFIER" "$NEW"

rm -rf "$APP"
mv "$NEW" "$APP"
touch "$APP"
echo "Made: $APP"
