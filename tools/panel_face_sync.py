from ctypes import CDLL, c_char_p, c_int, c_void_p, create_string_buffer
from pathlib import Path


SCREEN_SIZE = 240
LEGACY_POSE_SIZE = 34
POSE_SIZE = 39
PPM_HEADER = f"P6\n{SCREEN_SIZE} {SCREEN_SIZE}\n255\n".encode("ascii")


class FaceRenderer:
    def __init__(self, library_path: Path | None = None) -> None:
        self.library = CDLL(str(library_path or Path(__file__).with_name("panel_face_renderer.dll")))
        self.renderers = {LEGACY_POSE_SIZE: self.library.panel_face_sync_render}
        rig_render = getattr(self.library, "panel_face_sync_render_rig", None)
        if rig_render is not None:
            self.renderers[POSE_SIZE] = rig_render
        for render in self.renderers.values():
            render.argtypes = [c_char_p, c_void_p]
            render.restype = c_int
        self.pixels = create_string_buffer(SCREEN_SIZE * SCREEN_SIZE * 3)

    def ppm(self, pose: bytes) -> bytes:
        if len(pose) not in (POSE_SIZE, LEGACY_POSE_SIZE):
            raise ValueError("表情帧长度不正确。")
        render = self.renderers.get(len(pose))
        if render is None:
            raise ValueError("请更新电脑控制台的骨骼渲染组件。")
        if render(pose, self.pixels) != 0:
            raise ValueError("表情帧无法绘制。")
        return PPM_HEADER + self.pixels.raw
