#!/bin/bash
# A stand-in for the game's OpenSmashRuntime.framework, on a Mac:  build_stand_in.sh <folder for it>
set -e
here=$(cd "$(dirname "$0")" && pwd); F="$1/OpenSmashRuntime.framework"; mkdir -p "$F"
xcrun --sdk iphoneos clang -target arm64-apple-ios17.0 -O2 -Wall -dynamiclib -fvisibility=hidden "$here/stand_in.c" -o "$F/OpenSmashRuntime" \
  -install_name @rpath/OpenSmashRuntime.framework/OpenSmashRuntime
cat > "$F/Info.plist" <<'P'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleIdentifier</key><string>org.opensmash.ipadtest.runtime</string>
<key>CFBundleName</key><string>OpenSmashRuntime</string>
<key>CFBundleExecutable</key><string>OpenSmashRuntime</string>
<key>CFBundlePackageType</key><string>FMWK</string>
<key>CFBundleShortVersionString</key><string>0.1</string>
<key>CFBundleVersion</key><string>1</string>
<key>CFBundleSupportedPlatforms</key><array><string>iPhoneOS</string></array>
<key>MinimumOSVersion</key><string>17.0</string>
</dict></plist>
P
