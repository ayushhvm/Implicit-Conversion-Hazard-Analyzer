#!/usr/bin/env bash
# run.sh — Run the Implicit Conversion Hazard Analyzer
#
# Usage:
#   ./run.sh testcases/tc1_float_to_int.cpp        # analyze a file (text output)
#   ./run.sh testcases/tc1_float_to_int.cpp --json  # JSON output
#   ./run.sh testcases/tc1_float_to_int.cpp --high-only  # HIGH risk only
#   ./run.sh --demo                                 # run all test cases
#   ./run.sh --demo --json                          # all test cases, JSON output
#
# Build first:
#   chmod +x build.sh && ./build.sh
#
# On macOS the sysroot is detected automatically via xcrun.

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ANALYZER="$SCRIPT_DIR/build/analyzer"

# ─── Check binary ────────────────────────────────────────────────────────────
if [[ ! -f "$ANALYZER" ]]; then
    echo "❌  Analyzer not built. Please run:"
    echo "      chmod +x build.sh && ./build.sh"
    exit 1
fi

# ─── macOS: detect SDK sysroot ───────────────────────────────────────────────
SYSROOT_FLAG=""
if [[ "$(uname)" == "Darwin" ]]; then
    SDK="$(xcrun --show-sdk-path 2>/dev/null || true)"
    [[ -n "$SDK" ]] && SYSROOT_FLAG="-isysroot $SDK"
fi

# ─── Parse arguments ─────────────────────────────────────────────────────────
FILE=""
FORMAT_FLAG=""
RISK_FLAG=""
DEMO=false

for arg in "$@"; do
    case "$arg" in
        --json)      FORMAT_FLAG="--output-format=json" ;;
        --high-only) RISK_FLAG="--min-risk=HIGH" ;;
        --demo)      DEMO=true ;;
        --help|-h)
            sed -n '2,11p' "$0"
            exit 0 ;;
        -*)
            echo "Unknown flag: $arg  (use --help)"
            exit 1 ;;
        *)
            FILE="$arg" ;;
    esac
done

# ─── Helper: run analyzer on one file ────────────────────────────────────────
run_file() {
    local f="$1"
    echo ""
    echo "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"
    echo "  📂  $(basename "$f")"
    echo "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"
    # shellcheck disable=SC2086
    "$ANALYZER" "$f" $FORMAT_FLAG $RISK_FLAG -- -std=c++17 $SYSROOT_FLAG 2>/dev/null || true
}

# ─── Run ─────────────────────────────────────────────────────────────────────
if $DEMO; then
    echo "🔍  Implicit Conversion Analyzer — Demo Run"
    TC_COUNT=0
    for tc in "$SCRIPT_DIR"/testcases/tc*.cpp; do
        [[ -f "$tc" ]] || continue
        run_file "$tc"
        TC_COUNT=$((TC_COUNT + 1))
    done
    echo ""
    echo "✅  Demo complete — $TC_COUNT test cases analyzed."

elif [[ -n "$FILE" ]]; then
    if [[ ! -f "$FILE" ]]; then
        echo "❌  File not found: $FILE"
        exit 1
    fi
    run_file "$FILE"

else
    echo "Usage: ./run.sh <file.cpp> [--json] [--high-only]"
    echo "       ./run.sh --demo              # run all built-in test cases"
    echo "       ./run.sh --demo --json       # demo with JSON output"
    echo "       ./run.sh --help"
    echo ""
    echo "Available test cases:"
    for f in "$SCRIPT_DIR"/testcases/tc*.cpp; do
        [[ -f "$f" ]] && printf "  %s\n" "$(basename "$f")"
    done
fi
