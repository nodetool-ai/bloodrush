#!/usr/bin/env python3
"""Check both films against the native duel, the editor and the input recordings."""
import json
import os
from pathlib import Path
import subprocess as sp
import sys
import tempfile

out, game = map(Path, sys.argv[1:])
movie = out / "Bloodrush-X.mp4"
proof = out / "source" / "proof"


def streams(path):
    return json.loads(sp.check_output(["ffprobe", "-v", "error", "-show_streams", "-of", "json", path]))["streams"]


def video_hash(path):
    return sp.check_output(["ffmpeg", "-v", "error", "-i", path, "-map", "0:v:0", "-c:v", "copy",
                            "-f", "hash", "-hash", "sha256", "-"])


clean = out / "Bloodrush-No-Voice.mp4"
for path in (movie, clean):
    with path.open("rb") as f:
        header = f.read(1024 * 1024)
    assert 0 < header.find(b"moov") < header.find(b"mdat")
    video, audio = streams(path)
    assert (video["width"], video["height"], video["nb_frames"]) == (1080, 1080, "1200")
    assert (video["codec_name"], video["pix_fmt"], video["avg_frame_rate"]) == ("h264", "yuv420p", "60/1")
    assert (video["color_space"], video["color_range"]) == ("bt709", "tv")
    assert (audio["codec_name"], audio["channels"], audio["sample_rate"]) == ("aac", 2, "48000")
    assert all(abs(float(s["duration"])-20) < .001 for s in (video, audio))
assert video_hash(movie) == video_hash(clean)
cues = json.loads(sp.check_output(["ffprobe", "-v", "error", "-show_packets", "-of", "json",
                                  out / "Bloodrush-X.srt"]))["packets"]
assert len(cues) == 8
end = 0
for cue in cues:
    start, length = float(cue["pts_time"]), float(cue["duration_time"])
    assert end <= start and length > 0
    end = start + length
assert end <= 20

for take in ["wheel", "steel", "frost", "vault", "fox"]:
    result = sp.run([game, "--headless", "--replay", proof / f"{take}.json"],
                    capture_output=True, check=True, text=True)
    assert "verified frames=180" in result.stderr
    if take == "wheel":
        assert '"frame":118,"name":"WHEEL THROW","kind":"Hit"' in result.stderr


def sample(path, index=None, crop="1080:552:0:224"):
    cmd = ["ffmpeg", "-v", "error"]
    if index is not None:
        cmd.extend(["-ss", f"{index/60:.8f}"])
    cmd.extend(["-i", path, "-vf", f"crop={crop}:exact=1,scale=180:92:flags=area,format=gray",
                "-frames:v", "1", "-f", "rawvideo", "-"])
    v = sp.check_output(cmd)
    assert len(v) == 180*92
    return v


def diff(a, b):
    return sum(abs(x-y) for x, y in zip(a, b)) / len(a)


# "You play." stays in place through the whole combo. The underlying fight moves.
caption = "358:96:360:862"
fixed = sample(movie, 130, caption)
assert sum(x > 204 for x in fixed) > len(fixed) * .30
for frame in (144, 165, 180):
    assert diff(fixed, sample(movie, frame, caption)) < 14, frame

with tempfile.TemporaryDirectory() as d:
    swing = Path(d) / "swing.png"
    sp.run([game, "--replay", proof / "steel.json", "--square", "--actions", proof / "intro.actions.json",
            "--ticks", "23", "--clean", "--capture", swing], check=True, capture_output=True,
           env=dict(os.environ, G3_CINEMATIC="1"))
    stage = "1080:626:0:16"
    error = diff(sample(movie, 142, stage), sample(swing, crop=stage))
    assert error < 6, error
    print(f"Native sword swing matches the film at 142. Mean luma error {error:.2f} out of 255.")

    # Exclude the ruler, cursor and 'Same frame' indicator in the native editor.
    # The comparison crops omit the small camera labels at the top of each view.
    first, second = sample(movie, 664), sample(movie, 843)
    assert diff(first, second) > 15
    for image, name, y in [(first, "duel", 252), (second, "crane", 707)]:
        shot = Path(d) / f"{name}.png"
        result = sp.run([game, "--replay", proof / "wheel.json", "--frame", "118", "--square",
                         "--camera", name, "--capture", shot], check=True, capture_output=True, text=True)
        assert "frame=118 health=100 foe=74 hits=2" in result.stderr
        error = diff(image, sample(shot))
        pair = diff(sample(movie, 865, f"822:336:129:{y}"), sample(shot, crop="1080:442:0:334"))
        assert max(error, pair) < 6, (name, error, pair)
        print(f"{name} matches game frame 118. Mean luma error {error:.2f} in playback and {pair:.2f} stacked.")
print("Verified matching pictures, two 20 s stereo mixes, fast start, eight captions and five input tapes.")
