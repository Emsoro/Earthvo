# SPDX-License-Identifier: MIT
# Earthvo Studio - pure C++ runtime: Werfs UI + ONNX Runtime + WASAPI.
cmake_minimum_required(VERSION 3.25)
project(Earthvo VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8 /EHsc /Zc:__cplusplus /Zc:preprocessor)
    add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

set(WUI_ROOT "D:/Cplusplus/Werfs" CACHE PATH "Root of the Werfs UI framework")
set(ORT_ROOT "D:/Cplusplus/Vokonote/deps/onnxruntime" CACHE PATH "ONNX Runtime include/lib root")
set(ESPEAK_ROOT "C:/Program Files/Calibre2/app/bin/piper" CACHE PATH "espeak-ng DLL + data root (dev convenience)")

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

# ---------------------------------------------------------------------------
# Backend sources shared by the app and the console smoke test
# ---------------------------------------------------------------------------
set(BACKEND_SRC
    src/infra/ModelPaths.cpp
    src/ort/OrtSession.cpp
    src/audio/WavReader.cpp
    src/audio/WavWriter.cpp
    src/audio/Resampler.cpp
    src/audio/WasapiPlayer.cpp
    src/text/TextNormalizer.cpp
    src/text/EspeakG2P.cpp
    src/engine/kokoro/KokoroTokenizer.cpp
    src/engine/kokoro/KokoroTextFrontend.cpp
    src/engine/kokoro/KokoroVoiceBank.cpp
    src/engine/kokoro/KokoroEngine.cpp
    src/infra/Json.cpp
    src/engine/moss/MossTokenizer.cpp
    src/engine/moss/MossTextFrontend.cpp
    src/engine/moss/MossGlobalDecoder.cpp
    src/engine/moss/MossSampler.cpp
    src/engine/moss/MossLocalDecoder.cpp
    src/engine/moss/MossCodec.cpp
    src/engine/moss/MossEngine.cpp
    src/engine/TtsJobManager.cpp
    tools/BackendSmokeTest.cpp
    tools/MossSmokeTest.cpp
)

set(APP_INCLUDES
    src
    src/audio
    src/engine
    src/engine/kokoro
    src/engine/moss
    src/infra
    src/ort
    src/text
    tools
    ${ORT_ROOT}/include
    ${WUI_ROOT}/samples/shared
    ${WUI_ROOT}/framework/src
    ${WUI_ROOT}/framework/src/core
    ${WUI_ROOT}/framework/src/mvvm
    ${WUI_ROOT}/framework/src/waml
    ${WUI_ROOT}/framework/src/render
    ${WUI_ROOT}/framework/src/platform
)

set(APP_SRC
    ${WUI_ROOT}/samples/shared/SampleHost.cpp
    src/main.cpp
    src/EarthvoVm.cpp
    ${BACKEND_SRC}
)

add_executable(Earthvo WIN32 ${APP_SRC} resources/app.rc)
target_include_directories(Earthvo PRIVATE ${APP_INCLUDES})
target_compile_definitions(Earthvo PRIVATE
    EARTHVO_DEV_MODEL_ROOT=L"${CMAKE_CURRENT_SOURCE_DIR}/models")
target_link_libraries(Earthvo PRIVATE
    wui_render_d2d shcore ole32 mmdevapi "${ORT_ROOT}/lib/onnxruntime.lib")
target_link_options(Earthvo PRIVATE
    "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/resources/app.manifest")

# Console harness: verifies WAV round-trip + real Kokoro inference without UI.
add_executable(BackendSmokeTest
    tools/BackendSmokeMain.cpp
    ${BACKEND_SRC}
)
target_include_directories(BackendSmokeTest PRIVATE ${APP_INCLUDES})
target_compile_definitions(BackendSmokeTest PRIVATE
    EARTHVO_DEV_MODEL_ROOT=L"${CMAKE_CURRENT_SOURCE_DIR}/models")
target_link_libraries(BackendSmokeTest PRIVATE ole32 mmdevapi "${ORT_ROOT}/lib/onnxruntime.lib")

# Console harness for the MOSS text frontend + global decoder (P3).
add_executable(MossSmokeTest
    tools/MossSmokeMain.cpp
    ${BACKEND_SRC}
)
target_include_directories(MossSmokeTest PRIVATE ${APP_INCLUDES})
target_compile_definitions(MossSmokeTest PRIVATE
    EARTHVO_DEV_MODEL_ROOT=L"${CMAKE_CURRENT_SOURCE_DIR}/models")
target_link_libraries(MossSmokeTest PRIVATE ole32 mmdevapi "${ORT_ROOT}/lib/onnxruntime.lib")

# Runtime dependencies next to both executables.
foreach(TARGET Earthvo BackendSmokeTest MossSmokeTest)
    add_custom_command(TARGET ${TARGET} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${ORT_ROOT}/lib/onnxruntime.dll" "$<TARGET_FILE_DIR:${TARGET}>")
    add_custom_command(TARGET ${TARGET} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/resources/moss_spm_vocab.tsv"
                "$<TARGET_FILE_DIR:${TARGET}>/moss_spm_vocab.tsv")
    if(EXISTS "${ESPEAK_ROOT}/espeak-ng.dll")
        add_custom_command(TARGET ${TARGET} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${ESPEAK_ROOT}/espeak-ng.dll" "$<TARGET_FILE_DIR:${TARGET}>")
        add_custom_command(TARGET ${TARGET} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${ESPEAK_ROOT}/espeak-ng-data" "$<TARGET_FILE_DIR:${TARGET}>/espeak-ng-data")
    endif()
endforeach()
