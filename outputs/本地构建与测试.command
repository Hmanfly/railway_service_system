#!/bin/bash
# 使用本工作区内的 SDK 复编并运行测试，无需全局安装或联网。
set -euo pipefail

output_dir="$(cd "$(dirname "$0")" && pwd)"
workspace="$(cd "$output_dir/.." && pwd)"
tools_dir="$workspace/work/build-tools"
qt_dir="$workspace/work/qt612"
cmake_bin="$tools_dir/lib/python3.11/site-packages/cmake/data/bin"
build_dir="$workspace/work/local-v120"

# 原工作区使用离线工具链。独立解压后也可使用本机 CMake、Qt 6 与默认生成器。
flags=()
if [[ -x "$cmake_bin/cmake" && -x "$tools_dir/bin/ninja" && -f "$qt_dir/lib/cmake/Qt6/Qt6Config.cmake" ]]; then
    export PATH="$cmake_bin:$tools_dir/bin:$PATH"
    export CLANG_MODULE_CACHE_PATH="$workspace/work/cache/clang"
    flags+=(-G Ninja "-DCMAKE_PREFIX_PATH=$qt_dir")
else
    export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
    if ! command -v cmake >/dev/null; then
        echo "请先安装 CMake 和 Qt 6，参见工程 README.md。" >&2
        exit 1
    fi
    build_dir="$output_dir/build-debug"
    if [[ -z "${CMAKE_PREFIX_PATH:-}" && -d /opt/homebrew/opt/qt ]]; then
        export CMAKE_PREFIX_PATH=/opt/homebrew/opt/qt
    fi
fi
flags+=(-DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON)
if [[ "$(uname -s)" == Darwin ]]; then
    flags+=("-DCMAKE_OSX_SYSROOT=$(xcrun --sdk macosx --show-sdk-path)")
fi
cmake -S "$output_dir/HighSpeedRailwaySystem" -B "$build_dir" "${flags[@]}"
cmake --build "$build_dir" --parallel 4
ctest --test-dir "$build_dir" --output-on-failure
echo "通过。新构建位于 $build_dir/AuroraRail.app"
