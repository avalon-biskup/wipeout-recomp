#!/bin/zsh
# Build Wipeout.app: the launcher and the game it starts. The launcher asks for the user's own copy of the game the first time. Saves go to ~/Library/Application Support/Wipeout.
set -e
cd "${0:A:h}"; source tools/common.sh
need_out ""; ./build.sh
X=$WORK/build/wipeout; L=$WORK/launcher; mkdir -p $L; min=$(otool -l $X | awk '/minos/{print $2; exit}')
known_programs launcher/GameData.swift
xcrun swiftc -O -swift-version 5 -parse-as-library -target arm64-apple-macos$min launcher/*.swift -o $L/launcher
A="$OUT/Wipeout.app"; rm -rf "$A"; mkdir -p "$A"/Contents/{MacOS,Frameworks,Resources}
cp $L/launcher "$A"/Contents/MacOS/Wipeout; cp $X "$A"/Contents/MacOS/engine
cp -L /opt/homebrew/opt/sdl3/lib/libSDL3.0.dylib "$A"/Contents/Frameworks/; chmod u+w "$A"/Contents/Frameworks/*
install_name_tool -id @rpath/libSDL3.0.dylib "$A"/Contents/Frameworks/libSDL3.0.dylib
install_name_tool -change $(otool -L $X | awk '/libSDL3/{print $1}') @executable_path/../Frameworks/libSDL3.0.dylib "$A"/Contents/MacOS/engine
mkdir "$A"/Contents/Resources/gen; cp $GEN/{game,movie}.bin "$A"/Contents/Resources/gen/
cp app/AppIcon.icns app/header.jpg "$A"/Contents/Resources/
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
codesign --force -s - "$A"/Contents/MacOS/engine
codesign --force -s - "$A"
touch "$A"
echo "built $A"
