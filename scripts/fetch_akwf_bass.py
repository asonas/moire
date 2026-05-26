"""Fetch AKWF (Adventure Kid Waveforms) bass single-cycle waveforms.

AKWF is licensed CC0 (public domain). Source repository:
https://github.com/KristofferKarlAxelEkstrand/AKWF-FREE

The downloaded WAVs go into .cache/akwf/{ebass,dbass}/ which is gitignored.
Run via:

    python scripts/fetch_akwf_bass.py .cache/akwf/
"""

from __future__ import annotations

import argparse
import sys
import urllib.request
from pathlib import Path

BASE_URL = (
    "https://raw.githubusercontent.com/"
    "KristofferKarlAxelEkstrand/AKWF-FREE/master/AKWF"
)

# AKWF folder -> (number of files, filename pattern)
FOLDERS = {
    "ebass": (70, "AKWF_ebass_{i:04d}.wav"),
    "dbass": (69, "AKWF_dbass_{i:04d}.wav"),
}


def fetch_one(url: str, dest: Path) -> bool:
    if dest.exists() and dest.stat().st_size > 0:
        return False
    req = urllib.request.Request(url, headers={"User-Agent": "claude-code/1.0"})
    with urllib.request.urlopen(req, timeout=30) as resp:
        body = resp.read()
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(body)
    return True


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("cache_dir")
    args = parser.parse_args()
    cache = Path(args.cache_dir)

    total_fetched = 0
    for folder, (count, pattern) in FOLDERS.items():
        sub = cache / folder
        sub.mkdir(parents=True, exist_ok=True)
        for i in range(1, count + 1):
            name = pattern.format(i=i)
            url = f"{BASE_URL}/AKWF_{folder}/{name}"
            dest = sub / name
            if fetch_one(url, dest):
                total_fetched += 1
        print(f"{folder}: {count} files ready ({sub})")

    print(f"newly downloaded: {total_fetched}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
