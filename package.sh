#!/bin/sh
set -eu
cd "$(dirname "$0")"
work=$(mktemp -d "${TMPDIR:-/tmp}/fluxora-pkg.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
mkdir -p dist "$work/root"
FLOW_OUTPUT_DIR="$work/root" ./build.sh
app="$work/root/Fluxora.app"
version=$(plutil -extract CFBundleShortVersionString raw "$app/Contents/Info.plist")
arch=$(lipo -archs "$app/Contents/MacOS/Fluxora")
pkg="Fluxora-$version-$arch.pkg"
# 固定安装位置，避免更新到测试目录或废纸篓中的旧副本。
pkgbuild --analyze --root "$work/root" "$work/components.plist"
plutil -replace 0.BundleIsRelocatable -bool NO "$work/components.plist"
plutil -replace 0.BundleOverwriteAction -string upgrade "$work/components.plist"
pkgbuild --root "$work/root" --component-plist "$work/components.plist" \
  --install-location /Applications --ownership recommended \
  --identifier io.github.tangzhizzz.netfluss-rs.pkg --version "$version" "$work/Fluxora.pkg"
cat > "$work/distribution.xml" <<XML
<installer-gui-script minSpecVersion="2">
<title>Fluxora · 流光 $version</title>
<options customize="never" hostArchitectures="$arch" require-scripts="false"/>
<domains enable_anywhere="false" enable_currentUserHome="false" enable_localSystem="true"/>
<allowed-os-versions><os-version min="13.0"/></allowed-os-versions>
<choices-outline><line choice="fluxora"/></choices-outline>
<choice id="fluxora" title="Fluxora · 流光" visible="false"><pkg-ref id="io.github.tangzhizzz.netfluss-rs.pkg"/></choice>
<pkg-ref id="io.github.tangzhizzz.netfluss-rs.pkg" version="$version">Fluxora.pkg</pkg-ref>
</installer-gui-script>
XML
productbuild --distribution "$work/distribution.xml" --package-path "$work" "$work/$pkg"
pkgutil --expand-full "$work/$pkg" "$work/expanded"
payload="$work/expanded/Fluxora.pkg/Payload/Fluxora.app"
codesign --verify --deep --strict "$payload"
diff -qr "$app" "$payload"
grep 'install-location="/Applications"' "$work/expanded/Fluxora.pkg/PackageInfo"
mv "$work/$pkg" "dist/$pkg"
cd dist
shasum -a 256 "$pkg" > "$pkg.sha256"
cat "$pkg.sha256"
