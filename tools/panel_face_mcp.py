"""Expose the ESP32 face tools to a local MCP client over stdio."""

import argparse
from threading import Lock
from typing import Any, Literal

from mcp.server.fastmcp import FastMCP

from face_rig import describe_rig, parse_clip, sample_clip
from panel_face_catalog import describe_catalog
from panel_face_tool import play_clip, select_face


def make_server(port: str) -> FastMCP:
    server = FastMCP("ESP32 Face Rig")
    serial_lock = Lock()

    @server.tool()
    def get_face_rig() -> dict[str, Any]:
        """Read the face bones, channel ranges and custom keyframe format."""
        return describe_rig()

    @server.tool()
    def list_face_animations() -> dict[str, Any]:
        """List the named expressions and reaction clips with their labels and meanings."""
        return describe_catalog()

    @server.tool()
    def play_face(name: str, action: Literal["set", "react"] = "set", intensity: int = 100) -> dict[str, Any]:
        """Play a named expression or reaction with intensity from 0 to 100."""
        with serial_lock:
            return select_face(port, action, name, intensity)

    @server.tool()
    def sample_face_clip(clip: dict[str, Any], ms: int = 0) -> dict[str, Any]:
        """Validate a custom clip and calculate its pose at a time in milliseconds."""
        return {"ms": ms, "pose": sample_clip(parse_clip(clip), ms)}

    @server.tool()
    def play_face_clip(clip: dict[str, Any]) -> dict[str, Any]:
        """Play a custom JSON clip on the face. Use get_face_rig for its format."""
        validated = parse_clip(clip)
        with serial_lock:
            return play_clip(port, validated)

    return server


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="COM6")
    make_server(parser.parse_args().port).run(transport="stdio")
