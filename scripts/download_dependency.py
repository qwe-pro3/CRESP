#!/usr/bin/env python3
"""Download a fixed dependency in HTTP ranges and verify the complete SHA256."""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
from pathlib import Path
import subprocess
import time


def digest(path):
    value = hashlib.sha256()
    with path.open('rb') as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b''):
            value.update(chunk)
    return value.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--url', required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--sha256', required=True)
    parser.add_argument('--size', type=int, required=True)
    parser.add_argument('--jobs', type=int, default=16)
    args = parser.parse_args()
    if args.output.is_file() and digest(args.output) == args.sha256:
        print(f'Already verified {args.output}', flush=True)
        return
    parts_dir = args.output.with_name(args.output.name + '.parts')
    parts_dir.mkdir(parents=True, exist_ok=True)
    chunk_size = 512 * 1024
    ranges = [(start, min(start + chunk_size, args.size) - 1)
              for start in range(0, args.size, chunk_size)]

    def download(bounds):
        start, end = bounds
        path = parts_dir / str(start)
        if path.is_file() and path.stat().st_size == end - start + 1:
            return
        temporary = path.with_suffix('.tmp')
        for attempt in range(4):
            process = subprocess.run([
                'curl', '--fail', '--silent', '--show-error', '--location',
                '--connect-timeout', '20', '--max-time', '90',
                '--max-filesize', str(end - start + 1),
                '--range', f'{start}-{end}', '--output', str(temporary), args.url,
            ], check=False)
            if (process.returncode == 0 and temporary.is_file()
                    and temporary.stat().st_size == end - start + 1):
                temporary.replace(path)
                return
            time.sleep(attempt + 1)
        raise RuntimeError(f'Could not download range {start}-{end}')

    with ThreadPoolExecutor(max_workers=args.jobs) as executor:
        pending = [executor.submit(download, bounds) for bounds in ranges]
        for count, future in enumerate(as_completed(pending), 1):
            future.result()
            if count % 20 == 0 or count == len(ranges):
                print(f'Downloaded {count}/{len(ranges)} chunks', flush=True)
    temporary = args.output.with_name(args.output.name + '.verified-tmp')
    with temporary.open('wb') as target:
        for start, _ in ranges:
            target.write((parts_dir / str(start)).read_bytes())
    actual = digest(temporary)
    if actual != args.sha256:
        raise RuntimeError(f'SHA256 mismatch: expected {args.sha256}, got {actual}')
    temporary.replace(args.output)
    for path in parts_dir.iterdir():
        path.unlink()
    parts_dir.rmdir()
    print(f'Verified {args.output.name}: {actual}', flush=True)


if __name__ == '__main__':
    main()
