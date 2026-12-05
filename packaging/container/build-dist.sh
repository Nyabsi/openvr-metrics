#!/usr/bin/env bash
# Runs inside the build container, started by packaging/build.sh.
set -euo pipefail

SRC_DIR=${SRC_DIR:-/src}
BUILD_DIR=${BUILD_DIR:-/build}
DIST_DIR=${DIST_DIR:-/dist}
BUILD_TYPE=${BUILD_TYPE:-Release}

ALL_TARGETS=(linux-x86_64 linux-arm64 windows-x64)

toolchain_for() {
    case "$1" in
        linux-x86_64) echo "" ;;
        linux-arm64)  echo "$SRC_DIR/cmake/toolchains/linux-aarch64.cmake" ;;
        windows-x64)  echo "$SRC_DIR/cmake/toolchains/windows-x86_64-mingw.cmake" ;;
        *) echo "unknown target '$1' (expected: ${ALL_TARGETS[*]})" >&2; return 1 ;;
    esac
}

build_target() {
    local target=$1 toolchain
    toolchain=$(toolchain_for "$target")

    local args=(
        -S "$SRC_DIR"
        -B "$BUILD_DIR/$target"
        -G Ninja
        -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
        -DMETRICS_COPY_TO_BIN=OFF
    )
    if [[ -n $toolchain ]]; then
        args+=(-DCMAKE_TOOLCHAIN_FILE="$toolchain")
    fi

    echo "==> [$target] configure"
    cmake "${args[@]}"

    echo "==> [$target] build"
    cmake --build "$BUILD_DIR/$target"

    echo "==> [$target] install"
    rm -rf "${DIST_DIR:?}/$target"
    cmake --install "$BUILD_DIR/$target" --prefix "$DIST_DIR/$target" --strip

    local steamrt=""
    case "$target" in
        linux-x86_64) steamrt=$(. /etc/os-release && echo "$BUILD_ID") ;;
        linux-arm64)  steamrt=$(. "$STEAMRT_ARM64_SYSROOT/etc/os-release" && echo "$BUILD_ID") ;;
    esac
    mkdir -p "$DIST_DIR/build-info"
    {
        echo "version=${APP_VERSION:-unknown}"
        echo "build_type=$BUILD_TYPE"
        if [[ -n $steamrt ]]; then
            echo "steam_runtime_sdk=$steamrt"
        fi
    } > "$DIST_DIR/build-info/$target.txt"
}

version_of() {
    sed -n 's/^version=//p' "$DIST_DIR/build-info/$1.txt" 2> /dev/null
}

bundle_linux() {
    local out=$DIST_DIR/linux version
    rm -rf "$out" "$DIST_DIR/build-info/linux.txt"

    version=$(version_of linux-x86_64)
    if [[ -z $version || $version != "$(version_of linux-arm64)" ]]; then
        echo "==> [linux] not bundled, linux-x86_64 and linux-arm64 must be built from the same version"
        return
    fi

    echo "==> [linux] bundle"
    cp -a "$DIST_DIR/linux-x86_64" "$out"
    mkdir "$out/x86_64" "$out/aarch64"
    mv "$out/metrics_overlay" "$out/libopenvr_api.so" "$out/x86_64/"
    cp -a "$DIST_DIR/linux-arm64/metrics_overlay" "$DIST_DIR/linux-arm64/libopenvr_api.so" "$out/aarch64/"
    install -m 0755 "$SRC_DIR/packaging/steam/launch.sh" "$out/metrics_overlay"
    echo "version=$version" > "$DIST_DIR/build-info/linux.txt"
}

targets=("$@")
if [[ ${#targets[@]} -eq 0 ]]; then
    targets=("${ALL_TARGETS[@]}")
fi

for target in "${targets[@]}"; do
    toolchain_for "$target" > /dev/null
done

mkdir -p "$BUILD_DIR" "$DIST_DIR"

for target in "${targets[@]}"; do
    build_target "$target"
done

bundle_linux

echo
echo "==> done"
for target in "${targets[@]}"; do
    echo "$target: $(tr '\n' ' ' < "$DIST_DIR/build-info/$target.txt")"
done
