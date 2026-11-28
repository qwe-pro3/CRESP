#!/usr/bin/env python3
"""Capture the source and tool identities associated with a solver build."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import subprocess


def sha256(path):
    value = hashlib.sha256()
    with path.open('rb') as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b''):
            value.update(chunk)
    return value.hexdigest()


def source_hash(source):
    files = [source / 'CMakeLists.txt']
    files += [path for folder in ('src', 'inc')
              for path in (source / folder).rglob('*') if path.is_file()]
    value = hashlib.sha256()
    for path in sorted(files, key=lambda path: path.relative_to(source).as_posix()):
        value.update(path.relative_to(source).as_posix().encode('utf-8'))
        value.update(b'\0')
        value.update(sha256(path).encode('ascii'))
        value.update(b'\n')
    return value.hexdigest(), len(files)


def command(arguments):
    return subprocess.check_output(arguments, text=True).strip()


def now():
    return datetime.now(timezone.utc).isoformat()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('phase', choices=('start', 'finish'))
    parser.add_argument('--source', required=True, type=Path)
    parser.add_argument('--build', required=True, type=Path)
    parser.add_argument('--lock', required=True, type=Path)
    parser.add_argument('--cmake', required=True)
    args = parser.parse_args()
    source, build = args.source.resolve(), args.build.resolve()
    build.mkdir(parents=True, exist_ok=True)
    pending = build / 'build-info.pending.json'
    output = build / 'build-info.json'
    tree_hash, file_count = source_hash(source)
    commit = command(['git', '-C', str(source), 'rev-parse', 'HEAD'])
    dirty = bool(command(['git', '-C', str(source), 'status', '--porcelain']))
    if args.phase == 'start':
        output.unlink(missing_ok=True)
        info = {
            'schema_version': 1,
            'started_at': now(),
            'source_directory': str(source),
            'git_commit': commit,
            'git_dirty': dirty,
            'source_tree_sha256': tree_hash,
            'source_file_count': file_count,
            'source_hash_method': 'sha256(sorted(relative_path + NUL + sha256(file) + LF)); src, inc, CMakeLists.txt',
            'dependencies_lock_sha256': sha256(args.lock),
        }
        pending.write_text(json.dumps(info, indent=2) + '\n')
        return
    info = json.loads(pending.read_text())
    if tree_hash != info['source_tree_sha256']:
        raise SystemExit('Source content changed while building; rebuild before running experiments.')
    if sha256(args.lock) != info['dependencies_lock_sha256']:
        raise SystemExit('Dependency lock changed while building; rebuild before running experiments.')
    cache = build / 'CMakeCache.txt'
    compiler = None
    build_type = None
    for line in cache.read_text().splitlines():
        if line.startswith('CMAKE_CXX_COMPILER:'):
            compiler = line.split('=', 1)[1]
        elif line.startswith('CMAKE_BUILD_TYPE:'):
            build_type = line.split('=', 1)[1]
    if not compiler:
        raise SystemExit('Cannot identify the C++ compiler in CMakeCache.txt')
    binary = build / 'tackle'
    info.update({
        'finished_at': now(),
        'git_commit_at_finish': commit,
        'git_dirty_at_finish': dirty,
        'compiler': compiler,
        'compiler_version': command([compiler, '--version']),
        'cmake_version': command([args.cmake, '--version']),
        'build_type': build_type,
        'cmake_cache_sha256': sha256(cache),
        'binary_path': str(binary),
        'binary_sha256': sha256(binary),
        'platform': command(['uname', '-srm']),
    })
    output.write_text(json.dumps(info, indent=2) + '\n')
    pending.unlink()
    print(f'Build provenance: {output}')


if __name__ == '__main__':
    main()
