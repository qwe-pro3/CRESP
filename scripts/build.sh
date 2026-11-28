#!/usr/bin/env bash
set -euo pipefail
TACKLE_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source "$TACKLE_ROOT/scripts/dependencies.lock.env"
TACKLE_BUILD_DIR="${TACKLE_BUILD_DIR:-$TACKLE_ROOT/build}"
TACKLE_SOURCE_DIR="${TACKLE_SOURCE_DIR:-$TACKLE_ROOT/counterfactual-mapf-lns}"
TACKLE_CMAKE="$TACKLE_ROOT/.deps/tools/bin/cmake"
TACKLE_BOOST_ROOT="$TACKLE_ROOT/.deps/$TACKLE_BOOST_DIRECTORY"
if [[ ! -x "$TACKLE_CMAKE" || ! -d "$TACKLE_BOOST_ROOT/stage/lib" ]]; then
    echo "Run $TACKLE_ROOT/scripts/bootstrap.sh first." >&2
    exit 1
fi
"$TACKLE_ROOT/.deps/tools/bin/python" "$TACKLE_ROOT/scripts/write_build_info.py" start \
    --source "$TACKLE_SOURCE_DIR" --build "$TACKLE_BUILD_DIR" \
    --lock "$TACKLE_ROOT/scripts/dependencies.lock.env" --cmake "$TACKLE_CMAKE"
"$TACKLE_CMAKE" -S "$TACKLE_SOURCE_DIR" -B "$TACKLE_BUILD_DIR" \
    -DCMAKE_BUILD_TYPE="${TACKLE_BUILD_TYPE:-Release}" \
    -DBOOST_ROOT="$TACKLE_BOOST_ROOT" -DBoost_NO_SYSTEM_PATHS=ON \
    -DBoost_USE_STATIC_LIBS=ON "$@"
"$TACKLE_CMAKE" --build "$TACKLE_BUILD_DIR" --parallel "${TACKLE_JOBS:-4}"
"$TACKLE_ROOT/.deps/tools/bin/python" "$TACKLE_ROOT/scripts/write_build_info.py" finish \
    --source "$TACKLE_SOURCE_DIR" --build "$TACKLE_BUILD_DIR" \
    --lock "$TACKLE_ROOT/scripts/dependencies.lock.env" --cmake "$TACKLE_CMAKE"
echo "Executable: $TACKLE_BUILD_DIR/tackle"
