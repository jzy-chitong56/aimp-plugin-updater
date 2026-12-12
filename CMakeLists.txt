cmake_minimum_required(VERSION 3.16)
project(AIMPPluginUpdater LANGUAGES CXX RC)

if(NOT WIN32)
    message(FATAL_ERROR "这个项目只能为 Windows 构建（AIMP 插件是 DLL）")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

add_definitions(-DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0601 -DWINVER=0x0601 -DNOMINMAX)

# AIMP SDK 头文件目录（apiPlugin.h 等）。默认用仓库根目录下的 sdk/，
# 也可以用 -DAIMP_SDK_DIR=... 指到别处（CI 里是构建时下载的）。
if(NOT AIMP_SDK_DIR)
    set(AIMP_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/sdk")
endif()
if(NOT EXISTS "${AIMP_SDK_DIR}/apiPlugin.h")
    message(FATAL_ERROR "找不到 AIMP SDK 头文件：${AIMP_SDK_DIR}/apiPlugin.h。\n"
        "请把 SDK 里的 Sources/Cpp/*.h 放到 sdk/，或传 -DAIMP_SDK_DIR=<目录>。")
endif()

set(PLUGIN_SOURCES
    src/Plugin.cpp
    src/SettingsDialog.cpp
    src/Updater.cpp
    src/Lang.cpp
    src/Catalog.cpp
    src/Http.cpp
    src/Config.cpp
    src/PluginScanner.cpp
    src/Version.cpp
    src/Util.cpp
    res/plugin.rc
)

add_library(aimp_plugin_updater SHARED ${PLUGIN_SOURCES})
target_include_directories(aimp_plugin_updater PRIVATE src "${AIMP_SDK_DIR}")
target_link_libraries(aimp_plugin_updater PRIVATE winhttp version comctl32 shell32)

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    target_sources(aimp_plugin_updater PRIVATE res/exports_x64.def)
    set(ARCH_NAME "x64")
elseif(MINGW)
    # MinGW 的 ld 不能像 MSVC 那样在 .def 里给符号起别名，用 --kill-at 去掉 @4 后缀
    target_sources(aimp_plugin_updater PRIVATE res/exports_x86_mingw.def)
    target_link_options(aimp_plugin_updater PRIVATE -Wl,--kill-at)
    set(ARCH_NAME "x86")
else()
    target_sources(aimp_plugin_updater PRIVATE res/exports_x86.def)
    set(ARCH_NAME "x86")
endif()

set_target_properties(aimp_plugin_updater PROPERTIES
    PREFIX ""
    OUTPUT_NAME "aimp_plugin_updater"
)

if(MSVC)
    target_compile_options(aimp_plugin_updater PRIVATE /utf-8 /W3 /EHsc)
    target_compile_definitions(aimp_plugin_updater PRIVATE _CRT_SECURE_NO_WARNINGS)
    set_property(TARGET aimp_plugin_updater PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
else()
    target_compile_options(aimp_plugin_updater PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-cast-function-type)
    target_link_options(aimp_plugin_updater PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# 输出成 AIMP 插件包结构：dist/<arch>/aimp_plugin_updater/aimp_plugin_updater.dll
set_target_properties(aimp_plugin_updater PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/dist/${ARCH_NAME}/aimp_plugin_updater")
