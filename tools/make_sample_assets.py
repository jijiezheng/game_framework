#!/usr/bin/env python3
"""生成样例游戏包的占位资源（仅用 Python 标准库）。

产出：
  examples/sample_gamepack/gfx/bg/sample_bg.png  64x36 纯色 PNG
  examples/sample_gamepack/audio/se_click.wav     0.05 s 8-bit 单声道
  examples/sample_gamepack/audio/bgm_sample.wav   0.2 s  8-bit 单声道

字体子集（font/sample.otf）与许可（font/OFL.txt）不由本脚本生成，
见 examples/sample_gamepack/README.md。
"""
import math
import os
import struct
import wave
import zlib

OUT_ROOT = os.path.join(
    os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
    "examples", "sample_gamepack",
)

WIDTH = 64
HEIGHT = 36
BG_COLOR = (0x2B, 0x3A, 0x5A)  # 深蓝灰纯色背景


def _chunk(tag, data):
    """构造 PNG chunk：长度 + 类型 + 数据 + CRC32。"""
    body = tag + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)


def make_png(path):
    """用 zlib + struct 写一个 64x36 的 RGB 纯色 PNG。"""
    ihdr = struct.pack(">IIBBBBB", WIDTH, HEIGHT, 8, 2, 0, 0, 0)
    row = b"\x00" + bytes(BG_COLOR) * WIDTH  # filter=0 (None) + 每像素 RGB
    raw = row * HEIGHT
    png = (
        b"\x89PNG\r\n\x1a\n"
        + _chunk(b"IHDR", ihdr)
        + _chunk(b"IDAT", zlib.compress(raw, 9))
        + _chunk(b"IEND", b"")
    )
    _write(path, png)


def make_wav(path, duration, freq, amplitude):
    """写一个 8-bit 单声道正弦占位音。"""
    framerate = 8000
    count = int(framerate * duration)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    frames = bytearray()
    for i in range(count):
        value = int(128 + amplitude * math.sin(2 * math.pi * freq * i / framerate))
        frames.append(max(0, min(255, value)))
    with wave.open(path, "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(1)
        wav.setframerate(framerate)
        wav.writeframes(bytes(frames))


def _write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as out:
        out.write(data)


def main():
    bg = os.path.join(OUT_ROOT, "gfx", "bg", "sample_bg.png")
    se = os.path.join(OUT_ROOT, "audio", "se_click.wav")
    bgm = os.path.join(OUT_ROOT, "audio", "bgm_sample.wav")
    make_png(bg)
    make_wav(se, 0.05, 880.0, 48)
    make_wav(bgm, 0.2, 220.0, 24)
    for path in (bg, se, bgm):
        print("generated %s (%d bytes)" % (path, os.path.getsize(path)))


if __name__ == "__main__":
    main()
