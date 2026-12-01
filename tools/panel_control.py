from __future__ import annotations

from queue import Empty, Full, SimpleQueue
import re
from time import monotonic
import tkinter as tk
from tkinter import messagebox, simpledialog, ttk

from serial.tools import list_ports

from panel_face_catalog import FACES, FACE_LABELS, REACTIONS, REACTION_LABELS
from panel_face_sync import FaceRenderer, SCREEN_SIZE
from panel_serial_link import (
    Command,
    PanelSerialLink,
    WIFI_PASSWORD_PROMPT,
    quote_argument,
)


BG = "#0e1521"
SURFACE = "#182333"
INPUT = "#0c1420"
TEXT = "#edf5ff"
MUTED = "#afbed2"
MINT = "#74dfbf"
ERROR = "#ffaba8"
FONT = "Microsoft YaHei UI"

class PanelWindow:
    def __init__(self, root: tk.Tk):
        self.root = root
        root.title("ESP32 屏幕控制台")
        root.geometry("860x620")
        root.minsize(760, 540)
        root.configure(bg=BG)
        root.columnconfigure(0, weight=1)
        root.rowconfigure(1, weight=1)
        root.protocol("WM_DELETE_WINDOW", self.close)

        self.events = SimpleQueue()
        self.link: PanelSerialLink | None = None
        self.ready = False
        self.live_image: tk.PhotoImage | None = None
        self.last_frame: bytes | None = None
        self.last_frame_at = 0.0
        self.renew_sync_at = 0.0
        self.renderer: FaceRenderer | None = None
        self.ports: dict[str, str] = {}
        self.controls: list[ttk.Widget] = []
        self.connection_status = tk.StringVar(value="请选择 ESP32 串口")
        self.port_choice = tk.StringVar()
        self.preview_name = tk.StringVar(value="等待连接")
        self.intensity = tk.IntVar(value=100)

        self._style()
        self._build()
        try:
            self.renderer = FaceRenderer()
        except (OSError, AttributeError) as error:
            self._print(f"同步渲染组件加载失败：{error}")
        self.refresh_ports()
        self._enable_controls(False)
        self.root.after(35, self._poll)

    def _style(self) -> None:
        style = ttk.Style(self.root)
        style.theme_use("clam")
        style.configure(".", background=BG, foreground=TEXT, font=(FONT, 10))
        style.configure("Card.TFrame", background=SURFACE)
        style.configure("Title.TLabel", font=(FONT, 18, "bold"))
        style.configure("CardTitle.TLabel", background=SURFACE, font=(FONT, 12, "bold"))
        style.configure("CardMeta.TLabel", background=SURFACE, foreground=MUTED)
        style.configure("Face.TNotebook", background=SURFACE, borderwidth=0)
        style.configure("Face.TNotebook.Tab", padding=(3, 5), background=INPUT, foreground=MUTED)
        style.map("Face.TNotebook.Tab", background=[("selected", "#273951")],
                  foreground=[("selected", TEXT)])
        style.configure("Meta.TLabel", foreground=MUTED)
        style.configure("Link.TLabel", foreground=MINT)
        style.configure("Error.TLabel", foreground=ERROR)
        style.configure("TButton", background="#273951", foreground=TEXT, padding=(11, 7),
                        bordercolor="#38506e", lightcolor="#273951", darkcolor="#273951")
        style.map("TButton", background=[("pressed", "#162c45"), ("active", "#344e6d")],
                  foreground=[("disabled", "#8a9aaf")])
        style.configure("Face.TButton", padding=(8, 4))
        style.configure("Primary.TButton", background=MINT, foreground=INPUT, font=(FONT, 10, "bold"))
        style.map("Primary.TButton", background=[("disabled", "#28394a"), ("pressed", "#4ec0a0"),
                                                 ("active", "#9af0d6")],
                  foreground=[("disabled", "#8695a8")])
        style.configure("TCombobox", padding=6, fieldbackground=INPUT, foreground=TEXT,
                        bordercolor="#38506e", arrowcolor=TEXT, selectbackground="#273951", selectforeground=TEXT)
        style.map("TCombobox", fieldbackground=[("readonly", INPUT)], foreground=[("readonly", TEXT)])

    def _build(self) -> None:
        top = ttk.Frame(self.root, padding=(22, 14, 22, 12))
        top.grid(row=0, column=0, sticky="ew")
        top.columnconfigure(0, weight=1)
        ttk.Label(top, text="ESP32 屏幕控制台", style="Title.TLabel").grid(row=0, column=0, sticky="w")
        self.port_box = ttk.Combobox(top, textvariable=self.port_choice, width=26, state="readonly")
        self.port_box.grid(row=0, column=1, padx=(12, 7))
        self.refresh_button = ttk.Button(top, text="刷新", command=self.refresh_ports)
        self.refresh_button.grid(row=0, column=2, padx=(0, 7))
        self.connect_button = ttk.Button(top, text="连接", style="Primary.TButton", command=self.toggle_connection)
        self.connect_button.grid(row=0, column=3)

        body = ttk.Frame(self.root, padding=(22, 0, 22, 0))
        body.grid(row=1, column=0, sticky="nsew")
        body.columnconfigure(1, weight=1)
        body.rowconfigure(1, weight=1)

        preview = ttk.Frame(body, style="Card.TFrame", padding=13)
        preview.grid(row=0, column=0, rowspan=2, sticky="new", padx=(0, 15))
        ttk.Label(preview, text="屏幕同步", style="CardTitle.TLabel").pack(anchor="w", pady=(2, 11))
        self.preview_canvas = tk.Canvas(preview, width=SCREEN_SIZE, height=SCREEN_SIZE,
                                        bg=INPUT, highlightthickness=0)
        self.preview_canvas.pack()
        self.preview_item = self.preview_canvas.create_image(SCREEN_SIZE // 2, SCREEN_SIZE // 2)
        self.preview_message = self.preview_canvas.create_text(
            SCREEN_SIZE // 2, SCREEN_SIZE // 2, text="连接后跟随屏幕", fill=MUTED, font=(FONT, 10))
        ttk.Label(preview, textvariable=self.preview_name, style="CardMeta.TLabel").pack(anchor="w", pady=(10, 1))
        strength = ttk.Frame(preview, style="Card.TFrame")
        strength.pack(fill="x", pady=(8, 0))
        ttk.Label(strength, text="表情力度", style="CardMeta.TLabel").pack(side="left")
        ttk.Combobox(strength, textvariable=self.intensity, values=tuple(range(0, 101, 5)),
                     width=4, height=8, state="readonly").pack(side="left", padx=(8, 4))
        ttk.Label(strength, text="%", style="CardMeta.TLabel").pack(side="left")

        actions = ttk.Frame(body, style="Card.TFrame", padding=14)
        actions.grid(row=0, column=1, sticky="new")
        tabs = ttk.Notebook(actions, style="Face.TNotebook")
        tabs.pack(fill="x")
        groups = {}
        for face in FACES:
            groups.setdefault(face.group, []).append((face.label, f"face {face.command}"))
        groups["反应"] = [(reaction.label, f"face react {reaction.command}") for reaction in REACTIONS]
        for group, entries in groups.items():
            buttons = ttk.Frame(tabs, style="Card.TFrame", padding=(0, 4))
            tabs.add(buttons, text=group)
            for column in range(4):
                buttons.columnconfigure(column, weight=1, uniform="buttons")
            for index, (label, command) in enumerate(entries):
                button = ttk.Button(buttons, text=label, width=8, style="Face.TButton",
                                    command=lambda prefix=command: self.send(f"{prefix} {self.intensity.get()}"))
                button.grid(row=index // 4, column=index % 4, sticky="ew", padx=3, pady=2)
                self.controls.append(button)

        ttk.Label(actions, text="摇杆方向 · 随机表情", style="CardTitle.TLabel").pack(anchor="w", pady=(12, 5))
        directions = ttk.Frame(actions, style="Card.TFrame")
        directions.pack(fill="x")
        for index, (direction, label) in enumerate((
            ("up", "↑"),
            ("down", "↓"),
            ("left", "←"),
            ("right", "→"),
        )):
            directions.columnconfigure(index, weight=1, uniform="directions")
            button = ttk.Button(directions, text=label,
                                command=lambda move=direction: self.send(f"joystick {move}"))
            button.grid(row=0, column=index, sticky="ew", padx=3)
            self.controls.append(button)

        settings = ttk.Frame(actions, style="Card.TFrame")
        settings.pack(fill="x", pady=(9, 0))
        for text, callback in (("学习红外键", self.learn_ir_button), ("设置 Wi-Fi", self.configure_wifi),
                               ("查询状态", self.query_status)):
            button = ttk.Button(settings, text=text, command=callback)
            button.pack(side="left", padx=3)
            self.controls.append(button)

        messages = ttk.Frame(body, style="Card.TFrame", padding=12)
        messages.grid(row=1, column=1, sticky="nsew", pady=(12, 0))
        messages.columnconfigure(0, weight=1)
        messages.rowconfigure(1, weight=1)
        ttk.Label(messages, text="设备消息", style="CardTitle.TLabel").grid(row=0, column=0, sticky="w", pady=(0, 7))
        self.log = tk.Text(messages, bg=INPUT, fg=TEXT, wrap="word", height=5, width=32, relief="flat",
                           padx=8, pady=7, font=(FONT, 9), state="disabled")
        self.log.grid(row=1, column=0, sticky="nsew")
        bar = ttk.Scrollbar(messages, orient="vertical", command=self.log.yview)
        bar.grid(row=1, column=1, sticky="ns")
        self.log.configure(yscrollcommand=bar.set)

        self.status_label = ttk.Label(self.root, textvariable=self.connection_status, style="Meta.TLabel")
        self.status_label.grid(row=2, column=0, sticky="ew", padx=22, pady=(8, 10))

    def _show_screen_message(self, title: str, message: str) -> None:
        self.preview_canvas.itemconfigure(self.preview_item, image="")
        self.live_image = None
        self.preview_canvas.itemconfigure(self.preview_message, text=message, state="normal")
        self.preview_name.set(title)

    def _show_screen_frame(self, frame: bytes) -> None:
        self.last_frame_at = monotonic()
        if frame == self.last_frame:
            return
        self.last_frame = frame
        if self.renderer is None:
            self._show_screen_message("画面不可用", "请检查同步渲染组件")
            return
        try:
            expression = frame[1]
            title = FACES[expression].label if expression < len(FACES) else "自定义动作"
            ppm = self.renderer.ppm(frame[2:])
            self.live_image = tk.PhotoImage(data=ppm, format="PPM")
        except (ValueError, tk.TclError) as error:
            self._print(str(error))
            return
        self.preview_canvas.itemconfigure(self.preview_item, image=self.live_image)
        self.preview_canvas.itemconfigure(self.preview_message, state="hidden")
        self.preview_name.set(title)

    def refresh_ports(self) -> None:
        previous = self.ports.get(self.port_choice.get())
        found = sorted(list_ports.comports(), key=lambda port: port.device)
        self.ports = {f"{port.device} · {port.description}": port.device for port in found}
        options = tuple(self.ports)
        self.port_box.configure(values=options)
        preferred = next((label for label, port in self.ports.items() if port == previous), None)
        if preferred is None:
            preferred = next((label for label in options if "CH340" in label.upper()), None)
        self.port_choice.set(preferred or (options[0] if options else ""))
        if not self.link:
            self.connection_status.set("请选择 ESP32 串口" if options else "请用 USB 连接 ESP32，再点击刷新")

    def toggle_connection(self) -> None:
        if self.link is not None:
            self.connection_status.set("正在断开串口…")
            self._enable_controls(False)
            self.link.close()
            return
        port = self.ports.get(self.port_choice.get())
        if not port:
            self.connection_status.set("请选择 ESP32 对应的串口")
            return
        self.connection_status.set(f"正在连接 {port}…")
        self.status_label.configure(style="Meta.TLabel")
        self.port_box.configure(state="disabled")
        self.refresh_button.state(["disabled"])
        self.connect_button.configure(text="断开")
        self.link = PanelSerialLink(port, self.events)
        self.link.start()

    def send(self, text: str, secret_prompt: str | None = None, secret: str = "") -> bool:
        if self.link is None or not self.ready:
            return False
        try:
            self.link.submit(Command(text, secret_prompt, secret))
        except (ValueError, Full) as error:
            self._print(str(error) or "命令队列已满，请稍后再试。")
            return False
        return True

    def configure_wifi(self) -> None:
        name = simpledialog.askstring("设置 Wi-Fi", "输入 2.4 GHz Wi-Fi 名称", parent=self.root)
        if name is None:
            return
        try:
            if not 1 <= len(name.encode("utf-8")) <= 32:
                raise ValueError("Wi-Fi 名称须为 1 到 32 字节。")
            command = "wifi join " + quote_argument(name)
        except ValueError as error:
            messagebox.showerror("Wi-Fi 名称", str(error), parent=self.root)
            return
        password = simpledialog.askstring("设置 Wi-Fi", "输入密码，开放网络可留空", show="*", parent=self.root)
        if password is None:
            return
        if password and not (8 <= len(password) <= 63 or re.fullmatch(r"[0-9a-fA-F]{64}", password)):
            messagebox.showerror("Wi-Fi 密码", "密码须为 8 到 63 个 ASCII 字符，或 64 位十六进制密钥。", parent=self.root)
            return
        if self.send(command, WIFI_PASSWORD_PROMPT, password):
            self._print("正在保存 Wi-Fi 设置，开发板随后会重启。")

    def query_status(self) -> None:
        self.send("wifi status")
        self.send("joystick status")
        self.send("ir status")

    def learn_ir_button(self) -> None:
        if self.send("ir learn"):
            self._print("将遥控器对准底板，15 秒内短按一个键。")

    def _enable_controls(self, enabled: bool) -> None:
        self.ready = enabled
        for widget in self.controls:
            widget.state(["!disabled"] if enabled else ["disabled"])

    def _print(self, line: str) -> None:
        self.log.configure(state="normal")
        self.log.insert("end", line + "\n")
        if int(self.log.index("end-1c").split(".")[0]) > 220:
            self.log.delete("1.0", "21.0")
        self.log.see("end")
        self.log.configure(state="disabled")

    def _poll(self) -> None:
        latest_frame: bytes | None = None
        while True:
            try:
                kind, value = self.events.get_nowait()
            except Empty:
                break
            if kind == "connected":
                self.connection_status.set(f"已连接 {value} · USB 串口")
                self.status_label.configure(style="Link.TLabel")
                self._enable_controls(True)
                self._show_screen_message("同步中", "等待第一帧")
                self.send("mirror on")
                self.last_frame_at = monotonic()
                self.renew_sync_at = self.last_frame_at + 3
                self.query_status()
            elif kind == "frame":
                latest_frame = value
            elif kind == "line":
                selection = re.fullmatch(r"(Face|Reaction) queued: ([a-z_]+)", value)
                if selection:
                    labels = FACE_LABELS if selection[1] == "Face" else REACTION_LABELS
                    self._print(f"设备已接收 · {labels.get(selection[2], selection[2])}")
                else:
                    self._print(value)
            elif kind == "disconnected":
                self.link = None
                self.last_frame = None
                self._show_screen_message("等待连接", "连接后跟随屏幕")
                self._enable_controls(False)
                self.port_box.configure(state="readonly")
                self.refresh_button.state(["!disabled"])
                self.connect_button.configure(text="连接")
                if value:
                    self._print(value)
                    self.connection_status.set("连接中断 · 请查看设备消息或退出占用串口的程序")
                    self.status_label.configure(style="Error.TLabel")
                else:
                    self.connection_status.set("串口已断开")
                    self.status_label.configure(style="Meta.TLabel")
        if self.ready:
            if latest_frame is not None:
                self._show_screen_frame(latest_frame)
            now = monotonic()
            if now >= self.renew_sync_at:
                self.send("mirror on")
                self.renew_sync_at = now + 3
            if now - self.last_frame_at > 2.5 and self.preview_name.get() != "等待画面":
                self.last_frame = None
                self._show_screen_message("等待画面", "等待开发板回传画面")
        self.root.after(35, self._poll)

    def close(self) -> None:
        if self.link is not None:
            self.link.close()
            self.link.thread.join(timeout=0.25)
        self.root.destroy()


if __name__ == "__main__":
    root = tk.Tk()
    PanelWindow(root)
    root.mainloop()
