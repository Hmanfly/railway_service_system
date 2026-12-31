#!/bin/bash
# 从脚本所在的工程根目录构建，支持双击运行以及从其他工作目录调用。
set -euo pipefail

root="$(cd "$(dirname "$0")" && pwd)"
build_dir="$root/build-debug"
tools_dir="$root/work/build-tools"
qt_dir="$root/work/qt612"
cmake_bin="$tools_dir/lib/python3.11/site-packages/cmake/data/bin"
flags=(-DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON)

# 本机优先复用离线工具链。克隆仓库后可直接使用已安装的 CMake 和 Qt。
if [[ -x "$cmake_bin/cmake" && -x "$tools_dir/bin/ninja" && -f "$qt_dir/lib/cmake/Qt6/Qt6Config.cmake" ]]; then
    export PATH="$cmake_bin:$tools_dir/bin:$PATH"
    export CLANG_MODULE_CACHE_PATH="$build_dir/clang-cache"
    flags+=(-G Ninja "-DCMAKE_PREFIX_PATH=$qt_dir")
else
    export PATH="$PATH:/opt/homebrew/bin:/usr/local/bin"
    if ! command -v cmake >/dev/null; then
        echo "请先安装 CMake 和 Qt 6，参见根目录 README.md。"
        exit 1
    fi
    if [[ -z "${CMAKE_PREFIX_PATH:-}" && -d /opt/homebrew/opt/qt ]]; then
        export CMAKE_PREFIX_PATH=/opt/homebrew/opt/qt
    fi
fi

if [[ "$(uname -s)" == Darwin ]]; then
    flags+=("-DCMAKE_OSX_SYSROOT=$(xcrun --sdk macosx --show-sdk-path)")
fi
cmake -S "$root" -B "$build_dir" "${flags[@]}"
cmake --build "$build_dir" --config Debug --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
ctest --test-dir "$build_dir" -C Debug --output-on-failure
echo "构建和测试通过。构建目录为 $build_dir"
