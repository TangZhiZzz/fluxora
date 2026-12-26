#!/bin/sh
set -eu
cd "$(dirname "$0")"
work=$(mktemp -d "${TMPDIR:-/tmp}/flow-pkg.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
mkdir -p dist "$work/root"
FLOW_OUTPUT_DIR="$work/root" ./build.sh
app="$work/root/流速.app"
version=$(plutil -extract CFBundleShortVersionString raw "$app/Contents/Info.plist")
arch=$(lipo -archs "$app/Contents/MacOS/NetFlow")
pkg="Flow-$version-$arch.pkg"
# 固定安装位置，避免更新到测试目录或废纸篓中的旧副本。
pkgbuild --analyze --root "$work/root" "$work/components.plist"
plutil -replace 0.BundleIsRelocatable -bool NO "$work/components.plist"
plutil -replace 0.BundleOverwriteAction -string upgrade "$work/components.plist"
pkgbuild --root "$work/root" --component-plist "$work/components.plist" \
  --install-location /Applications --ownership recommended \
  --identifier io.github.tangzhizzz.netfluss-rs.pkg --version "$version" "$work/Flow.pkg"
cat > "$work/distribution.xml" <<XML
<installer-gui-script minSpecVersion="2">
<title>流速 $version</title>
<options customize="never" hostArchitectures="$arch" require-scripts="false"/>
<domains enable_anywhere="false" enable_currentUserHome="false" enable_localSystem="true"/>
<allowed-os-versions><os-version min="13.0"/></allowed-os-versions>
<choices-outline><line choice="flow"/></choices-outline>
<choice id="flow" title="流速" visible="false"><pkg-ref id="io.github.tangzhizzz.netfluss-rs.pkg"/></choice>
<pkg-ref id="io.github.tangzhizzz.netfluss-rs.pkg" version="$version">Flow.pkg</pkg-ref>
</installer-gui-script>
XML
productbuild --distribution "$work/distribution.xml" --package-path "$work" "$work/$pkg"
pkgutil --expand-full "$work/$pkg" "$work/expanded"
payload="$work/expanded/Flow.pkg/Payload/流速.app"
codesign --verify --deep --strict "$payload"
diff -qr "$app" "$payload"
grep 'install-location="/Applications"' "$work/expanded/Flow.pkg/PackageInfo"
mv "$work/$pkg" "dist/$pkg"
cd dist
shasum -a 256 "$pkg" > "$pkg.sha256"
cat "$pkg.sha256"
