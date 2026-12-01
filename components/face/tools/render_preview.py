"""Render and verify the 240 × 240 preview using the firmware's C renderer."""

import argparse
import os
from pathlib import Path
from runpy import run_path
import subprocess
import sys
from tempfile import TemporaryDirectory

FACE = Path(__file__).resolve().parents[1]
SCREEN = (240, 240)
FRAME_BYTES = SCREEN[0] * SCREEN[1] * 2
FRAME_MS = 30


def compile_renderer(compiler, output, live=False):
    with TemporaryDirectory(prefix="panel-face-") as temporary:
        scratch = Path(temporary)
        (scratch / "esp_err.h").write_text(
            "#pragma once\n"
            "typedef int esp_err_t;\n"
            "#define ESP_OK 0\n#define ESP_FAIL (-1)\n"
            "#define ESP_ERR_INVALID_ARG 0x102\n#define ESP_ERR_INVALID_STATE 0x103\n",
            encoding="ascii",
        )
        live_options = ["-shared", "-static-libgcc", "-DPANEL_FACE_SYNC_DLL"] if live else []
        subprocess.run(
            [
                compiler, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                "-I", scratch, "-I", FACE / "include", "-I", FACE.parent / "display" / "include",
                "-I", FACE.parent / "board" / "include", FACE / "panel_face.c",
                FACE / "face_art.c", FACE / "face_motion.c", FACE / "face_reaction.c",
                FACE / "face_rig.c", FACE / "face_renderer.c", FACE / "face_clip.c",
                FACE / "tools" / "preview.c", *live_options, "-lm",
                "-o", output,
            ],
            check=True,
        )


def read_frames(runner, *arguments):
    from PIL import Image

    frames = []
    with subprocess.Popen([runner, *arguments], stdout=subprocess.PIPE) as preview:
        while data := preview.stdout.read(FRAME_BYTES):
            if len(data) != FRAME_BYTES:
                raise ValueError("Truncated RGB565 frame")
            frames.append(Image.frombytes("RGB", SCREEN, data, "raw", "BGR;16"))
        if preview.wait() != 0:
            raise RuntimeError("The C preview verification failed")
    return frames


def save_gif(frames, output):
    from PIL import Image, ImageSequence

    assert frames[0].tobytes() == frames[-1].tobytes(), "The preview must return to its opening pose"
    colors = sorted({color for frame in frames for _, color in frame.getcolors(256)})
    palette = Image.new("P", (1, 1))
    palette.putpalette([channel for color in colors for channel in color])
    indexed = [frame.quantize(palette=palette, dither=Image.Dither.NONE) for frame in frames]
    indexed[0].save(output, save_all=True, append_images=indexed[1:], duration=FRAME_MS, loop=0, optimize=True)

    # GIF stores unchanged holds as one longer frame. Verify the pixels over time.
    cursor = 0
    with Image.open(output) as animation:
        assert animation.size == SCREEN and animation.info.get("loop") == 0
        for frame in ImageSequence.Iterator(animation):
            slices, extra = divmod(frame.info["duration"], FRAME_MS)
            assert slices > 0 and extra == 0
            pixels = frame.convert("RGB").tobytes()
            for reference in frames[cursor : cursor + slices]:
                assert reference.tobytes() == pixels
            cursor += slices
    assert cursor == len(frames)


def save_catalog(frames, output):
    from PIL import Image, ImageDraw, ImageFont

    faces = run_path(str(FACE.parents[1] / "tools" / "panel_face_catalog.py"))["FACES"]
    assert len(frames) == len(faces), "The desktop catalog and firmware must have the same number of faces"
    assert len({frame.tobytes() for frame in frames}) == len(faces), "Catalog poses must look distinct"
    columns = 8
    rows = (len(frames) + columns - 1) // columns
    tile_width, tile_height = 134, 146
    overview = Image.new("RGB", (columns * tile_width + 12, rows * tile_height + 12), "#101a28")
    draw = ImageDraw.Draw(overview)
    font_path = Path(os.getenv("WINDIR", "C:/Windows")) / "Fonts" / "msyh.ttc"
    font = ImageFont.truetype(str(font_path), 13) if font_path.is_file() else ImageFont.load_default()
    for index, (frame, face) in enumerate(zip(frames, faces, strict=True)):
        x = 12 + index % columns * tile_width
        y = 12 + index // columns * tile_height
        overview.paste(frame.resize((120, 120), Image.Resampling.NEAREST), (x, y))
        label = face.label if font_path.is_file() else face.command
        draw.text((x + 60, y + 131), label, fill="#edf5ff", font=font, anchor="mm")
    overview.save(output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default=os.environ.get("CC", "gcc"), help="GCC or Clang executable")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--catalog", type=Path, help="Also render and validate a sheet of all expressions")
    parser.add_argument("--clip", type=Path, help="Render a custom JSON clip through the firmware player")
    parser.add_argument("--desktop-library", type=Path, help="Build the Windows live-preview renderer")
    args = parser.parse_args()
    if args.desktop_library:
        compile_renderer(args.cc, args.desktop_library, live=True)
        print(f"Built {args.desktop_library}")
        return
    arguments = []
    output = args.output or FACE / ("clip_preview.gif" if args.clip else "preview.gif")
    if args.clip:
        sys.path.insert(0, str(FACE.parents[1] / "tools"))
        from face_rig import encode_clip, load_clip

        arguments = ["clip", encode_clip(load_clip(args.clip)).hex()]
    with TemporaryDirectory(prefix="panel-face-preview-") as temporary:
        runner = Path(temporary) / ("preview.exe" if os.name == "nt" else "preview")
        compile_renderer(args.cc, runner)
        save_gif(read_frames(runner, *arguments), output)
        if args.catalog:
            save_catalog(read_frames(runner, "catalog"), args.catalog)
            print(f"Verified {args.catalog}")
    print(f"Verified {output} ({output.stat().st_size:,} bytes)")


if __name__ == "__main__":
    main()
