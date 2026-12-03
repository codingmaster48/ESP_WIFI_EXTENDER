"""Compress local web assets for ESP-IDF embedding. No Node/CSS toolchain required."""
import argparse
import gzip
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument('--output', required=True)
args = parser.parse_args()
source = Path(__file__).resolve().parents[1] / 'main/web/assets'
output = Path(args.output)
output.mkdir(parents=True, exist_ok=True)
seen = set()
for path in sorted(source.rglob('*')):
    if path.suffix not in {'.html', '.css', '.js'}:
        continue
    if path.name in seen:
        raise SystemExit(f'Embedded asset basenames must be unique: {path.name}')
    seen.add(path.name)
    packed = gzip.compress(path.read_bytes(), compresslevel=9, mtime=0)
    target = output / (path.name + '.gz')
    if not target.exists() or target.read_bytes() != packed:
        target.write_bytes(packed)
