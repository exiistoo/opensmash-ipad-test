#!/bin/bash
# The test app, unsigned for a device (ad hoc, with its entitlements for a sideloader to read): out/SmashTest.ipa
set -euo pipefail
cd "$(dirname "$0")"
SDK=$(xcrun --sdk iphoneos --show-sdk-path)
CC="$(xcrun --sdk iphoneos -f clang) -target arm64-apple-ios17.0 -isysroot $SDK -O2 -g -DSSBU_STORE_MARKS=1 -Iruntime/ios/include -Iruntime/macos/include -Iruntime/linux/include -Iruntime -Iapp"
rm -rf out; mkdir -p out/Payload/SmashTest.app
$CC -c runtime/macos/memory.c -o out/memory.o
$CC -c app/layouttest.c -o out/layouttest.o
$CC -fobjc-arc -c app/main.m -o out/main.o
$CC out/*.o -framework UIKit -framework Foundation -framework Metal -o out/Payload/SmashTest.app/SmashTest
cp app/Info.plist out/Payload/SmashTest.app/
codesign -s - --entitlements app/entitlements.plist --generate-entitlement-der out/Payload/SmashTest.app
codesign -d --entitlements - out/Payload/SmashTest.app
(cd out && zip -qry SmashTest.ipa Payload)
ls -la out/SmashTest.ipa
