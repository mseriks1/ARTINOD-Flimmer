#!/bin/bash
# Flimmer: build, package, verify and install AU + VST3 (for your user only).
# Double-click this file on a Mac. Nothing is installed until you type INSTALL.
set -Eeuo pipefail
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
HERE="$(cd "$(dirname "$0")" && pwd -P)"
VERSION="$(python3 -c "import re,sys;print(re.search(r\"VERSION = '([0-9.]+)'\",open(sys.argv[1]).read()).group(1))" "$HERE/tools/flimmer_id.py")"
BASE="$HOME/Documents/Flimmer"
DEST="$BASE/Project/Flimmer-$VERSION"
BUILD="$BASE/Builds/.build-Flimmer-$VERSION"
OUT="$BASE/Builds/Flimmer-$VERSION-BUILT.zip"
LOG="$BASE/Builds/Flimmer-$VERSION.log"
mkdir -p "$BASE/Builds"
exec > >(tee "$LOG") 2>&1
STAGE="preflight"
finish(){ local status=$?; trap - EXIT; echo "Log: $LOG"; if ((status)); then echo "STOPPED: code $status in step: $STAGE. See the first relevant error in the log."; fi; if [[ -t 0 ]]; then read -r -p 'Press Enter to close Terminal ... ' _ || true; fi; exit "$status"; }
trap finish EXIT

[[ "$(uname -s)" == Darwin ]] || { echo 'Requires macOS'; exit 1; }
for t in python3 cmake ninja clang++ ditto codesign auval; do
  command -v "$t" >/dev/null || { echo "Missing tool: $t  (cmake/ninja: brew install cmake ninja;  clang++/codesign: xcode-select --install)"; exit 1; }
done
python3 "$HERE/tools/verify-source-version.py" "$HERE"
JUCE="$(python3 "$HERE/tools/find-local-juce.py" "$BASE")"
echo "Local JUCE: $JUCE"

STAGE="Prepare source"; echo "=== $STAGE ==="
[[ ! -L "$BUILD" && ! -L "$DEST" ]] || { echo 'Build/source path is symlink'; exit 1; }
mkdir -p "$DEST"
if [[ "$HERE" != "$DEST" ]]; then
  for part in CMakeLists.txt Source Tests Core tools README.md; do
    [[ -e "$HERE/$part" ]] && ditto "$HERE/$part" "$DEST/$part"
  done
fi
find "$DEST" -type f -exec touch {} +
rm -rf "$BUILD"

STAGE="CMake configure"; echo "=== $STAGE ==="
cmake -S "$DEST" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DJUCE_PATH="$JUCE" -DFLIMMER_COPY_AFTER_BUILD=OFF \
  -DCMAKE_OSX_ARCHITECTURES="$(uname -m)" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0

STAGE="AU/VST3 build"; echo "=== $STAGE ==="
cmake --build "$BUILD" --target Flimmer_AU Flimmer_VST3 --parallel 4

STAGE="Packaging"; echo "=== $STAGE ==="
python3 "$DEST/tools/package-built-bundles.py" "$BUILD" "$OUT"
python3 "$DEST/tools/verify-built-package.py" "$OUT"

STAGE="Installation and AU validation"; echo "=== $STAGE ==="
python3 "$DEST/tools/install-and-auval.py" "$OUT"
