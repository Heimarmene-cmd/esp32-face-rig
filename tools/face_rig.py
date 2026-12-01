"""Describe, validate and sample versioned face clips using only the standard library."""

import json
from pathlib import Path
import re
import struct
from typing import NamedTuple

from panel_face_catalog import INCLUDE, read_records


RIG_ID = "esp32-face-v1"
MAX_FRAMES = 16
MAX_DURATION_MS = 10000
FRAME_PATTERN = re.compile(
    r'PANEL_FACE_CHANNEL\([A-Z_]+, ([a-z_]+), ([a-z_]+), (-?\d+), (-?\d+), "([^"]+)"\)'
)
BONES = {
    "head": None,
    "left_brow": "head",
    "right_brow": "head",
    "left_eye": "head",
    "right_eye": "head",
    "left_pupil": "left_eye",
    "right_pupil": "right_eye",
    "left_lid": "left_eye",
    "right_lid": "right_eye",
    "jaw": "head",
    "upper_lip": "head",
    "lower_lip": "jaw",
}
TARGET_GROUPS = {"gaze": ["left_pupil", "right_pupil"], "lips": ["upper_lip", "lower_lip"]}
CHANNELS = {
    name: {
        "bones": TARGET_GROUPS.get(target, [target]),
        "min": int(minimum),
        "max": int(maximum),
        "neutral": 0,
        "description": description,
    }
    for name, target, minimum, maximum, description in read_records(
        INCLUDE / "panel_face_channels.def", FRAME_PATTERN
    )
}


class Keyframe(NamedTuple):
    ms: int
    channels: tuple[int, ...]


class Clip(NamedTuple):
    keyframes: tuple[Keyframe, ...]
    loop: bool

    @property
    def duration_ms(self) -> int:
        return self.keyframes[-1].ms


def describe_rig() -> dict:
    return {
        "rig": RIG_ID,
        "bones": BONES,
        "channels": CHANNELS,
        "units": "percent of control travel",
        "clip": {
            "max_keyframes": MAX_FRAMES,
            "max_duration_ms": MAX_DURATION_MS,
            "interpolation": "smoothstep",
            "first_keyframe_ms": 0,
            "missing_channels": "Carry forward the previous keyframe, starting from neutral.",
            "end": "Hold the final pose, or repeat when loop is true and the first and last poses match.",
        },
    }


def parse_clip(document: object) -> Clip:
    if not isinstance(document, dict) or set(document) - {"rig", "keyframes", "loop"}:
        raise ValueError("A clip must contain rig, keyframes and an optional loop flag.")
    if document.get("rig") != RIG_ID:
        raise ValueError(f"Clip rig must be {RIG_ID}.")
    loop = document.get("loop", False)
    if type(loop) is not bool:
        raise ValueError("loop must be a boolean.")
    entries = document.get("keyframes")
    if not isinstance(entries, list) or not 1 <= len(entries) <= MAX_FRAMES:
        raise ValueError(f"keyframes must contain 1 to {MAX_FRAMES} poses.")

    pose = dict.fromkeys(CHANNELS, 0)
    frames = []
    previous_ms = -1
    for index, entry in enumerate(entries):
        if not isinstance(entry, dict) or set(entry) - {"ms", "pose"}:
            raise ValueError(f"Keyframe {index} must contain ms and a pose.")
        ms = entry.get("ms")
        if type(ms) is not int or ms <= previous_ms or ms > MAX_DURATION_MS or (index == 0 and ms != 0):
            raise ValueError(f"Keyframe times must start at 0 and increase to at most {MAX_DURATION_MS} ms.")
        values = entry.get("pose")
        if not isinstance(values, dict):
            raise ValueError(f"Keyframe {index} pose must be an object.")
        for channel, value in values.items():
            spec = CHANNELS.get(channel)
            if spec is None:
                raise ValueError(f"Unknown face control {channel!r} in keyframe {index}.")
            if type(value) is not int or not spec["min"] <= value <= spec["max"]:
                raise ValueError(f"{channel} must be an integer from {spec['min']} to {spec['max']}.")
            pose[channel] = value
        frames.append(Keyframe(ms, tuple(pose.values())))
        previous_ms = ms
    if loop and (len(frames) < 2 or frames[0].channels != frames[-1].channels):
        raise ValueError("A looping clip needs at least two keyframes with matching first and last poses.")
    return Clip(tuple(frames), loop)


def load_clip(path: Path) -> Clip:
    return parse_clip(json.loads(path.read_text(encoding="utf-8-sig")))


def sample_clip(clip: Clip, ms: int) -> dict[str, float]:
    if type(ms) is not int or ms < 0:
        raise ValueError("Sample time must be a nonnegative integer in milliseconds.")
    if clip.loop:
        ms %= clip.duration_ms
    for previous, following in zip(clip.keyframes, clip.keyframes[1:]):
        if ms < following.ms:
            t = (ms - previous.ms) / (following.ms - previous.ms)
            eased = t * t * (3 - 2 * t)
            return {
                name: start + (end - start) * eased
                for name, start, end in zip(CHANNELS, previous.channels, following.channels)
            }
    return dict(zip(CHANNELS, clip.keyframes[-1].channels))


def encode_clip(clip: Clip) -> bytes:
    """Pack a validated clip for the ESP32 face clip command."""
    header = bytes((1, int(clip.loop), len(clip.keyframes)))
    keyframe = struct.Struct("<H" + "b" * len(CHANNELS))
    return header + b"".join(keyframe.pack(frame.ms, *frame.channels) for frame in clip.keyframes)
