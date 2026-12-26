"""Stage the repository engine and its pinned dependencies for Win32 only."""
from hashlib import sha256
from pathlib import Path
import os
import shutil
import subprocess
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[2]
ENGINE = ROOT / "cocos2dx" / "cocos2d-x-cocos2d-x-3.17" / "cocos2d-x-cocos2d-x-3.17"
ENGINE = Path(os.environ.get("COCOS317_SOURCE", ENGINE)).resolve()
STAGE = ROOT / "build" / "qa32"
ARCHIVE = STAGE / "deps.zip"
URL = "https://codeload.github.com/cocos2d/cocos2d-x-3rd-party-libs-bin/zip/refs/tags/v3-deps-142"
DIGEST = "8ca87af34eba88f7fdb6ce2dac5f6f238b1f74ec3780f4dc233610bc72404272"


def stage():
    if not (ENGINE / "cocos/2d/libcocos2d.vcxproj").is_file():
        raise RuntimeError("Set COCOS317_SOURCE to an unpacked Cocos2d-x 3.17 tree")
    if ENGINE == STAGE:
        raise RuntimeError("Use a separate engine source directory")
    STAGE.mkdir(parents=True, exist_ok=True)
    if (ENGINE / "licenses").is_dir():
        shutil.copytree(ENGINE / "licenses", STAGE / "licenses", dirs_exist_ok=True)
    if not ARCHIVE.exists():
        temp = ARCHIVE.with_suffix(".part")
        urllib.request.urlretrieve(URL, temp)
        temp.replace(ARCHIVE)
    if sha256(ARCHIVE.read_bytes()).hexdigest() != DIGEST:
        raise RuntimeError(f"Unexpected v3-deps-142 archive: {ARCHIVE}")
    for name in ("cocos", "extensions", "external"):
        shutil.copytree(ENGINE / name, STAGE / name, dirs_exist_ok=True)
    with zipfile.ZipFile(ARCHIVE) as archive:
        for entry in archive.infolist():
            parts = Path(entry.filename).parts[1:]
            if entry.is_dir() or not parts or parts[0] in {
                "linux-specific", "android-specific", "win10-specific", "fbx-conv",
                "lua", "spidermonkey"
            }:
                continue
            if any(p in parts for p in ("android", "ios", "mac", "linux", "tizen")):
                continue
            target = STAGE.joinpath("external", *parts)
            target.parent.mkdir(parents=True, exist_ok=True)
            with archive.open(entry) as src, target.open("wb") as dst:
                shutil.copyfileobj(src, dst)


    # The 3.17 distance field sources use Western European comments.
    for path in (STAGE / "external/edtaa3func").glob("edtaa3func.*"):
        if path.suffix in {".cpp", ".h"}:
            path.write_bytes(path.read_bytes().decode("latin1").encode("utf-8"))


def build():
    locator = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    vs = subprocess.check_output([locator, "-latest", "-products", "*", "-requires",
                                  "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
                                  "-property", "installationPath"], text=True).strip()
    msbuild = Path(vs) / "MSBuild/Current/Bin/MSBuild.exe"
    subprocess.run([msbuild, STAGE / "cocos/2d/libcocos2d.vcxproj", "/t:Rebuild",
                    "/p:Platform=Win32", "/p:Configuration=Release", "/p:PlatformToolset=v145",
                    "/p:WindowsTargetPlatformVersion=10.0", f"/p:SolutionDir={STAGE}\\",
                    f"/p:ForceImportBeforeCppTargets={Path(__file__).with_name('cocos_win32.props').resolve()}",
                    "/v:minimal", "/clp:Summary"], check=True)


if __name__ == "__main__":
    stage()
    build()
