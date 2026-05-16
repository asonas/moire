"""Verify the spectrum of a generated mono WAV.

Usage:
    python scripts/analyze_spectrum.py path/to/file.wav --expected-hz 440 [--tolerance-hz 2]

Exits 0 if a single dominant peak is within tolerance of the expected
frequency; exits non-zero otherwise.
"""

from __future__ import annotations

import argparse
import sys

import numpy as np
from scipy.io import wavfile


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("path")
    parser.add_argument("--expected-hz", type=float, required=True)
    parser.add_argument("--tolerance-hz", type=float, default=2.0)
    args = parser.parse_args()

    sr, data = wavfile.read(args.path)
    if data.ndim > 1:
        data = data[:, 0]
    samples = data.astype(np.float64) / 32768.0

    # ゼロパディングなしの単純FFT
    spectrum = np.abs(np.fft.rfft(samples))
    freqs = np.fft.rfftfreq(len(samples), d=1.0 / sr)
    peak_idx = int(np.argmax(spectrum))
    peak_hz = freqs[peak_idx]

    diff = abs(peak_hz - args.expected_hz)
    print(f"sample_rate={sr} samples={len(samples)} peak={peak_hz:.2f} Hz")
    print(f"expected={args.expected_hz} Hz, diff={diff:.2f} Hz, tol={args.tolerance_hz} Hz")

    if diff > args.tolerance_hz:
        print("FAIL: peak outside tolerance", file=sys.stderr)
        return 1

    # 2倍高調波が基音より20dB以上小さいことも確認 (補間オシレーターの健全性)
    fundamental_db = 20 * np.log10(spectrum[peak_idx] + 1e-12)
    harmonic_idx = int(round(peak_idx * 2))
    if harmonic_idx < len(spectrum):
        harmonic_db = 20 * np.log10(spectrum[harmonic_idx] + 1e-12)
        thd_margin = fundamental_db - harmonic_db
        print(f"2nd harmonic margin: {thd_margin:.1f} dB")
        if thd_margin < 20.0:
            print("FAIL: 2nd harmonic too loud", file=sys.stderr)
            return 1

    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
