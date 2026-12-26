#!/bin/sh
set -eu
cd "$(dirname "$0")"
cargo build --release --locked
app="${FLOW_OUTPUT_DIR:-dist}/流速.app"
mkdir -p "$app/Contents/MacOS"
mkdir -p "$app/Contents/Resources"
cp assets/Flow.icns "$app/Contents/Resources/Flow.icns"
cp target/release/netfluss-rs "$app/Contents/MacOS/NetFlow"
cat > "$app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleIconFile</key><string>Flow.icns</string>
<key>CFBundleName</key><string>流速</string>
<key>CFBundleIdentifier</key><string>io.github.tangzhizzz.netfluss-rs</string>
<key>CFBundleExecutable</key><string>NetFlow</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>1.0.0</string>
<key>CFBundleVersion</key><string>7</string>
<key>LSMinimumSystemVersion</key><string>13.0</string>
<key>CFBundleDisplayName</key><string>流速</string>
<key>LSApplicationCategoryType</key><string>public.app-category.utilities</string>
</dict></plist>
PLIST
codesign --force --sign - "$app"
codesign --verify --strict "$app"
