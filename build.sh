#!/bin/sh
# Builds the PencilPad tool and PencilPad.app
cd "$(dirname "$0")" && clang -fobjc-arc -O2 -w PencilPad.m Film.m -framework Cocoa -framework Carbon -framework AVFoundation -framework CoreMedia -framework CoreVideo -framework CoreImage -framework QuartzCore -framework IOKit -framework ServiceManagement -o PencilPad.new && mv PencilPad.new PencilPad || exit 1
[ -f model.bin ] && [ -f hand.txt ] && [ -f words.txt ] && READER="model.bin words.txt hand.txt" || echo "no reader trained yet: the app will have Mark and Draw, but not Type"
A=PencilPad.app/Contents; rm -rf PencilPad.app; mkdir -p $A/MacOS $A/Resources; cp PencilPad $A/MacOS/; [ -z "$READER" ] || cp $READER $A/Resources/
cat > $A/Info.plist <<'P'
<?xml version="1.0" encoding="UTF-8"?><!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict><key>CFBundleIdentifier</key><string>local.pencilpad</string><key>CFBundleName</key><string>PencilPad</string><key>CFBundleExecutable</key><string>PencilPad</string><key>CFBundlePackageType</key><string>APPL</string><key>CFBundleShortVersionString</key><string>1.0</string><key>LSUIElement</key><true/><key>NSHighResolutionCapable</key><true/></dict></plist>
P
ID=$(security find-identity -p codesigning -v | awk '/Apple Development/{print $2; exit}')   # the same signature every time, so macOS keeps the typing permission
codesign -f -s "${ID:--}" PencilPad.app 2>&1 | grep -v "replacing existing" ; codesign -v PencilPad.app && echo "built PencilPad.app"
