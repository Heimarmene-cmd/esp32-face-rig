"""List and control the ESP32 face library over USB."""

import argparse
import json
from pathlib import Path
from queue import Empty, SimpleQueue
from time import monotonic

from face_rig import Clip, describe_rig, encode_clip, load_clip, sample_clip
from panel_face_catalog import FACE_LABELS, REACTION_LABELS, describe_catalog


def queue_command(port: str, command: str, confirmation: str) -> None:
    from panel_serial_link import Command, PanelSerialLink

    events = SimpleQueue()
    link = PanelSerialLink(port, events)
    deadline = monotonic() + 8
    link.start()
    try:
        while True:
            try:
                event, value = events.get(timeout=max(0, deadline - monotonic()))
            except Empty:
                raise TimeoutError(f"Timed out waiting for {port} to respond.") from None
            if event == "connected":
                link.submit(Command(command))
                deadline = monotonic() + 5
            elif event == "disconnected":
                raise OSError(value or f"{port} disconnected.")
            elif event == "line":
                if value == confirmation:
                    return
                if value.startswith(("Usage:", "Intensity must be", "Invalid face clip")):
                    raise RuntimeError(value)
    finally:
        link.close()
        link.thread.join(timeout=1)


def play_clip(port: str, clip: Clip) -> dict:
    queue_command(port, f"face clip {encode_clip(clip).hex()}", "Clip queued")
    return {
        "queued": True, "port": port, "keyframes": len(clip.keyframes),
        "duration_ms": clip.duration_ms, "loop": clip.loop,
    }


def select_face(port: str, action: str, name: str, intensity: int) -> dict:
    labels = {"set": FACE_LABELS, "react": REACTION_LABELS}.get(action)
    if labels is None or name not in labels:
        raise ValueError(f"Unknown {action} name {name!r}. Use list to see available names.")
    if type(intensity) is not int or not 0 <= intensity <= 100:
        raise ValueError("Intensity must be an integer from 0 to 100.")
    prefix = "face react" if action == "react" else "face"
    confirmation = "Reaction" if action == "react" else "Face"
    queue_command(port, f"{prefix} {name} {intensity}", f"{confirmation} queued: {name}")
    return {"queued": True, "port": port, "action": action, "name": name, "intensity": intensity}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_subparsers(dest="action", required=True)
    actions.add_parser("list", help="Print names, labels and reaction descriptions as JSON")
    actions.add_parser("rig", help="Print the versioned face rig and its controls as JSON")
    sampler = actions.add_parser("sample", help="Inspect a pose from a JSON clip without hardware")
    sampler.add_argument("clip", type=Path)
    sampler.add_argument("--at", type=int, default=0, metavar="MS")
    player = actions.add_parser("play", help="Play a JSON keyframe clip on the ESP32")
    player.add_argument("clip", type=Path)
    player.add_argument("--port", default="COM6")
    for action, help_text in (("set", "Select an expression"), ("react", "Play a reaction once")):
        command = actions.add_parser(action, help=help_text)
        command.add_argument("name")
        command.add_argument("--port", default="COM6")
        command.add_argument("--intensity", type=int, default=100, metavar="0..100")
    args = parser.parse_args()

    if args.action == "list":
        print(json.dumps(describe_catalog()))
        return 0
    if args.action == "rig":
        print(json.dumps(describe_rig()))
        return 0
    if args.action in ("sample", "play"):
        try:
            clip = load_clip(args.clip)
            if args.action == "sample":
                print(json.dumps({"ms": args.at, "pose": sample_clip(clip, args.at)}))
                return 0
            print(json.dumps(play_clip(args.port, clip)))
        except (ImportError, OSError, RuntimeError, ValueError) as error:
            print(json.dumps({"error": str(error)}))
            return 1
        return 0

    try:
        print(json.dumps(select_face(args.port, args.action, args.name, args.intensity)))
    except ValueError as error:
        parser.error(str(error))
    except (ImportError, OSError, RuntimeError) as error:
        print(json.dumps({"queued": False, "port": args.port, "error": str(error)}))
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
