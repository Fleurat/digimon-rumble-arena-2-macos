#!/bin/bash
# Makes a self-contained "Digimon Rumble Arena 2.app" in a folder of your choice,
# for example on an SD card (macOS):
#
#   tools/make_macos_portable_app.sh "/Volumes/CARD/Digimon Rumble Arena 2"
#
# Inside the app: the program, your disc image, the HD texture pack, MoltenVK
# and, from the disc's files, only the program and the IOP modules (the game
# reads everything else from the disc image; extracted files are never opened).
# Next to it, "Digimon Rumble Arena 2 Data": settings, saves and caches. Running this again rebuilds the app and keeps the saves and
# settings already there (see runtime/overrides/dra2_macos_app.cpp).
set -eu
REPO="$(cd "$(dirname "$0")/.." && pwd)"
ROOT="$(dirname "$REPO")"
DEST="${1:?Usage: $0 <destination folder>}"
APP="$DEST/Digimon Rumble Arena 2.app"
DATA="$DEST/Digimon Rumble Arena 2 Data"
IDENTIFIER="local.dra2.macport.portable"
ICON="$REPO/.cache/app-icon/AppIcon.icns"
MOLTENVK=/opt/homebrew/opt/molten-vk
SETTINGS="$ROOT/settings.txt"
DISC="$(sed -n 's/^[[:space:]]*disc[[:space:]]*=[[:space:]]*\(.*[^[:space:]]\)[[:space:]]*$/\1/p' "$SETTINGS" | tail -n 1)"
DISC="${DISC/#\~/$HOME}"

[ -x "$REPO/build/dra2" ] || { echo "Build the game first: $REPO/build/dra2 is missing."; exit 1; }
[ -f "$REPO/game/SLUS_210.67" ] || { echo "Missing game files: $REPO/game"; exit 1; }
[ -f "$DISC" ] || { echo "Disc image not found (the \"disc =\" line of $SETTINGS): $DISC"; exit 1; }
[ -f "$MOLTENVK/lib/libMoltenVK.dylib" ] || { echo "Missing MoltenVK: brew install molten-vk"; exit 1; }
# Only replace an app that this script made.
if [ -e "$APP" ] && ! grep -q "<string>$IDENTIFIER</string>" "$APP/Contents/Info.plist" 2>/dev/null; then
    echo "Not replacing $APP: it was not made by this script."
    exit 1
fi

mkdir -p "$DEST"
STAGE="$(mktemp -d "$DEST/.making.XXXXXX")"
trap 'rm -rf "$STAGE"' EXIT
NEW="$STAGE/app"
RES="$NEW/Contents/Resources"
mkdir -p "$NEW/Contents/MacOS" "$NEW/Contents/Frameworks" "$RES"

cp "$REPO/build/dra2" "$NEW/Contents/MacOS/dra2"
cp "$MOLTENVK/lib/libMoltenVK.dylib" "$NEW/Contents/Frameworks/libMoltenVK.dylib"
cp "$MOLTENVK/LICENSE" "$RES/MoltenVK-LICENSE.txt"
[ -f "$ICON" ] && cp "$ICON" "$RES/AppIcon.icns"
echo "Copying the disc image and the textures..."
mkdir -p "$RES/game"
cp "$REPO/game/SLUS_210.67" "$REPO/game/SYSTEM.CNF" "$RES/game/"
rsync -a --exclude .DS_Store "$REPO/game/IOP" "$RES/game/"
cp "$DISC" "$RES/disc.iso"
if [ -d "$ROOT/textures/SLUS-21067/replacements" ]; then
    rsync -a --exclude .DS_Store "$ROOT/textures/" "$RES/textures/"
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
    <key>LSMinimumSystemVersion</key><string>$(otool -l "$REPO/build/dra2" | awk '/minos/ {print $2; exit}')</string>
    <key>NSHighResolutionCapable</key><true/>
    <key>NSRemovableVolumesUsageDescription</key><string>Saves and settings are in the folder next to the game, on this drive.</string>
    <key>NSDesktopFolderUsageDescription</key><string>Saves and settings are in the folder next to the game.</string>
</dict>
</plist>
EOF
plutil -lint -s "$PLIST"
codesign --force --sign - "$NEW/Contents/Frameworks/libMoltenVK.dylib"
codesign --force --sign - --identifier "$IDENTIFIER" "$NEW"

rm -rf "$APP"
mv "$NEW" "$APP"
touch "$APP"

# Settings and saves are copied only when the folder has none, so that running
# this again never overwrites what was played from there.
mkdir -p "$DATA"
if [ ! -e "$DATA/settings.txt" ]; then
    sed 's|^[[:space:]]*disc[[:space:]]*=.*|# disc = another-disc.iso  (the app has its own copy; a line here replaces it)|' \
        "$SETTINGS" > "$DATA/settings.txt"
fi
for card in mc0 mc1; do
    if [ ! -e "$DATA/$card" ] && [ -d "$REPO/game/$card" ]; then
        rsync -a --exclude .DS_Store "$REPO/game/$card" "$DATA/"
    fi
done

echo "Made: $APP ($(du -sh "$APP" | cut -f1))"
echo "Saves and settings: $DATA"
