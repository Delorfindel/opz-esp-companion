#!/usr/bin/env bash
# One-time setup on macOS: host build tools, SDL2 (simulator window), pinned ESP-IDF in .toolchain/.
set -euo pipefail
cd "$(dirname "$0")/.."
IDF_VERSION=v5.5.6
command -v brew >/dev/null || { echo "Homebrew is required: https://brew.sh"; exit 1; }
brew list cmake >/dev/null 2>&1 || brew install cmake
brew list ninja >/dev/null 2>&1 || brew install ninja
brew list sdl2  >/dev/null 2>&1 || brew install sdl2
mkdir -p .toolchain
if [ ! -d .toolchain/esp-idf ]; then
  git clone -q --depth 1 --branch "$IDF_VERSION" --recursive --shallow-submodules \
    https://github.com/espressif/esp-idf .toolchain/esp-idf
fi
if [ "$(git -C .toolchain/esp-idf describe --tags --exact-match 2>/dev/null || true)" != "$IDF_VERSION" ]; then
  echo "Expected ESP-IDF $IDF_VERSION in .toolchain/esp-idf" >&2
  exit 1
fi
IDF_TOOLS_PATH="$PWD/.toolchain/tools" .toolchain/esp-idf/install.sh esp32s3,esp32c6
tools/fetch-references.sh || echo "warning: references not fetched (only needed to regenerate fixtures)"
echo "bootstrap done: make build-desktop && make test"
