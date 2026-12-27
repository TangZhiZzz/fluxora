#!/bin/sh
set -eu
cd "$(dirname "$0")"
cargo build --release --locked
version=$(./version.sh)
build=$(echo "$version" | awk -F. '{print $1*10000+$2*100+$3}')
app="${FLUXORA_OUTPUT_DIR:-dist}/Fluxora.app"
mkdir -p "$app/Contents/MacOS"
mkdir -p "$app/Contents/Resources"
cp assets/Fluxora.icns "$app/Contents/Resources/Fluxora.icns"
cp target/release/fluxora "$app/Contents/MacOS/Fluxora"
mkdir -p "$app/Contents/Resources/zh-Hans.lproj"
printf '%s\n' '"CFBundleDisplayName" = "Fluxora · 流光";' > "$app/Contents/Resources/zh-Hans.lproj/InfoPlist.strings"
cat > "$app/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleDevelopmentRegion</key><string>en</string>
<key>CFBundleIconFile</key><string>Fluxora.icns</string>
<key>CFBundleName</key><string>Fluxora</string>
<key>CFBundleIdentifier</key><string>io.github.tangzhizzz.fluxora</string>
<key>CFBundleExecutable</key><string>Fluxora</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>$version</string>
<key>CFBundleVersion</key><string>$build</string>
<key>LSMinimumSystemVersion</key><string>13.0</string>
<key>CFBundleDisplayName</key><string>Fluxora</string>
<key>LSApplicationCategoryType</key><string>public.app-category.utilities</string>
</dict></plist>
PLIST
codesign --force --sign - "$app"
codesign --verify --strict "$app"
