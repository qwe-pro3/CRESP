#!/usr/bin/env bash
set -euo pipefail

# All downloaded dependencies stay under this workspace; no global installs.
TACKLE_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source "$TACKLE_ROOT/scripts/dependencies.lock.env"
TACKLE_DEPS="$TACKLE_ROOT/.deps"
TACKLE_JOBS="${TACKLE_JOBS:-4}"
if [[ -n "${TACKLE_PYTHON:-}" ]]; then
    TACKLE_PYTHON_BIN="$TACKLE_PYTHON"
elif command -v python3 >/dev/null 2>&1; then
    TACKLE_PYTHON_BIN="$(command -v python3)"
else
    echo 'Set TACKLE_PYTHON to a Python 3 executable with venv support.' >&2
    exit 1
fi
mkdir -p "$TACKLE_DEPS/downloads"
if [[ ! -x "$TACKLE_DEPS/tools/bin/python" ]]; then
    "$TACKLE_PYTHON_BIN" -m venv "$TACKLE_DEPS/tools"
fi
if [[ "$(uname -s)" == Darwin ]]; then
    "$TACKLE_DEPS/tools/bin/python" "$TACKLE_ROOT/scripts/download_dependency.py" \
        --url "${TACKLE_CMAKE_DOWNLOAD_URL:-$TACKLE_CMAKE_MACOS_URL}" \
        --output "$TACKLE_DEPS/downloads/$TACKLE_CMAKE_MACOS_WHEEL" \
        --sha256 "$TACKLE_CMAKE_MACOS_SHA256" --size "$TACKLE_CMAKE_MACOS_SIZE" \
        --jobs "${TACKLE_DOWNLOAD_JOBS:-16}"
    "$TACKLE_DEPS/tools/bin/python" -m pip install --disable-pip-version-check --no-index --no-deps \
        "$TACKLE_DEPS/downloads/$TACKLE_CMAKE_MACOS_WHEEL"
else
    "$TACKLE_DEPS/tools/bin/python" -m pip install --disable-pip-version-check \
        --timeout 60 --retries 5 --no-deps "cmake==$TACKLE_CMAKE_VERSION"
fi

TACKLE_ARCHIVE="$TACKLE_DEPS/downloads/$TACKLE_BOOST_ARCHIVE"
"$TACKLE_DEPS/tools/bin/python" "$TACKLE_ROOT/scripts/download_dependency.py" \
    --url "${TACKLE_BOOST_DOWNLOAD_URL:-$TACKLE_BOOST_URL}" --output "$TACKLE_ARCHIVE" \
    --sha256 "$TACKLE_BOOST_SHA256" --size "$TACKLE_BOOST_SIZE" \
    --jobs "${TACKLE_DOWNLOAD_JOBS:-16}"
"$TACKLE_DEPS/tools/bin/python" - "$TACKLE_ARCHIVE" "$TACKLE_BOOST_SHA256" <<'PY'
import hashlib
import pathlib
import sys
archive = pathlib.Path(sys.argv[1])
digest = hashlib.sha256()
with archive.open('rb') as source:
    for chunk in iter(lambda: source.read(1024 * 1024), b''):
        digest.update(chunk)
actual = digest.hexdigest()
if actual != sys.argv[2]:
    raise SystemExit(f'SHA256 mismatch for {archive}: {actual}')
print(f'Verified {archive.name}: {actual}')
PY

TACKLE_BOOST_ROOT="$TACKLE_DEPS/$TACKLE_BOOST_DIRECTORY"
if [[ ! -d "$TACKLE_BOOST_ROOT" ]]; then
    tar -xjf "$TACKLE_ARCHIVE" -C "$TACKLE_DEPS"
fi
if [[ ! -x "$TACKLE_BOOST_ROOT/b2" ]]; then
    (cd "$TACKLE_BOOST_ROOT" && ./bootstrap.sh --with-libraries=program_options,filesystem,system)
fi
(cd "$TACKLE_BOOST_ROOT" && ./b2 -j"$TACKLE_JOBS" variant=release link=static threading=multi cxxstd=14 --with-program_options --with-filesystem --with-system stage)
echo "Dependencies ready in $TACKLE_DEPS"
