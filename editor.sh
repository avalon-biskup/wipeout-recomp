#!/bin/zsh
# Build "Wipeout Track Editor.app": the editor, the game engine for test drives and the game files.
# Test drives use the CD image Wipeout.app's launcher copied to ~/Library/Application Support/Wipeout. Custom tracks are .wipetrack documents.
set -e
cd "${0:A:h}"; source tools/common.sh
need_out /Wipeout; ./build.sh
X=$WORK/build/wipeout; E=$WORK/editor; mkdir -p $E
min=15.0
swiftc -O -swift-version 5 -parse-as-library -target arm64-apple-macosx$min editor/*.swift -o $E/editor
WIPEOUT_FILES=$FILES $E/editor --selftest
A="$OUT/Wipeout Track Editor.app"; rm -rf "$A"; mkdir -p "$A"/Contents/{MacOS,Helpers,Frameworks,Resources/gen}
cp $E/editor "$A"/Contents/MacOS/editor; cp $X "$A"/Contents/Helpers/wipeout
cp -L /opt/homebrew/opt/sdl3/lib/libSDL3.0.dylib "$A"/Contents/Frameworks/; chmod u+w "$A"/Contents/Frameworks/*
install_name_tool -id @rpath/libSDL3.0.dylib "$A"/Contents/Frameworks/libSDL3.0.dylib
install_name_tool -change $(otool -L $X | awk '/libSDL3/{print $1}') @executable_path/../Frameworks/libSDL3.0.dylib "$A"/Contents/Helpers/wipeout
ditto $FILES "$A"/Contents/Resources/extracted; rm "$A"/Contents/Resources/extracted/.done; cp $GEN/{game,movie}.bin "$A"/Contents/Resources/gen/
cp app/EditorIcon.icns "$A"/Contents/Resources/
cat > "$A"/Contents/Info.plist <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleName</key><string>Wipeout Track Editor</string>
<key>CFBundleDisplayName</key><string>Wipeout Track Editor</string>
<key>CFBundleIdentifier</key><string>local.wipeout.trackeditor</string>
<key>CFBundleExecutable</key><string>editor</string>
<key>CFBundleIconFile</key><string>EditorIcon</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>LSMinimumSystemVersion</key><string>$min</string>
<key>LSApplicationCategoryType</key><string>public.app-category.developer-tools</string>
<key>NSHighResolutionCapable</key><true/>
<key>CFBundleDocumentTypes</key><array><dict><key>CFBundleTypeName</key><string>Wipeout Track</string><key>CFBundleTypeRole</key><string>Editor</string><key>LSHandlerRank</key><string>Owner</string><key>LSItemContentTypes</key><array><string>local.wipeout.track</string></array><key>NSUbiquitousDocumentUserActivityType</key><string>local.wipeout.track</string></dict></array>
<key>UTExportedTypeDeclarations</key><array><dict><key>UTTypeIdentifier</key><string>local.wipeout.track</string><key>UTTypeDescription</key><string>Wipeout Track</string><key>UTTypeConformsTo</key><array><string>public.json</string></array><key>UTTypeTagSpecification</key><dict><key>public.filename-extension</key><array><string>wipetrack</string></array></dict></dict></array>
</dict></plist>
P
codesign --force -s - "$A"/Contents/Frameworks/libSDL3.0.dylib
codesign --force -s - "$A"/Contents/Helpers/wipeout
codesign --force -s - "$A"
touch "$A"
echo "built $A"
