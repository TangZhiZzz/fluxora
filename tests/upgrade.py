"""在临时目录模拟应用包替换。不会执行系统安装或修改用户设置。"""
import hashlib
import plistlib
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory


def expand(pkg, root):
    expected = Path(str(pkg) + ".sha256").read_text().split()[0]
    assert hashlib.sha256(pkg.read_bytes()).hexdigest() == expected
    subprocess.run(["pkgutil", "--expand-full", pkg, root], check=True)
    app = root / "Fluxora.pkg/Payload/Fluxora.app"
    meta = plistlib.loads((app / "Contents/Info.plist").read_bytes())
    assert meta["CFBundleIdentifier"] == "io.github.tangzhizzz.fluxora"
    assert meta["CFBundleShortVersionString"] == pkg.name.split("-")[1]
    assert 'install-location="/Applications"' in (root / "Fluxora.pkg/PackageInfo").read_text()
    return app, int(meta["CFBundleVersion"])


with TemporaryDirectory() as folder:
    directory = Path(folder)
    old, new = [expand(Path(source), directory / str(i)) for i, source in enumerate(sys.argv[1:])]
    assert old[1] < new[1]
    target = directory / "Applications/Fluxora.app"
    for payload, build in (old, new, old):
        if target.exists():
            shutil.rmtree(target)
        shutil.copytree(payload, target, symlinks=True)
        assert list(target.parent.glob("*.app")) == [target]
        subprocess.run(["codesign", "--verify", "--deep", "--strict", target], check=True)
        subprocess.run([target / "Contents/MacOS/Fluxora", "--check", "-autoCheck", "NO"],
                       timeout=30, check=True)
        print("临时应用包验证通过", build)
