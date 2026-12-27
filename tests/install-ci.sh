#!/bin/bash
# 仅用于 GitHub 的一次性 macOS 构建机。拒绝在本地或已有安装的机器上运行。
set -euo pipefail
[[ "${GITHUB_ACTIONS:-}" == true && "${FLUXORA_CI_HOST:-}" == github-hosted ]]
[[ "${RUNNER_OS:-}" == macOS && "${RUNNER_ARCH:-}" == ARM64 ]]
[[ "${GITHUB_REPOSITORY:-}" == TangZhiZzz/fluxora ]]
[[ "$GITHUB_EVENT_NAME" == push && "$GITHUB_REF" == refs/heads/main ]]
cd "$(dirname "$0")/.."
app=/Applications/Fluxora.app
bundle=io.github.tangzhizzz.fluxora
database="$HOME/Library/Application Support/Fluxora/Fluxora.sqlite3"
[[ ! -e "$app" && ! -e "$database" ]]
if pkgutil --pkg-info "$bundle.pkg" >/dev/null 2>&1 || defaults read "$bundle" >/dev/null 2>&1; then
    echo "测试机已有安装记录，停止演练" >&2
    exit 1
fi
version=$(./version.sh)
pkg="$PWD/dist/Fluxora-$version-arm64.pkg"
(cd dist && shasum -a 256 -c "Fluxora-$version-arm64.pkg.sha256")
old="$RUNNER_TEMP/Fluxora-1.2.1-arm64.pkg"
curl -q -fsSL --retry 3 --max-time 90 -o "$old" \
    https://github.com/TangZhiZzz/fluxora/releases/download/v1.2.1/Fluxora-1.2.1-arm64.pkg
printf '44a0f03949565207a04c4ab3213415a342f02f6d52df8f479ee19589c06b0ced  %s\n' "$old" | shasum -a 256 -c -
install_and_check() {
    local package="$1" expected="$2"
    sudo -n /usr/sbin/installer -pkg "$package" -target /
    local info="$app/Contents/Info.plist"
    [[ "$(plutil -extract CFBundleIdentifier raw "$info")" == "$bundle" ]]
    [[ "$(plutil -extract CFBundleShortVersionString raw "$info")" == "$expected" ]]
    pkgutil --pkg-info-plist "$bundle.pkg" > "$RUNNER_TEMP/receipt.plist"
    [[ "$(plutil -extract pkg-version raw "$RUNNER_TEMP/receipt.plist")" == "$expected" ]]
    codesign --verify --strict --deep "$app"
    python3 - <<'PY'
from pathlib import Path
import plistlib
matches = []
for root in (Path("/Applications"), Path.home() / "Applications"):
    for file in root.glob("*.app/Contents/Info.plist"):
        try:
            bundle = plistlib.loads(file.read_bytes()).get("CFBundleIdentifier")
        except (OSError, ValueError, plistlib.InvalidFileException):
            continue
        if bundle == "io.github.tangzhizzz.fluxora":
            matches.append(file.parents[1])
assert matches == [Path("/Applications/Fluxora.app")], matches
PY
    echo "已核对安装位置、唯一入口、应用签名和安装收据 $expected"
}
check_data() {
    [[ "$(defaults read "$bundle" bits)" == 1 ]]
    [[ "$(sqlite3 -readonly "$database" 'PRAGMA quick_check; SELECT sum(down+up) FROM daily;')" == $'ok\n579' ]]
    echo "偏好设置和历史样例保持完整"
}
install_and_check "$old" 1.2.1
mkdir -p "$(dirname "$database")"
defaults write "$bundle" bits -bool true
sqlite3 "$database" "CREATE TABLE daily(day TEXT,name TEXT,down INTEGER,up INTEGER,PRIMARY KEY(day,name));
                     INSERT INTO daily VALUES('2024-02-29','',123,456);"
install_and_check "$pkg" "$version"
check_data
install_and_check "$old" 1.2.1
check_data
