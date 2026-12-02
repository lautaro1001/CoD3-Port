#!/bin/bash
# CoD3 Port - Build Script (clang-cl + lld-link)
# Para: Git Bash, Linux (WSL), GitHub Codespaces, Linux nativo
# Requiere: clang-cl 17+, lld-link, vcpkg triplet x64-windows-clang

set -euo pipefail

# Colores
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
CYAN='\033[0;36m'
NC='\033[0m'

log() { echo -e "${CYAN}[$(date +%H:%M:%S)]${NC} $1"; }
log_ok() { echo -e "${GREEN}[$(date +%H:%M:%S)]${NC} $1"; }
log_err() { echo -e "${RED}[$(date +%H:%M:%S)]${NC} $1"; }

# ─── Defaults ────────────────────────────────────────────────────────────
CONFIG="RelWithDebInfo"
VCPKG_ROOT="${VCPKG_ROOT:-$HOME/vcpkg}"
BUILD_DIR="build"
JOBS=0
CLEAN=false
NO_TOOLS=false
VERBOSE=false

# ─── Parse args ──────────────────────────────────────────────────────────
while [[ $# -gt 0 ]]; do
    case $1 in
        Debug|Release|RelWithDebInfo|MinSizeRel)
            CONFIG="$1"
            shift
            ;;
        --clean)
            CLEAN=true
            shift
            ;;
        --no-tools)
            NO_TOOLS=true
            shift
            ;;
        -j|--jobs)
            JOBS="$2"
            shift 2
            ;;
        -v|--verbose)
            VERBOSE=true
            shift
            ;;
        --vcpkg-root)
            VCPKG_ROOT="$2"
            shift 2
            ;;
        --build-dir)
            BUILD_DIR="$2"
            shift 2
            ;;
        -h|--help)
            cat <<EOF
Usage: $0 [config] [options]

Configs: Debug, Release, RelWithDebInfo (default), MinSizeRel

Options:
  --clean          Clean build directory before building
  --no-tools       Disable asset pipeline tools
  -j, --jobs N     Parallel jobs (default: nproc)
  -v, --verbose    Verbose output
  --vcpkg-root     Path to vcpkg (default: ~/vcpkg)
  --build-dir      Build directory (default: build)
  -h, --help       Show this help
EOF
            exit 0
            ;;
        *)
            log_err "Unknown option: $1"
            exit 1
            ;;
    esac
done

# ─── Validations ─────────────────────────────────────────────────────────
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ENGINE_DIR="$SCRIPT_DIR/engine"

if [[ ! -d "$ENGINE_DIR" ]]; then
    log_err "Engine directory not found: $ENGINE_DIR"
    exit 1
fi

if ! command -v cmake &> /dev/null; then
    log_err "CMake not found. Install cmake >= 3.25"
    exit 1
fi

if ! command -v clang-cl &> /dev/null; then
    log_err "clang-cl not found. Install LLVM 17+"
    exit 1
fi

if ! command -v lld-link &> /dev/null; then
    log_err "lld-link not found. Install LLVM 17+ with lld"
    exit 1
fi

CMAKE_VERSION=$(cmake --version | head -1 | awk '{print $3}')
if [[ "$(printf '%s\n' "3.25" "$CMAKE_VERSION" | sort -V | head -1)" != "3.25" ]]; then
    log_err "CMake version $CMAKE_VERSION < 3.25 required"
    exit 1
fi

if [[ ! -f "$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" ]]; then
    log_err "vcpkg not found at $VCPKG_ROOT. Set VCPKG_ROOT or use --vcpkg-root"
    exit 1
fi

# ─── Clean ───────────────────────────────────────────────────────────────
if [[ "$CLEAN" == true ]]; then
    log "Cleaning build directory..."
    rm -rf "$BUILD_DIR"
fi

# ─── Configure ───────────────────────────────────────────────────────────
mkdir -p "$BUILD_DIR"

export CC=clang-cl
export CXX=clang-cl
export LINK=lld-link

CMAKE_ARGS=(
    -B "$BUILD_DIR"
    -S "$ENGINE_DIR"
    -G "Ninja"
    "-DCMAKE_BUILD_TYPE=$CONFIG"
    "-DCMAKE_C_COMPILER=clang-cl"
    "-DCMAKE_CXX_COMPILER=clang-cl"
    "-DCMAKE_LINKER=lld-link"
    "-DCMAKE_TOOLCHAIN_FILE=$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
    "-DVCPKG_TARGET_TRIPLET=x64-windows-clang"
    "-DBUILD_RENDERER_DX12=ON"
    "-DBUILD_RENDERER_VULKAN=OFF"
    "-DBUILD_TOOLS=ON"
    "-DBUILD_TESTS=OFF"
    "-DENABLE_PIX=ON"
)

if [[ "$NO_TOOLS" == true ]]; then
    CMAKE_ARGS+=(-DBUILD_TOOLS=OFF)
fi

if [[ "$VERBOSE" == true ]]; then
    CMAKE_ARGS+=(-DCMAKE_VERBOSE_MAKEFILE=ON)
fi

log "Configuring project ($CONFIG) with clang-cl..."
cmake "${CMAKE_ARGS[@]}"

# ─── Build ───────────────────────────────────────────────────────────────
BUILD_ARGS=(--build "$BUILD_DIR" --config "$CONFIG")

if [[ "$JOBS" -gt 0 ]]; then
    BUILD_ARGS+=(--parallel "$JOBS")
else
    BUILD_ARGS+=(--parallel "$(nproc)")
fi

if [[ "$VERBOSE" == true ]]; then
    BUILD_ARGS+=(--verbose)
fi

log "Building project..."
cmake "${BUILD_ARGS[@]}"

# ─── Result ──────────────────────────────────────────────────────────────
EXE_PATH="$BUILD_DIR/bin/CoD3Port.exe"
if [[ -f "$EXE_PATH" ]]; then
    log_ok "Build successful! Executable: $EXE_PATH"

    # Crear distribución
    DIST_DIR="dist/CoD3Port-$CONFIG"
    log "Creando distribución en $DIST_DIR..."
    mkdir -p "$DIST_DIR"
    cp "$EXE_PATH" "$DIST_DIR/"
    cp "$BUILD_DIR/bin/$CONFIG/"*CoD3Engine*.dll "$DIST_DIR/" 2>/dev/null || true
    cp -r tools "$DIST_DIR/"
    cp README.md LEGAL.md LICENSE "$DIST_DIR/" 2>/dev/null || true

    log_ok "Distribución lista en: $DIST_DIR"
    echo
    echo "Asset pipeline:"
    echo "  1. Mount CoD3 PS2 ISO or insert DVD"
    echo "  2. python3 tools/asset-extractor/extract_iwd.py /mnt/cdrom ./assets --all --categorize -v"
    echo "  3. python3 tools/asset-converter/convert_assets.py ./assets ./assets --all --format ktx2 -j 8 -v"
    echo "  4. ./dist/CoD3Port-$CONFIG/CoD3Port.exe"
else
    log_err "Executable not found at expected path"
    exit 1
fi