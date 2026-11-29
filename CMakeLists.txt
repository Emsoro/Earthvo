# SPDX-License-Identifier: MIT
# Earthvo Studio - Werfs UI prototype. Pure C++ runtime, no TTS backend yet.
cmake_minimum_required(VERSION 3.25)
project(Earthvo VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8 /EHsc /Zc:__cplusplus /Zc:preprocessor)
    add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

set(WUI_ROOT "D:/Cplusplus/Werfs" CACHE PATH "Root of the Werfs UI framework")

set(FRAMEWORK_SRC
    framework/src/core/Core.cpp
    framework/src/core/Widget.cpp
    framework/src/core/Types.cpp
    framework/src/core/Controls.cpp
    framework/src/core/Chart.cpp
    framework/src/core/ChartData.cpp
    framework/src/core/Overlay.cpp
    framework/src/core/Animation.cpp
    framework/src/core/VisualStates.cpp
    framework/src/core/TextInput.cpp
    framework/src/mvvm/Binding.cpp
    framework/src/mvvm/Converters.cpp
    framework/src/waml/Diagnostics.cpp
    framework/src/waml/Parser.cpp
    framework/src/waml/StyleTriggers.cpp
    framework/src/render/SoftwareRender.cpp
    framework/src/platform/Resources.cpp
    framework/src/platform/FileDialogWin32.cpp
    framework/src/platform/Image.cpp
    framework/src/platform/ImageWin32.cpp
    framework/src/platform/TextInputWin32.cpp
)
list(TRANSFORM FRAMEWORK_SRC PREPEND "${WUI_ROOT}/")

add_library(wui_framework STATIC ${FRAMEWORK_SRC})
target_include_directories(wui_framework PUBLIC
    ${WUI_ROOT}/framework/src
    ${WUI_ROOT}/framework/src/core
    ${WUI_ROOT}/framework/src/mvvm
    ${WUI_ROOT}/framework/src/waml
    ${WUI_ROOT}/framework/src/render
    ${WUI_ROOT}/framework/src/platform
)
target_link_libraries(wui_framework PUBLIC d2d1 dwrite windowscodecs ole32 version)
target_compile_definitions(wui_framework PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)

add_library(wui_render_d2d STATIC ${WUI_ROOT}/framework/src/render/D2DRender.cpp)
target_link_libraries(wui_render_d2d PUBLIC wui_framework d2d1 dwrite windowscodecs ole32)

set(APP_SRC
    ${WUI_ROOT}/samples/shared/SampleHost.cpp
    src/main.cpp
    src/EarthvoVm.cpp
)

add_executable(Earthvo WIN32 ${APP_SRC} resources/app.rc)
target_include_directories(Earthvo PRIVATE
    src
    ${WUI_ROOT}/samples/shared
    ${WUI_ROOT}/framework/src
    ${WUI_ROOT}/framework/src/core
    ${WUI_ROOT}/framework/src/mvvm
    ${WUI_ROOT}/framework/src/waml
    ${WUI_ROOT}/framework/src/render
    ${WUI_ROOT}/framework/src/platform
)
target_link_libraries(Earthvo PRIVATE wui_render_d2d shcore)
target_link_options(Earthvo PRIVATE
    "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/resources/app.manifest")
