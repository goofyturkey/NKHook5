#!/usr/bin/env bash
set -euo pipefail

# Build one ABI, or both (the default), with a host-installed Android NDK.
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ndk="${ANDROID_NDK_HOME:-${ANDROID_NDK_ROOT:-}}"
if [[ -z "$ndk" || ! -f "$ndk/build/cmake/android.toolchain.cmake" ]]; then
    echo "Set ANDROID_NDK_HOME (or ANDROID_NDK_ROOT) to an Android NDK r27 or newer." >&2
    exit 1
fi
abi="${1:-all}"
case "$abi" in
    all) abis=(arm64-v8a armeabi-v7a) ;;
    arm64-v8a|armeabi-v7a) abis=("$abi") ;;
    *) echo "Usage: $0 [all|arm64-v8a|armeabi-v7a]" >&2; exit 1 ;;
esac
for abi in "${abis[@]}"; do
    output="$root/build/android/$abi"
    cmake -S "$root" -B "$output" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI="$abi" \
        -DANDROID_PLATFORM=android-21 \
        -DANDROID_STL=c++_static \
        -DCMAKE_BUILD_TYPE=Release \
        -DNKHOOK_BUILD_RUNTIME=OFF \
        -DNKHOOK_BUILD_DEVKIT=ON \
        -DNKHOOK_BUILD_TESTS=ON
    cmake --build "$output" --target DevKit DevKitPortabilityTests DevKitGuiTests --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-2}"
    echo "Built: $output/DevKit/DevKit"
done
