#!/bin/zsh
# Build Wipeout.app: self-contained (game data, SDL3, icon). Saves go to ~/Library/Application Support/Wipeout.
set -e
cd "${0:A:h}"
./build.sh
OUT=${WIPEOUT_OUT:-/path/to/games/RECOMP}   # where finished builds go
[[ -d $OUT ]] || { echo "$OUT is not there (drive not connected?); set WIPEOUT_OUT to build elsewhere"; exit 1; }
A="$OUT/Wipeout.app"; rm -rf "$A"; mkdir -p "$A"/Contents/{MacOS,Frameworks,Resources/CD}
cp build/wipeout "$A"/Contents/MacOS/Wipeout
cp -L /opt/homebrew/opt/sdl3/lib/libSDL3.0.dylib "$A"/Contents/Frameworks/; chmod u+w "$A"/Contents/Frameworks/*
install_name_tool -id @rpath/libSDL3.0.dylib "$A"/Contents/Frameworks/libSDL3.0.dylib
install_name_tool -change $(otool -L build/wipeout | awk '/libSDL3/{print $1}') @executable_path/../Frameworks/libSDL3.0.dylib "$A"/Contents/MacOS/Wipeout
ditto extracted "$A"/Contents/Resources/extracted; ditto CD/WipeO.bin CD/WipeO.cue "$A"/Contents/Resources/CD/; mkdir "$A"/Contents/Resources/gen; cp gen/*.bin "$A"/Contents/Resources/gen/
cp app/AppIcon.icns "$A"/Contents/Resources/
min=$(otool -l build/wipeout | awk '/minos/{print $2; exit}')
cat > "$A"/Contents/Info.plist <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleName</key><string>Wipeout</string>
<key>CFBundleDisplayName</key><string>Wipeout</string>
<key>CFBundleIdentifier</key><string>local.wipeout.recomp</string>
<key>CFBundleExecutable</key><string>Wipeout</string>
<key>CFBundleIconFile</key><string>AppIcon</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>LSMinimumSystemVersion</key><string>$min</string>
<key>LSApplicationCategoryType</key><string>public.app-category.racing-games</string>
<key>LSSupportsGameMode</key><true/>
<key>NSHighResolutionCapable</key><true/>
</dict></plist>
P
codesign --force -s - "$A"/Contents/Frameworks/libSDL3.0.dylib
codesign --force -s - "$A"
touch "$A"
echo "built $A"
