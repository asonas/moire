"""Generate morphing wavetable .wav files for Moire.

Output format:
- RIFF / WAVE
- fmt code 3 (IEEE float32), mono, 48000Hz, 32-bit
- clm chunk advertising frame size (Serum/Vital compatible)
- data chunk with frame_count * frame_size float32 samples

Usage:
    python scripts/generate_wavetables.py wavetables/
"""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

import numpy as np

FRAME_SIZE = 2048
FRAME_COUNT = 8
SAMPLE_RATE = 48000


def write_chunk(fp, name: bytes, body: bytes) -> None:
    assert len(name) == 4
    fp.write(name)
    fp.write(struct.pack("<I", len(body)))
    fp.write(body)
    if len(body) % 2 == 1:
        fp.write(b"\x00")


def write_wavetable(path: Path, frames: np.ndarray) -> None:
    """frames shape: (FRAME_COUNT, FRAME_SIZE), float32 in [-1, 1]."""
    assert frames.shape == (FRAME_COUNT, FRAME_SIZE)
    samples = frames.astype(np.float32).flatten()
    data_bytes = samples.tobytes()

    fmt = b"".join([
        struct.pack("<H", 3),               # IEEE float
        struct.pack("<H", 1),               # mono
        struct.pack("<I", SAMPLE_RATE),
        struct.pack("<I", SAMPLE_RATE * 4),
        struct.pack("<H", 4),               # block align
        struct.pack("<H", 32),              # bits
    ])

    clm = f"<!>{FRAME_SIZE} 10000000 wavetable".encode("ascii")

    chunks = bytearray()
    chunks += b"WAVE"
    for name, body in [(b"fmt ", fmt), (b"clm ", clm), (b"data", data_bytes)]:
        chunks += name
        chunks += struct.pack("<I", len(body))
        chunks += body
        if len(body) % 2 == 1:
            chunks += b"\x00"

    with open(path, "wb") as fp:
        fp.write(b"RIFF")
        fp.write(struct.pack("<I", len(chunks)))
        fp.write(chunks)


def sine_to_saw_frames() -> np.ndarray:
    """Morph from a pure sine to a bandlimited-ish sawtooth."""
    out = np.zeros((FRAME_COUNT, FRAME_SIZE), dtype=np.float32)
    t = np.linspace(0.0, 1.0, FRAME_SIZE, endpoint=False)
    sine = np.sin(2.0 * np.pi * t)
    saw = 2.0 * t - 1.0
    for i in range(FRAME_COUNT):
        k = i / (FRAME_COUNT - 1)
        wave = (1.0 - k) * sine + k * saw
        peak = max(np.max(np.abs(wave)), 1e-9)
        out[i] = (wave / peak).astype(np.float32)
    return out


def saw_to_square_frames() -> np.ndarray:
    """Morph from sawtooth to square via additive synthesis."""
    out = np.zeros((FRAME_COUNT, FRAME_SIZE), dtype=np.float32)
    t = np.linspace(0.0, 1.0, FRAME_SIZE, endpoint=False)
    phase = 2.0 * np.pi * t
    for i in range(FRAME_COUNT):
        k = i / (FRAME_COUNT - 1)
        wave = np.zeros_like(t)
        for n in range(1, 32):
            saw_term = -np.sin(n * phase) / n
            sq_term = (np.sin(n * phase) / n) if (n % 2 == 1) else 0.0
            wave += (1.0 - k) * saw_term + k * sq_term
        peak = max(np.max(np.abs(wave)), 1e-9)
        out[i] = (wave / peak).astype(np.float32)
    return out


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("out_dir")
    args = parser.parse_args()
    out = Path(args.out_dir)
    out.mkdir(parents=True, exist_ok=True)

    write_wavetable(out / "sine_to_saw.wav", sine_to_saw_frames())
    write_wavetable(out / "saw_to_square.wav", saw_to_square_frames())
    print(f"wrote {out / 'sine_to_saw.wav'}")
    print(f"wrote {out / 'saw_to_square.wav'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
