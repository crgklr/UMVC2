"""Check the Linux distribution and the manual upgrade documented in PLAYING.md."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile

from test_install import make_profile, require


def check_package(out, version):
    name = f"umvc2-linux-{version}"
    image = f"umvc2-{version}-i686.AppImage"
    expected = {image, "umvc2.cfg", "umvc2-relay", "PLAYING.md", "NOTICE.md", "LICENSE.txt", "recomplauncher.json",
                "licenses/GekkoNet.txt", "licenses/zpp_bits.txt", "licenses/Monocypher.txt",
                "licenses/dr_libs.txt", "licenses/libchdr.txt", "licenses/lzma.txt", "licenses/miniz.txt",
                "licenses/zstd.txt", "licenses/SDL3.txt", "licenses/libxkbcommon.txt",
                "licenses/AppImage-runtime.txt", "licenses/squashfuse.txt", "licenses/libfuse.txt",
                "licenses/LGPL2.txt", "licenses/musl.txt", "licenses/zlib.txt",
                "disc/README.txt"}
    subprocess.run(["sha256sum", "-c", name + ".tar.gz.sha256"], cwd=out, check=True)
    standalone = name + "-i686.AppImage"
    subprocess.run(["sha256sum", "-c", standalone + ".sha256"], cwd=out, check=True)
    with tempfile.TemporaryDirectory(prefix="mvc2 packages ") as tmp:
        old = Path(tmp) / "old"
        profile = make_profile(old)
        new = Path(tmp) / name
        with tarfile.open(out / (name + ".tar.gz")) as archive:
            require(all(m.isdir() or m.isfile() for m in archive), "Expected regular files and directories")
            files = [m.name for m in archive if not m.isdir()]
            require(sorted(files) == sorted(f"{name}/{p}" for p in expected),
                    f"Unexpected Linux package contents {files}")
            archive.extractall(tmp, filter="data")
        for relative in ("mods/stages", "mods/fighters", "mods/music/stages"):
            folder = new / relative
            require(folder.is_dir() and not any(folder.iterdir()), f"Expected an empty {relative}")
        for path in (new / "licenses").iterdir():
            require(path.stat().st_size > 100, f"Missing notice text for {path.name}")
        require((new / "umvc2-relay").stat().st_mode & 0o100, "Relay is not executable")
        app = new / image
        require(app.read_bytes() == (out / standalone).read_bytes(), "Launcher and archive AppImages differ")
        offset = subprocess.check_output([app, "--appimage-offset"], text=True).strip()
        listing = subprocess.check_output(["unsquashfs", "-o", offset, "-ls", app], text=True)
        contents = {".DirIcon", "AppRun", "libSDL3.so.0", "libxkbcommon.so.0",
                    "umvc2.desktop", "umvc2.png", "umvc2", "recomplauncher.json", "umvc2.cfg",
                    "licenses", "NOTICE.md", "LICENSE.txt", "PLAYING.md"}
        contents.update(path for path in expected if path.startswith("licenses/"))
        entries = {line for line in listing.splitlines() if line.startswith("squashfs-root")}
        require(entries == {"squashfs-root"} | {"squashfs-root/" + p for p in contents},
                f"Unexpected AppImage contents {listing}")
        # The packaging image's squashfs-tools predates the -cat option.
        extracted = Path(tmp) / "metadata"
        subprocess.run(["unsquashfs", "-o", offset, "-d", extracted, app],
                       check=True, stdout=subprocess.DEVNULL)
        desktop = (extracted / "umvc2.desktop").read_text().splitlines()
        require({"Exec=umvc2", "Icon=umvc2", f"X-AppImage-Version={version}"} <= set(desktop),
                "AppImage desktop entry does not identify this build")
        require((extracted / "AppRun").samefile(extracted / "umvc2") and
                (extracted / ".DirIcon").samefile(extracted / "umvc2.png"), "AppImage entry point or icon mismatch")
        manifest = (extracted / "recomplauncher.json").read_bytes()
        require(manifest == (new / "recomplauncher.json").read_bytes(), "Archive and AppImage manifests differ")
        require(manifest == (Path(__file__).resolve().parents[1] / "port/dist/recomplauncher.json").read_bytes(),
                "AppImage launcher manifest differs from the release manifest")
        launcher = json.loads(manifest)
        required = [item["id"] for item in launcher["inputs"] if item["role"] == "disc" and not item.get("optional")]
        require(required == ["disc1", "disc2"], "Both Dreamcast games must be required in import order")
        require(launcher["start"]["opens"] == "game", "Play must start the game directly")
        require(launcher["prepare"]["keeps_copy"], "Updates must reuse the imported discs")
        require(launcher["prepare"]["args"] == ["--prepare", "--disc={input:disc1}", "--cvs2-disc={input:disc2}"],
                "Wrong disc import arguments")
        done = set(launcher["prepare"]["done"])
        require({"{data}/manifest.txt", "{data}/fighters/cvs2_PL25_HIT.BIN",
                 "{data}/stages/cvs2_STG0ATEX.BIN",
                 "{data}/fighters/cvs2_PL08PAK.BIN", "{data}/fighters/cvs2_PL08_TBL.BIN",
                 "{data}/fighters/cvs2_PL08_HIT.BIN", "{data}/fighters/cvs2_PL08_FAC.BIN",
                 "{data}/sounds/cvs2_SND_PL08.BIN",
                 "{data}/fighters/cvs2_PL2CPAK.BIN", "{data}/fighters/cvs2_PL2C_TBL.BIN",
                 "{data}/fighters/cvs2_PL2C_HIT.BIN", "{data}/fighters/cvs2_PL2C_FAC.BIN",
                 "{data}/sounds/cvs2_SND_PL2C.BIN",
                 "{data}/fighters/cvs2_PL24PAK.BIN", "{data}/fighters/cvs2_PL24_TBL.BIN",
                 "{data}/fighters/cvs2_PL24_HIT.BIN", "{data}/fighters/cvs2_PL24_FAC.BIN",
                 "{data}/sounds/cvs2_SND_PL24.BIN"} <= done, "An incomplete import may be marked ready")
        for action in ("start", "prepare"):
            require(launcher[action]["program"] == ["umvc2.exe", "umvc2-i686.AppImage", "umvc2"],
                    f"Wrong launcher programs for {action}")
        require(launcher["saves"] == ["{data}/savegame.bin", "{data}/umvc2_colors.json", "{data}/umvc2.cfg"],
                "Launcher backups do not match the portable profile")
        require(launcher["config"][0]["file"][0]["path"] == "{data}/umvc2.cfg", "Wrong launcher config")
        # RecompLauncher starts AppRun without APPIMAGE and creates recompdata first.
        managed = extracted / "recompdata"
        env = {k: v for k, v in os.environ.items() if k != "APPIMAGE" and not k.startswith("MVC2_")}
        env.update(APPDIR=str(extracted), RECOMPLAUNCHER="1", RECOMPLAUNCHER_DATA=str(managed),
                   SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy")
        reported = subprocess.check_output([extracted / "AppRun", "--version"], cwd=tmp, env=env, text=True)
        require(reported.strip() == f"umvc2 {version}" and not managed.exists(), "Version query changed the profile or returned a different build")
        managed.mkdir()
        check = subprocess.run([extracted / "AppRun", "--prepare"], cwd=tmp, env=env, capture_output=True, timeout=20)
        require(check.returncode == 20 and check.stdout.startswith(b"wrong-input disc1 ") and
                "20" in launcher["exit_codes"], f"Unexpected unpacked setup result {check}")
        require((managed / "umvc2.cfg").read_bytes() == (new / "umvc2.cfg").read_bytes(),
                "Missing settings in launcher-managed profile")
        (managed / "umvc2.cfg").write_text("volume=45\n")
        args = [arg.replace("{input:disc1}", str(new / "invalid disc.chd")).replace("{input:disc2}", "missing.chd")
                for arg in launcher["prepare"]["args"]]
        check = subprocess.run([extracted / "AppRun", *args], cwd=tmp, env=env, capture_output=True, timeout=20)
        require(check.returncode == 2 and b"wrong-input disc1 " in check.stdout, f"Wrong disc response {check}")
        require((managed / "umvc2.cfg").read_text() == "volume=45\n" and
                (extracted / "umvc2.cfg").read_bytes() == (new / "umvc2.cfg").read_bytes(),
                "Setup changed the launcher settings or packaged defaults")
        require((new / "umvc2.cfg").read_bytes() != profile["umvc2.cfg"], "Missing settings conflict")
        shutil.copytree(old, new, dirs_exist_ok=True)
        for path, data in profile.items():
            require((new / path).read_bytes() == data, f"Lost player data {path}")
        require(all((new / path).is_file() for path in expected), "Upgrade lost package files")


if __name__ == "__main__":
    check_package(Path(sys.argv[1]), sys.argv[2])
