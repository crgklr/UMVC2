"""Check Video settings and compare real fighter tiles with a fixed stage and HUD."""
import argparse
from pathlib import Path
import struct
import tempfile

from linux_colors import OPTIONS
from linux_colors_fighters import controls
from linux_media import new_card, play, prepare

CONFIG = "renderer = gpu\nwindow = 1280x720\nvsync = off\nresolution = auto\nsprites = sharp\n"
GPU = dict(SDL_VIDEO_DRIVER="offscreen", MVC2_SHOTVIEW="1", MVC2_TEST_PADS="2", MVC2_UNLOCK="1")
FRAME = 2500


def capture(install, disc, root, seed, mode, extra=""):
    folder = root / (mode + ("-detail" if extra else ""))
    prepare(install, folder, seed)
    (folder / "umvc2.cfg").write_text(CONFIG + f"sprite_filter = {mode}\n" + extra)
    log = play(folder, disc, controls((11, 50), ("b1", "b1")), FRAME + 4, (FRAME,), **GPU)
    assert "renderer: gpu" in log
    data = (folder / f"shot_{FRAME}.bmp").read_bytes()
    w, h = struct.unpack_from("<ii", data, 18)
    assert (w, abs(h)) == (1280, 720) and struct.unpack_from("<H", data, 28)[0] == 32
    start = struct.unpack_from("<I", data, 10)[0]
    pixels = memoryview(data)[start:].cast("I")
    return [pixels[y*w:(y+1)*w] for y in (range(h-1, -1, -1) if h > 0 else range(-h))]


def check(install, disc, root):
    seed = new_card(install, disc, root)
    menu = root / "menu"
    prepare(install, menu, seed)
    config = menu / "umvc2.cfg"
    config.write_text(CONFIG)
    # Option Mode, top right pill. Select the first filter, then both optional controls.
    keys = (OPTIONS.split("805:")[0] + "805:right,845:right,935:b4,1020:down,1040:down,1060:down,"
            "1090:right,1120:down,1140:right,1160:down,1180:right,1230:b5")
    play(menu, disc, keys, 1265, (), **GPU)
    detail = "sprite_smoothing = on\nsprite_sharpen = on\n"
    for line in ("sprite_filter = scalefx\n" + detail).splitlines():
        assert line in config.read_text().splitlines(), line

    original = capture(install, disc, root, seed, "off")
    results = []
    for mode, options in (("scalefx", ""), ("xbr", ""), ("omniscale", ""), ("scalefx", detail)):
        shot = capture(install, disc, root, seed, mode, options)
        assert shot not in results, mode
        results.append(shot)
        changed = [0, 0]
        for y, (before, after) in enumerate(zip(original, shot)):
            for x, (a, b) in enumerate(zip(before, after)):
                if a == b:
                    continue
                assert 260 <= y < 690 and (175 <= x < 445 or 760 <= x < 1100), (mode, x, y)
                changed[x > 640] += 1
        # Misaddressing a 96px tile repeats whole blocks inside the silhouettes.
        assert min(changed) > 1000 and (options or sum(changed) < 45000), (mode, changed)
        print(mode, "with detail" if options else "", changed, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("install", type=Path)
    parser.add_argument("disc", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="mvc2-filters-") as tmp:
        check(args.install.resolve(), args.disc.resolve(), Path(tmp))
