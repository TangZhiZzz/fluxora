#!/bin/sh
set -eu
cd "$(dirname "$0")"
cargo build --release --locked
app="dist/流速.app"
mkdir -p "$app/Contents/MacOS"
cp target/release/netfluss-rs "$app/Contents/MacOS/NetFlow"
cat > "$app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleName</key><string>流速</string>
<key>CFBundleIdentifier</key><string>io.github.tangzhizzz.netfluss-rs</string>
<key>CFBundleExecutable</key><string>NetFlow</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>0.1.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>LSUIElement</key><true/>
</dict></plist>
PLIST
codesign --force --sign - "$app"
codesign --verify --strict "$app"
