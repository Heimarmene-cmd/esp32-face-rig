from __future__ import annotations

from dataclasses import dataclass, field
import codecs
from queue import Empty, Queue, SimpleQueue
import re
from threading import Event, Thread
from time import monotonic

import serial


CONSOLE_PROMPT = re.compile(r"(?:^|[\r\n])panel> *")
TERMINAL_SEQUENCE = re.compile(rb"\x1b\[[0-?]*[ -/]*[@-~]")
INCOMPLETE_SEQUENCE = re.compile(rb"\x1b(?:\[[0-?]*[ -/]*)?$")
SCREEN_FRAME = re.compile(r"@FACE(?:1 (01[0-9a-fA-F]{70})|2 (02[0-9a-fA-F]{80}))$")

WIFI_PASSWORD_PROMPT = "Wi-Fi password (hidden, Enter for open Wi-Fi, Ctrl+C to cancel): "


def _validate_line(value: str) -> None:
    if any(ord(character) < 32 or ord(character) == 127 for character in value):
        raise ValueError("请在一行里输入文字。")


def quote_argument(value: str) -> str:
    _validate_line(value)
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


@dataclass(frozen=True)
class Command:
    text: str
    secret_prompt: str | None = None
    secret: str = field(default="", repr=False)


class PanelSerialLink:
    def __init__(self, port: str, events: SimpleQueue):
        self.port = port
        self.events = events
        self.commands: Queue[Command] = Queue(maxsize=12)
        self.stopping = Event()
        self.thread = Thread(target=self._run, name="esp32-serial", daemon=True)
        self.decoder = codecs.getincrementaldecoder("utf-8")(errors="replace")
        self.sequence_tail = b""
        self.line_tail = ""
        self.waiting_for_secret = False

    def start(self) -> None:
        self.thread.start()

    def close(self) -> None:
        self.stopping.set()

    def submit(self, command: Command) -> None:
        _validate_line(command.text)
        if len(command.text.encode("utf-8")) >= 448:
            raise ValueError("这条命令超过了串口控制台的长度限制。")
        if any(not 32 <= ord(character) <= 126 for character in command.secret):
            raise ValueError("设备的 Wi-Fi 密码输入仅支持 ASCII 字符。")
        self.commands.put_nowait(command)

    def _run(self) -> None:
        uart = serial.Serial(baudrate=115200, timeout=0.08, write_timeout=0.8)
        uart.port = self.port
        uart.dtr = False
        uart.rts = False
        failure = ""
        try:
            uart.open()
            uart.reset_input_buffer()
            # Clear a partial console line before requesting a fresh prompt.
            uart.write(b"\x03\r")
            self._read_until(uart, CONSOLE_PROMPT.search, 7, "等待面板串口提示符")
            self._read(uart)
            self.events.put(("connected", self.port))
            while not self.stopping.is_set():
                try:
                    command = self.commands.get_nowait()
                except Empty:
                    self._read(uart)
                    continue
                self._execute(uart, command)
        except OSError as error:
            if not self.stopping.is_set():
                failure = str(error)
        finally:
            if uart.is_open:
                if self.waiting_for_secret:
                    try:
                        uart.write(b"\x03")
                    except OSError:
                        pass
                uart.close()
            self.events.put(("disconnected", failure))

    def _execute(self, uart: serial.Serial, command: Command) -> None:
        self.waiting_for_secret = command.secret_prompt is not None
        uart.write(command.text.encode("utf-8") + b"\r")
        if command.secret_prompt is not None:
            prompt = re.compile(r"(?:^|[\r\n])" + re.escape(command.secret_prompt))
            response = self._read_until(
                uart,
                lambda text: prompt.search(text) or CONSOLE_PROMPT.search(text),
                7,
                "等待设备的隐藏输入提示",
            )
            if self.stopping.is_set():
                return
            if not prompt.search(response):
                self.waiting_for_secret = False
                self.events.put(("line", "设备没有进入隐藏输入，请查看设备消息。"))
                return
            uart.write(command.secret.encode("ascii") + b"\r")
            self.waiting_for_secret = False
        self._read_until(uart, CONSOLE_PROMPT.search, 14, "等待命令完成")

    def _read_until(self, uart: serial.Serial, matches, seconds: float, activity: str) -> str:
        seen = ""
        deadline = monotonic() + seconds
        while not self.stopping.is_set() and monotonic() < deadline:
            seen = (seen + self._read(uart))[-4096:]
            if matches(seen):
                return seen
        if self.stopping.is_set():
            return ""
        raise TimeoutError(f"{activity}超时。请检查开发板和串口。")

    def _read(self, uart: serial.Serial) -> str:
        chunk = uart.read(min(uart.in_waiting or 1, 4096))
        if not chunk:
            return ""
        raw = self.sequence_tail + chunk
        incomplete = INCOMPLETE_SEQUENCE.search(raw)
        self.sequence_tail = incomplete.group() if incomplete else b""
        if incomplete:
            raw = raw[:incomplete.start()]

        for sequence in TERMINAL_SEQUENCE.findall(raw):
            # The ESP-IDF line editor may have enabled cursor queries in a previous monitor.
            if sequence == b"\x1b[6n":
                uart.write(b"\x1b[1;80R")
        text = self.decoder.decode(TERMINAL_SEQUENCE.sub(b"", raw))
        lines = (self.line_tail + text).split("\n")
        self.line_tail = lines.pop()[-4096:]
        for raw_line in lines:
            line = raw_line.rstrip("\r").rsplit("\r", 1)[-1].strip()
            screen_packet = SCREEN_FRAME.search(line)
            if screen_packet:
                self.events.put(("frame", bytes.fromhex(screen_packet[1] or screen_packet[2])))
            elif line and line not in ("mirror on", "mirror off") and not line.startswith("panel>"):
                self.events.put(("line", line))
        return text
