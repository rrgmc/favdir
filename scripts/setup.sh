#!/bin/sh
# Downloads the prebuilt Qt that favdir builds against. It goes into the folder named by the
# QT_ROOT environment variable, for a Qt folder that several projects share, or else into .qt/
# at the repository root. Requires uv (https://docs.astral.sh/uv/).

set -eu

QT_VERSION=6.10.3
QT_ARCH=clang_64
QT_ARCH_DIR=macos

ROOT=$(cd "$(dirname "$0")/.." && pwd)
QT_INSTALL_ROOT=${QT_ROOT:-$ROOT/.qt}
QT_DIR="$QT_INSTALL_ROOT/$QT_VERSION/$QT_ARCH_DIR"

# The svg image plugin stands for the modules beyond qtbase (qtsvg, qtimageformats): a Qt folder
# without it, such as one an older version of this script made, gets them installed.
if [ -d "$QT_DIR/lib/cmake/Qt6" ] && [ -f "$QT_DIR/plugins/imageformats/libqsvg.dylib" ]; then
    echo "Qt $QT_VERSION already installed at $QT_DIR"
    exit 0
fi

if ! command -v uvx >/dev/null 2>&1; then
    echo "uv is required. Install it from https://docs.astral.sh/uv/ and run this script again." >&2
    exit 1
fi

uvx --from aqtinstall aqt install-qt mac desktop "$QT_VERSION" "$QT_ARCH" -O "$QT_INSTALL_ROOT" \
    --archives qtbase qtsvg -m qtimageformats

echo "Qt $QT_VERSION installed at $QT_DIR"
