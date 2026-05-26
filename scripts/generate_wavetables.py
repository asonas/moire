"""Generate morphing wavetable .wav files for Moire.

Output format:
- RIFF / WAVE
- fmt code 3 (IEEE float32), mono, 48000Hz, 32-bit
- clm chunk advertising frame size (Serum/Vital compatible)
- data chunk with frame_count * frame_size float32 samples

Usage:
    python scripts/generate_wavetables.py wavetables/

The bass presets (thick_bass / sub_bass / growl_bass) are built from AKWF
(Adventure Kid Waveforms, CC0). Run scripts/fetch_akwf_bass.py first to
populate .cache/akwf/ — the bass presets are skipped if the cache is missing.
"""

from __future__ import annotations

import argparse
import struct
import sys
import wave as wavlib
from pathlib import Path

import numpy as np

FRAME_SIZE = 2048
FRAME_COUNT = 8
SAMPLE_RATE = 48000
AKWF_CACHE = Path(".cache/akwf")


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


def load_akwf(path: Path) -> np.ndarray:
    """Load an AKWF single-cycle waveform as FRAME_SIZE float32 in [-1, 1]."""
    with wavlib.open(str(path), "rb") as wf:
        assert wf.getnchannels() == 1, f"{path} is not mono"
        assert wf.getsampwidth() == 2, f"{path} is not 16-bit"
        n = wf.getnframes()
        raw = wf.readframes(n)
    src = np.frombuffer(raw, dtype="<i2").astype(np.float32) / 32768.0

    # Resample to FRAME_SIZE with wrap-around linear interpolation
    # (single-cycle waveforms must be looped, not zero-padded).
    idx = np.arange(FRAME_SIZE, dtype=np.float64) * (n / FRAME_SIZE)
    i0 = np.floor(idx).astype(np.int64) % n
    i1 = (i0 + 1) % n
    frac = (idx - np.floor(idx)).astype(np.float32)
    out = src[i0] * (1.0 - frac) + src[i1] * frac

    # Remove DC offset and normalize peak.
    out -= out.mean()
    peak = max(float(np.max(np.abs(out))), 1e-9)
    return (out / peak).astype(np.float32)


def spectral_centroid(wave: np.ndarray) -> float:
    """Spectral centroid (bin index) of a single-cycle wave; higher = brighter."""
    spec = np.abs(np.fft.rfft(wave))
    spec[0] = 0.0  # ignore DC
    total = spec.sum()
    if total < 1e-9:
        return 0.0
    bins = np.arange(spec.shape[0], dtype=np.float64)
    return float((bins * spec).sum() / total)


def _ordered_akwf(folder: str) -> list[Path]:
    """All AKWF files in folder, sorted dark -> bright by spectral centroid."""
    files = sorted((AKWF_CACHE / folder).glob("*.wav"))
    if not files:
        return []
    scored = [(spectral_centroid(load_akwf(p)), p) for p in files]
    scored.sort(key=lambda x: x[0])
    return [p for _, p in scored]


def _pick_evenly(items: list[Path], n: int) -> list[Path]:
    if len(items) <= n:
        return items + [items[-1]] * (n - len(items)) if items else []
    idx = np.linspace(0, len(items) - 1, n).round().astype(int)
    return [items[i] for i in idx]


def _frames_from(picks: list[Path]) -> np.ndarray:
    assert len(picks) == FRAME_COUNT
    out = np.zeros((FRAME_COUNT, FRAME_SIZE), dtype=np.float32)
    for i, p in enumerate(picks):
        out[i] = load_akwf(p)
    return out


def thick_bass_frames() -> np.ndarray:
    """Morph through 8 AKWF electric-bass samples, dark -> bright.

    Trims the darkest and brightest 10% so the morph stays musical
    instead of jumping between near-sine and harsh harmonics.
    """
    ordered = _ordered_akwf("ebass")
    trim = max(1, len(ordered) // 10)
    body = ordered[trim:-trim] if len(ordered) > 2 * trim else ordered
    return _frames_from(_pick_evenly(body, FRAME_COUNT))


def sub_bass_frames() -> np.ndarray:
    """Morph through the darkest AKWF electric-bass samples for a sub-heavy tone."""
    ordered = _ordered_akwf("ebass")
    band = ordered[: max(FRAME_COUNT, len(ordered) // 5)]
    return _frames_from(_pick_evenly(band, FRAME_COUNT))


def growl_bass_frames() -> np.ndarray:
    """Morph through AKWF distorted-bass samples, dark -> bright."""
    ordered = _ordered_akwf("dbass")
    return _frames_from(_pick_evenly(ordered, FRAME_COUNT))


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

    if AKWF_CACHE.exists() and any(AKWF_CACHE.glob("*/*.wav")):
        bass_presets = [
            ("thick_bass.wav", thick_bass_frames()),
            ("sub_bass.wav", sub_bass_frames()),
            ("growl_bass.wav", growl_bass_frames()),
        ]
        for name, frames in bass_presets:
            write_wavetable(out / name, frames)
            print(f"wrote {out / name}")
    else:
        print(
            "skipped bass presets: .cache/akwf/ is empty. "
            "run `python scripts/fetch_akwf_bass.py .cache/akwf/` first.",
            file=sys.stderr,
        )

    return 0


if __name__ == "__main__":
    sys.exit(main())
