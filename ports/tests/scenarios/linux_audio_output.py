"""Measure the packaged game's actual output with a temporary PulseAudio sink.

Requires pactl, parec, pacat and a running PulseAudio-compatible server. Pass
--pipewire to also exercise pw-cat with the PulseAudio connection refused.
"""
import argparse
from array import array
import os
from pathlib import Path
import subprocess
import tempfile
import time

from linux_media import environment


def measure(image, data, root, mode):
    folder = root / mode
    folder.mkdir()
    sink = f"umvc2test{os.getpid()}"
    name = f"UMVC2Test{os.getpid()}"
    (folder / "alsa.conf").write_text("pcm.!default { type pipewire }\n")
    (folder / "empty").mkdir()
    env = environment(folder, "250:start,400:start", 510, MVC2_DATA=str(data), MVC2_SOUND="1",
                      MVC2_FL_AUDIO="1", MVC2_FPS="59.94005994", MVC2_SNDDBG="0",
                      SDL_AUDIO_DRIVER="pulseaudio" if mode == "sdl" else "alsa",
                      ALSA_CONFIG_PATH=str(folder / "alsa.conf"), ALSA_PLUGIN_DIR=str(folder / "empty"),
                      PULSE_SINK=sink, PIPEWIRE_NODE=sink)
    if mode == "pipewire":
        env["PULSE_SERVER"] = f"unix:{folder}/missing"
    subprocess.run([image, "--appimage-extract"], cwd=folder, stdout=subprocess.DEVNULL, check=True)
    game = folder / "squashfs-root"
    (game / "umvc2.cfg").write_text(f"renderer = soft\nvsync = off\naudio_device = {name}\n")
    module = subprocess.check_output(["pactl", "load-module", "module-null-sink", f"sink_name={sink}",
                                      "rate=44100", f"sink_properties=device.description={name}"], text=True).strip()
    try:
        samples = folder / "samples.raw"
        with samples.open("wb") as out, subprocess.Popen(
                ["parec", "--raw", "--format=s16le", "--rate=44100", "--channels=2",
                 "-d", sink + ".monitor"], stdout=out) as recorder:
            try:
                result = subprocess.run(["./AppRun"], cwd=game, env=env, capture_output=True, text=True, timeout=40)
                time.sleep(0.3)
            finally:
                recorder.terminate()
    finally:
        subprocess.run(["pactl", "unload-module", module], check=True)
    log = result.stdout + result.stderr
    print(mode, *(line for line in log.splitlines() if "audio:" in line), sep="\n")
    assert result.returncode == 0 and "after 510 frames shown" in log, log[-1200:]
    if mode == "sdl":
        assert name in log and "(pulseaudio)" in log and "starting /usr/bin/" not in log
    else:
        assert "libasound_module_pcm_pipewire.so" in log and "SDL couldn't open" in log
        player = "pw-cat" if mode == "pipewire" else "pacat"
        assert f"starting /usr/bin/{player}" in log
    pcm = array("h", samples.read_bytes())
    active = sum(abs(value) > 10 for value in pcm)
    print(f"{mode}: {active} active samples, peak {max(pcm, default=0)}")
    assert active > 44100 and max(pcm) > 1000, "Silent output"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("data", type=Path)
    parser.add_argument("--pipewire", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="umvc2-audio-") as tmp:
        for mode in ["sdl", "pulse"] + (["pipewire"] if args.pipewire else []):
            measure(args.image.resolve(), args.data.resolve(), Path(tmp), mode)
