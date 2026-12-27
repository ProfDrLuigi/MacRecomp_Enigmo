#!/usr/bin/env python3
"""Build a private Enigmo Deluxe 2.05 app from the supplied installer."""
import argparse
import hashlib
from pathlib import Path
import plistlib
import shutil
import subprocess
import sys
import tempfile
import zipfile
import json

from build import DEPS, IMAGE, NATIVE, ROOT, PORTS

sys.path.insert(0, str(PORTS.parent / "tools"))
from package_app import make_icns

INSTALLER = "af2212b91ffcba2bb37f16379cf89da2369fa7b7fc0538b7645df199795dd391"
PACKED = "2673428baba570de5a632134b48be623336f6b085f5ab354c2d0e74d08d0f04a"
TITLE = "Enigmo Deluxe"
FRAMEWORKS = ("libSDL2-2.0.0.dylib", "libSDL2_ttf-2.0.0.dylib", "libSDL3.dylib")


def check(path, expected):
    with path.open("rb") as source:
        if hashlib.file_digest(source, "sha256").hexdigest() != expected:
            raise ValueError(f"Unrecognized version of {path.name}")


def run(*args):
    subprocess.run(args, check=True)


def unpack_work(archive, build):
    manifest = json.loads((ROOT / "work.json").read_text())
    check(archive, manifest["archive"])
    build.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(archive) as source:
        payload = source.read("work/Enigmo Deluxe.exe")
    if hashlib.sha256(payload).hexdigest() != IMAGE:
        raise ValueError("Unexpected game image in work.zip")
    executable = build / "game.exe"
    if not executable.exists():
        with executable.open("xb") as dest:
            dest.write(payload)
    check(executable, IMAGE)


def prepare(installer, build):
    check(installer, INSTALLER)
    build.mkdir(parents=True, exist_ok=True)
    data = build / "GameData"
    if not data.exists():
        with tempfile.TemporaryDirectory(dir=build) as temp:
            path = Path(temp) / "GameData"
            run("7z", "x", "-y", "-o" + str(path), installer)
            check(path / (TITLE + ".exe"), PACKED)
            path.rename(data)
    packed = data / (TITLE + ".exe")
    check(packed, PACKED)
    executable = build / "game.exe"
    if not executable.exists():
        with tempfile.TemporaryDirectory(dir=build) as temp:
            path = Path(temp) / "game.exe"
            run(DEPS / "tools/enigmo/upx/5.2.0/bin/upx", "-d", "-o", path, packed)
            check(path, IMAGE)
            path.rename(executable)
    check(executable, IMAGE)


def package(build, out):
    if out.exists() or out.is_symlink():
        raise FileExistsError(out)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage = Path(tmp) / out.name
        contents = stage / "Contents"
        bin_dir = contents / "MacOS"
        res = contents / "Resources"
        libs = contents / "Frameworks"
        licenses = res / "Licenses"
        for directory in (bin_dir, res, libs, licenses):
            directory.mkdir(parents=True, exist_ok=True)
        shutil.copy2(ROOT / "work.json", res)
        for folder in (ROOT / "locales").glob("*.lproj"):
            shutil.copytree(folder, res / folder.name)
        icon = Path(tmp) / "original.png"
        icon_tool = Path(tmp) / "makeIcon"
        run("clang", "-arch", "arm64", "-mmacosx-version-min=26.6", "-fobjc-arc",
            "-framework", "AppKit", ROOT / "Icon.m", "-o", icon_tool)
        run(icon_tool, icon)
        if not make_icns(icon.read_bytes(), True, str(res / "Enigmo.icns"), tmp):
            raise RuntimeError("Unable to create the app icon")
        notices = {
            "PCRecomp.txt": NATIVE.parents[1] / "LICENSE",
            "Recompiler.txt": PORTS / "fizzwizzle/recompiler/LICENSE",
            "SDL2-compat.txt": "/opt/homebrew/opt/sdl2-compat/LICENSE.txt",
            "SDL3.txt": "/opt/homebrew/opt/sdl3/LICENSE.txt",
            "SDL2_ttf.txt": "/opt/homebrew/opt/sdl2_ttf/LICENSE.txt",
            "Ogg.txt": "/opt/homebrew/opt/libogg/COPYING",
            "Vorbis.txt": "/opt/homebrew/opt/libvorbis/COPYING",
        }
        for name, source in notices.items():
            shutil.copyfile(source, licenses / name)
        for name in FRAMEWORKS:
            shutil.copy2(build / "Frameworks" / name, libs)
        helper = bin_dir / "enigmo-arm64"
        shutil.copy2(build / "enigmo-arm64", helper)
        launcher = bin_dir / "EnigmoLauncher"
        run("clang", "-arch", "arm64", "-mmacosx-version-min=26.6", "-fobjc-arc", "-O2",
            "-framework", "AppKit", "-framework", "Metal", "-framework", "CoreGraphics", "-framework", "QuartzCore", ROOT / "Launcher.m", "-o", launcher)
        info = {
            "CFBundleIdentifier": "org.pcnative.enigmo-deluxe",
            "CFBundleName": TITLE, "CFBundleDisplayName": TITLE,
            "CFBundleExecutable": launcher.name, "CFBundleIconFile": "Enigmo.icns",
            "CFBundlePackageType": "APPL", "CFBundleInfoDictionaryVersion": "6.0",
            "CFBundleVersion": "1.1.0", "CFBundleShortVersionString": "1.1.0",
            "LSMinimumSystemVersion": "26.6", "NSHighResolutionCapable": True,
            "LSApplicationCategoryType": "public.app-category.puzzle-games",
            "CFBundleDevelopmentRegion": "en", "CFBundleLocalizations": ["en", "fr", "de", "es", "it", "sv", "nl"],
        }
        (contents / "Info.plist").write_bytes(plistlib.dumps(info))
        for binary in (*sorted(libs.iterdir()), helper, launcher):
            dependencies = subprocess.check_output(["otool", "-L", binary], text=True).splitlines()[1:]
            for line in dependencies:
                dependency = line.strip().split()[0]
                if not dependency.startswith(("/usr/lib/", "/System/Library/", "@rpath/", "@loader_path/")):
                    raise ValueError(f"External dependency: {dependency}")
            run("codesign", "--force", "--sign", "-", binary)
        run("codesign", "--force", "--sign", "-", stage)
        run("codesign", "--verify", "--deep", "--strict", stage)
        stage.rename(out)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("installer", type=Path)
    parser.add_argument("build", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    if args.installer.suffix.lower() == ".zip":
        unpack_work(args.installer, args.build)
    else:
        prepare(args.installer, args.build)
    run(sys.executable, "-B", ROOT / "build.py", args.build, "--lift")
    package(args.build, args.out)
