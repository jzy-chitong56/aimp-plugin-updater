#!/bin/sh
# 在 Linux 上用 mingw-w64 交叉编译 32/64 位插件，产物合并到 dist/aimp_plugin_updater。
# 需要：apt install g++-mingw-w64-x86-64 g++-mingw-w64-i686 cmake
set -e
cd "$(dirname "$0")"

cat > /tmp/mingw64.cmake <<'EOF'
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER x86_64-w64-mingw32-gcc)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32-g++)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32-windres)
EOF

cat > /tmp/mingw32.cmake <<'EOF'
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR i686)
set(CMAKE_C_COMPILER i686-w64-mingw32-gcc)
set(CMAKE_CXX_COMPILER i686-w64-mingw32-g++)
set(CMAKE_RC_COMPILER i686-w64-mingw32-windres)
EOF

cmake -S . -B build-x64 -DCMAKE_TOOLCHAIN_FILE=/tmp/mingw64.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-x64 -j"$(nproc)"
cmake -S . -B build-x86 -DCMAKE_TOOLCHAIN_FILE=/tmp/mingw32.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-x86 -j"$(nproc)"

rm -rf dist/aimp_plugin_updater
mkdir -p dist/aimp_plugin_updater/x64
cp build-x86/dist/x86/aimp_plugin_updater/* dist/aimp_plugin_updater/
cp build-x64/dist/x64/aimp_plugin_updater/* dist/aimp_plugin_updater/x64/
echo "完成: dist/aimp_plugin_updater (复制到 AIMP 的 Plugins 目录即可)"
