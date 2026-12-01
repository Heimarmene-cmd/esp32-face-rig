from pathlib import Path
import re
from typing import NamedTuple


class Face(NamedTuple):
    command: str
    label: str
    group: str


class Reaction(NamedTuple):
    command: str
    label: str
    description: str


INCLUDE = Path(__file__).resolve().parents[1] / "components" / "face" / "include"
FACE_RECORD = re.compile(r'PANEL_FACE\([A-Z_]+, "([a-z_]+)", "([^"]+)", "([^"]+)", [A-Z_]+\)')
REACTION_RECORD = re.compile(r'PANEL_REACTION\([A-Z_]+, ([a-z_]+), "([^"]+)", "([^"]+)"\)')


def read_records(path: Path, pattern: re.Pattern[str]):
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("//"):
            continue
        entry = pattern.fullmatch(line)
        if entry is None:
            raise ValueError(f"Invalid entry in {path.name}: {line}")
        yield entry.groups()


FACES = tuple(Face(*fields) for fields in read_records(INCLUDE / "panel_face_catalog.def", FACE_RECORD))
REACTIONS = tuple(Reaction(*fields) for fields in read_records(INCLUDE / "panel_face_reactions.def", REACTION_RECORD))
FACE_LABELS = {face.command: face.label for face in FACES}
REACTION_LABELS = {reaction.command: reaction.label for reaction in REACTIONS}


def describe_catalog() -> dict:
    return {
        "expressions": [face._asdict() for face in FACES],
        "reactions": [reaction._asdict() for reaction in REACTIONS],
        "intensity": {"min": 0, "max": 100, "default": 100},
    }
