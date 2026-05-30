#!/usr/bin/env bash
# build.sh – Convenience build script for the Implicit Conversion Analyzer
#
# Usage:
#   chmod +x build.sh
#   ./build.sh
#
# The script detects your OS, finds the correct LLVM installation, and
# builds the analyzer binary at ./build/analyzer.

set -e  # Exit immediately on error

# ──────────────────────────────────────────────────────────────────────────────
# Detect OS and locate LLVM
# ──────────────────────────────────────────────────────────────────────────────
LLVM_PREFIX=""
LLVM_CC=""
LLVM_CXX=""

if [[ "$(uname)" == "Darwin" ]]; then
    echo "🍎 macOS detected"
    if command -v brew &>/dev/null; then
        LLVM_PREFIX="$(brew --prefix llvm 2>/dev/null || true)"
    fi
    if [[ -z "$LLVM_PREFIX" || ! -d "$LLVM_PREFIX" ]]; then
        echo "❌ LLVM not found via Homebrew. Please run: brew install llvm"
        exit 1
    fi
    echo "✅ Found LLVM at: $LLVM_PREFIX"
    # Use Homebrew LLVM's own clang to avoid Apple linker bitcode version mismatch
    LLVM_CC="$LLVM_PREFIX/bin/clang"
    LLVM_CXX="$LLVM_PREFIX/bin/clang++"
    # Detect macOS SDK sysroot (needed at analyzer runtime for system headers)
    MACOS_SDK="$(xcrun --show-sdk-path 2>/dev/null || true)"
    if [[ -n "$MACOS_SDK" ]]; then
        echo "✅ macOS SDK: $MACOS_SDK"
    fi
else
    echo "🐧 Linux detected"
    # Try system LLVM (apt-installed)
    if command -v llvm-config &>/dev/null; then
        LLVM_PREFIX="$(llvm-config --prefix)"
        echo "✅ Found LLVM at: $LLVM_PREFIX"
        LLVM_CC="$(which clang)"
        LLVM_CXX="$(which clang++)"
    else
        echo "⚠️  llvm-config not found. Trying without prefix (system cmake paths)..."
        LLVM_CC="$(which clang)"
        LLVM_CXX="$(which clang++)"
    fi
fi

# ──────────────────────────────────────────────────────────────────────────────
# Build
# ──────────────────────────────────────────────────────────────────────────────
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$SCRIPT_DIR/build"

echo ""
echo "🔨 Configuring..."
mkdir -p "$BUILD_DIR"

cmake_args=(
    -B "$BUILD_DIR"
    -S "$SCRIPT_DIR"
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
)

[[ -n "$LLVM_PREFIX" ]] && cmake_args+=(-DCMAKE_PREFIX_PATH="$LLVM_PREFIX")
[[ -n "$LLVM_CC"     ]] && cmake_args+=(-DCMAKE_C_COMPILER="$LLVM_CC")
[[ -n "$LLVM_CXX"    ]] && cmake_args+=(-DCMAKE_CXX_COMPILER="$LLVM_CXX")

cmake "${cmake_args[@]}"

echo ""
echo "🔨 Building..."
NCORES=$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)
cmake --build "$BUILD_DIR" --parallel "$NCORES"

echo ""
echo "✅ Build complete!"
echo ""
echo "▶️  Run the analyzer:"
echo "    $BUILD_DIR/analyzer test.cpp -- -std=c++17"
echo ""
