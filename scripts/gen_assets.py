#!/usr/bin/env python3
"""Generate the demo's assets with only the Python standard library.

  spinner.png     animated PNG (APNG), RGBA, loaded with IMG_LoadAnimation
  tap.wav         short "blip" played on every tap
  music.wav       seamless background loop
  DejaVuSans.ttf  copied from --font (e.g. the fonts-dejavu-core package)
"""

import argparse
import math
import shutil
import struct
import sys
import wave
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUT = ROOT / "android" / "app" / "src" / "main" / "assets"
DEFAULT_FONT = Path("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf")

SAMPLE_RATE = 44100


# --------------------------------------------------------------------------------------
# APNG
# --------------------------------------------------------------------------------------
def png_chunk(kind: bytes, data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)


def hsv_to_rgb(h: float, s: float, v: float) -> tuple[float, float, float]:
    i = int(h * 6.0) % 6
    f = h * 6.0 - math.floor(h * 6.0)
    p, q, t = v * (1 - s), v * (1 - f * s), v * (1 - (1 - f) * s)
    return [(v, t, p), (q, v, p), (p, v, t), (p, q, v), (t, p, v), (v, p, q)][i]


def render_frame(size: int, phase: float) -> bytes:
    """One RGBA frame: a glowing ring with a rotating comet and a pulsing core."""
    c = (size - 1) / 2.0
    ring_r = size * 0.36
    ring_w = size * 0.055
    head = phase * 2.0 * math.pi
    pulse = 0.5 + 0.5 * math.sin(phase * 2.0 * math.pi * 2.0)

    rows = bytearray()
    for y in range(size):
        rows.append(0)  # PNG filter type: None
        dy = y - c
        for x in range(size):
            dx = x - c
            r = math.hypot(dx, dy)
            ang = math.atan2(dy, dx)

            # Base ring.
            ring = math.exp(-((r - ring_r) / ring_w) ** 2)
            # Comet: bright head, fading tail behind it.
            behind = (head - ang) % (2.0 * math.pi)
            comet = math.exp(-behind * 1.4) * math.exp(-((r - ring_r) / (ring_w * 1.6)) ** 2)
            # Pulsing core.
            core = math.exp(-(r / (size * (0.08 + 0.04 * pulse))) ** 2)

            hue = ((ang / (2.0 * math.pi)) + phase) % 1.0
            rr, gg, bb = hsv_to_rgb(hue, 0.75, 1.0)
            intensity = 0.35 * ring + 1.2 * comet
            red = rr * intensity + core * 1.0
            green = gg * intensity + core * 0.85
            blue = bb * intensity + core * 0.55
            alpha = min(1.0, 0.45 * ring + 1.3 * comet + core)

            rows += bytes(
                (
                    min(255, int(red * 255)),
                    min(255, int(green * 255)),
                    min(255, int(blue * 255)),
                    min(255, int(alpha * 255)),
                )
            )
    return bytes(rows)


def write_apng(path: Path, size: int = 160, frames: int = 30, delay_ms: int = 40) -> None:
    out = bytearray(b"\x89PNG\r\n\x1a\n")
    out += png_chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))  # 8-bit RGBA
    out += png_chunk(b"acTL", struct.pack(">II", frames, 0))  # 0 plays = loop forever

    seq = 0
    for i in range(frames):
        fctl = struct.pack(
            ">IIIIIHHBB",
            seq,  # sequence number
            size, size,  # frame width/height
            0, 0,  # x/y offset
            delay_ms, 1000,  # delay numerator/denominator (seconds)
            0,  # dispose_op: NONE
            0,  # blend_op: SOURCE
        )
        out += png_chunk(b"fcTL", fctl)
        seq += 1
        data = zlib.compress(render_frame(size, i / frames), 9)
        if i == 0:
            out += png_chunk(b"IDAT", data)  # first frame doubles as the static image
        else:
            out += png_chunk(b"fdAT", struct.pack(">I", seq) + data)
            seq += 1
    out += png_chunk(b"IEND", b"")
    path.write_bytes(out)


# --------------------------------------------------------------------------------------
# Audio
# --------------------------------------------------------------------------------------
def write_wav(path: Path, samples: list[float]) -> None:
    pcm = bytearray()
    for s in samples:
        pcm += struct.pack("<h", int(max(-1.0, min(1.0, s)) * 32767))
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SAMPLE_RATE)
        w.writeframes(bytes(pcm))


def tap_sound() -> list[float]:
    n = int(SAMPLE_RATE * 0.16)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        freq = 880.0 * (1.0 + 1.5 * t / 0.16)  # upward chirp
        phase += 2.0 * math.pi * freq / SAMPLE_RATE
        env = min(1.0, t / 0.004) * math.exp(-t * 28.0)
        out.append(0.55 * env * (math.sin(phase) + 0.25 * math.sin(2.0 * phase)))
    return out


def music_loop() -> list[float]:
    """4 seconds of soft arpeggios. Notes that run past the end wrap around to the start,
    so the loop is seamless."""
    bpm = 120.0
    step = 60.0 / bpm / 2.0  # eighth notes
    chords = [
        [57, 60, 64, 69],  # A minor
        [53, 57, 60, 65],  # F major
        [48, 52, 55, 60],  # C major
        [55, 59, 62, 67],  # G major
    ]
    total = int(SAMPLE_RATE * step * 16)
    buf = [0.0] * total
    note_len = int(SAMPLE_RATE * step * 1.9)
    for bar, chord in enumerate(chords):
        for k, midi in enumerate(chord):  # one rising arpeggio per bar
            start = int(SAMPLE_RATE * step * (bar * 4 + k))
            freq = 440.0 * 2.0 ** ((midi - 69) / 12.0)
            for j in range(note_len):
                idx = (start + j) % total
                t = j / SAMPLE_RATE
                env = min(1.0, t / 0.01) * math.exp(-t * 3.5) * (1.0 - j / note_len)
                v = math.sin(2 * math.pi * freq * t) + 0.3 * math.sin(2 * math.pi * freq * 2 * t)
                buf[idx] += 0.22 * env * v
        # Bass note for the whole bar.
        bass_freq = 440.0 * 2.0 ** ((chord[0] - 12 - 69) / 12.0)
        bar_start = int(SAMPLE_RATE * step * bar * 4)
        bar_len = int(SAMPLE_RATE * step * 4)
        for j in range(bar_len):
            t = j / SAMPLE_RATE
            env = min(1.0, t / 0.02) * (1.0 - j / bar_len)
            buf[bar_start + j] += 0.18 * env * math.sin(2 * math.pi * bass_freq * t)
    return buf


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT, help="output directory (default: %(default)s)")
    parser.add_argument("--font", type=Path, default=DEFAULT_FONT, help="TTF font to copy (default: %(default)s)")
    args = parser.parse_args()

    args.out.mkdir(parents=True, exist_ok=True)

    write_apng(args.out / "spinner.png")
    write_wav(args.out / "tap.wav", tap_sound())
    write_wav(args.out / "music.wav", music_loop())

    if args.font.is_file():
        shutil.copyfile(args.font, args.out / "DejaVuSans.ttf")
    else:
        print(f"error: font {args.font} not found (install fonts-dejavu-core or pass --font)", file=sys.stderr)
        return 1

    for f in sorted(args.out.iterdir()):
        print(f"{f.relative_to(ROOT) if f.is_relative_to(ROOT) else f}: {f.stat().st_size} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
