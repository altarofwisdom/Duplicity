cmake_minimum_required(VERSION 3.24)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Minimum macOS (REQ-PLAT-001)")

project(Duplicity VERSION 0.1.0 LANGUAGES C CXX)

# Self-contained binaries on Windows: no Visual C++ redistributable to install.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

# ---- Third party (all compatible with AGPL-3.0, see LICENSE and THIRD_PARTY_LICENSES.md)
add_subdirectory(external/JUCE EXCLUDE_FROM_ALL)

set(INSTALL_DOCS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory(external/ogg EXCLUDE_FROM_ALL)
add_subdirectory(external/opus EXCLUDE_FROM_ALL)

add_library(opusfile STATIC
    external/opusfile/src/info.c
    external/opusfile/src/internal.c
    external/opusfile/src/opusfile.c
    external/opusfile/src/stream.c)
target_include_directories(opusfile PUBLIC external/opusfile/include external/opus/include)
target_link_libraries(opusfile PUBLIC opus ogg)
target_compile_options(opusfile PRIVATE -w)

set(WAVPACK_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(WAVPACK_BUILD_COOLEDIT_PLUGIN OFF CACHE BOOL "" FORCE)
set(WAVPACK_BUILD_WINAMP_PLUGIN OFF CACHE BOOL "" FORCE)
set(WAVPACK_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
set(WAVPACK_ENABLE_LIBCRYPTO OFF CACHE BOOL "" FORCE)
if(WIN32)
    set(WAVPACK_ENABLE_ASM OFF CACHE BOOL "" FORCE)
endif()
add_subdirectory(external/WavPack EXCLUDE_FROM_ALL)

set(BUILD_BINDINGS OFF CACHE BOOL "" FORCE)
add_subdirectory(external/taglib EXCLUDE_FROM_ALL)
set(TAGLIB_INCLUDES
    external/taglib/taglib
    external/taglib/taglib/toolkit
    external/taglib/taglib/mp4
    external/taglib/taglib/mpeg
    external/taglib/taglib/mpeg/id3v2
    external/taglib/taglib/mpeg/id3v2/frames
    external/taglib/taglib/riff
    external/taglib/taglib/riff/aiff
    external/taglib/taglib/riff/wav
    ${CMAKE_CURRENT_BINARY_DIR}/external/taglib)

# SQLite (public domain): the official amalgamation, kept in the repository.
add_library(sqlite3_static STATIC external/sqlite/sqlite3.c)
target_include_directories(sqlite3_static PUBLIC external/sqlite)
if(UNIX AND NOT APPLE)
    target_link_libraries(sqlite3_static PUBLIC ${CMAKE_DL_LIBS} m)
endif()
target_compile_options(sqlite3_static PRIVATE -w)

# ---- core: pure C++, no JUCE, no UI
add_library(duplicity_core STATIC
    src/core/Dsp.cpp
    src/core/Features.cpp
    src/core/Compare.cpp
    src/core/TagMatch.cpp
    src/core/Matcher.cpp
    src/core/Grouping.cpp
    src/core/Serialize.cpp
    src/core/Waveform.cpp)
target_include_directories(duplicity_core PUBLIC src)

set(DUPLICITY_JUCE_DEFS
    JUCE_WEB_BROWSER=1
    JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
    JUCE_MODAL_LOOPS_PERMITTED=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1)

# Platform decoder, needed by every target that decodes.
set(DUPLICITY_DECODE_SOURCES src/decode/Decoders.cpp src/decode/Extract.cpp)
if(NOT APPLE)
    list(APPEND DUPLICITY_DECODE_SOURCES src/decode/Mp3.cpp)
    include_directories(SYSTEM external/minimp3)
endif()
if(WIN32)
    list(APPEND DUPLICITY_DECODE_SOURCES src/decode/MediaFoundation_win.cpp)
endif()
if(UNIX AND NOT APPLE)
    # Linux has no system AAC or ALAC codec: FAAD2 (GPL-2.0+) and Apple's ALAC decoder (Apache-2.0).
    add_subdirectory(external/faad2 EXCLUDE_FROM_ALL)
    add_library(alac_decoder STATIC
        external/alac/codec/ALACDecoder.cpp
        external/alac/codec/ALACBitUtilities.c
        external/alac/codec/EndianPortable.c
        external/alac/codec/ag_dec.c
        external/alac/codec/dp_dec.c
        external/alac/codec/matrix_dec.c)
    target_include_directories(alac_decoder PUBLIC external/alac/codec)
    target_compile_options(alac_decoder PRIVATE -w)
    list(APPEND DUPLICITY_DECODE_SOURCES src/decode/Mp4_linux.cpp src/decode/Alac_linux.cpp)
endif()

# ---- decoder worker process (DES-ARCH-003)
juce_add_console_app(duplicity-worker PRODUCT_NAME "duplicity-worker")
target_sources(duplicity-worker PRIVATE src/worker/Main.cpp ${DUPLICITY_DECODE_SOURCES})
target_compile_definitions(duplicity-worker PRIVATE ${DUPLICITY_JUCE_DEFS} JUCE_WEB_BROWSER=0)
target_include_directories(duplicity-worker PRIVATE src ${TAGLIB_INCLUDES} external/WavPack/include)
target_link_libraries(duplicity-worker PRIVATE
    duplicity_core juce::juce_audio_formats juce::juce_core tag opusfile wavpack
    juce::juce_recommended_config_flags)

# ---- engine: database, scanning, file actions
add_library(duplicity_engine INTERFACE)
target_sources(duplicity_engine INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/engine/Database.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/engine/FileOps.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/engine/ScanEngine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/engine/Library.cpp)
target_link_libraries(duplicity_engine INTERFACE duplicity_core sqlite3_static)
if(WIN32)
    target_sources(duplicity_engine INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src/engine/Recycle_win.cpp)
endif()


# ---- application
juce_add_binary_data(duplicity_ui NAMESPACE UiData HEADER_NAME UiData.h SOURCES
    ui/index.html
    ui/style.css
    ui/backend.js
    ui/table.js
    ui/dialogs.js
    ui/app.js
    external/JUCE/modules/juce_gui_extra/native/typescript/webview-interop/dist/index.js)

# Icon: drawn by docs/design/icon/draw_eyes.swift, one artwork per size.
set(DUPLICITY_ICON_ARGS "")
if(WIN32)
    set(DUPLICITY_ICON_ARGS ICON_BIG ${CMAKE_CURRENT_SOURCE_DIR}/resources/icon-1024.png
                            ICON_SMALL ${CMAKE_CURRENT_SOURCE_DIR}/resources/icon-128.png)
endif()

if(APPLE)
    set(DUPLICITY_PLATFORM_SOURCE src/app/Platform_mac.mm)
elseif(WIN32)
    set(DUPLICITY_PLATFORM_SOURCE src/app/Platform_win.cpp)
else()
    set(DUPLICITY_PLATFORM_SOURCE src/app/Platform_linux.cpp)
endif()

juce_add_gui_app(Duplicity
    ${DUPLICITY_ICON_ARGS}
    PRODUCT_NAME "Duplicity"
    BUNDLE_ID "com.altarofwisdom.duplicity"
    NEEDS_WEB_BROWSER TRUE
    NEEDS_WEBVIEW2 TRUE)
target_sources(Duplicity PRIVATE
    src/app/Main.cpp
    src/app/Bridge.cpp
    src/app/Player.cpp
    ${DUPLICITY_PLATFORM_SOURCE}
    ${DUPLICITY_DECODE_SOURCES})
target_compile_definitions(Duplicity PRIVATE ${DUPLICITY_JUCE_DEFS}
    JUCE_APPLICATION_NAME_STRING="Duplicity"
    JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}")
target_include_directories(Duplicity PRIVATE src ${TAGLIB_INCLUDES} external/WavPack/include)
target_link_libraries(Duplicity PRIVATE
    duplicity_engine duplicity_ui tag opusfile wavpack
    juce::juce_audio_devices juce::juce_audio_formats juce::juce_audio_utils juce::juce_gui_extra
    juce::juce_recommended_config_flags)
if(APPLE)
    set(DUPLICITY_ICNS ${CMAKE_CURRENT_SOURCE_DIR}/resources/Duplicity.icns)
    target_sources(Duplicity PRIVATE ${DUPLICITY_ICNS})
    set_source_files_properties(${DUPLICITY_ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    # The licences ship with the application, as in the Windows and Linux packages.
    set(DUPLICITY_LICENCES ${CMAKE_CURRENT_SOURCE_DIR}/LICENSE ${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_LICENSES.md)
    target_sources(Duplicity PRIVATE ${DUPLICITY_LICENCES})
    set_source_files_properties(${DUPLICITY_LICENCES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(Duplicity PROPERTIES MACOSX_BUNDLE_ICON_FILE Duplicity.icns)
    add_custom_command(TARGET Duplicity POST_BUILD
        COMMAND plutil -replace CFBundleIconFile -string Duplicity.icns $<TARGET_BUNDLE_CONTENT_DIR:Duplicity>/Info.plist
        COMMENT "Setting the application icon")
endif()
add_dependencies(Duplicity duplicity-worker)
add_custom_command(TARGET Duplicity POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:duplicity-worker> $<TARGET_FILE_DIR:Duplicity>/
    COMMENT "Copying the decoder worker into the application")
if(APPLE)
    # The bundle changed after linking (worker, icon): sign it again for local use.
    add_custom_command(TARGET Duplicity POST_BUILD
        COMMAND codesign --force --deep --sign - $<TARGET_BUNDLE_DIR:Duplicity>
        COMMENT "Signing the application")
endif()

# ---- tests
add_subdirectory(external/Catch2 EXCLUDE_FROM_ALL)
juce_add_console_app(duplicity-tests PRODUCT_NAME "duplicity-tests")
target_sources(duplicity-tests PRIVATE
    tests/CoreTests.cpp
    tests/EngineTests.cpp
    ${DUPLICITY_DECODE_SOURCES})
target_compile_definitions(duplicity-tests PRIVATE ${DUPLICITY_JUCE_DEFS} JUCE_WEB_BROWSER=0
    DUPLICITY_WORKER_PATH="$<TARGET_FILE:duplicity-worker>")
target_include_directories(duplicity-tests PRIVATE src ${TAGLIB_INCLUDES} external/WavPack/include)
target_link_libraries(duplicity-tests PRIVATE
    duplicity_engine Catch2::Catch2WithMain tag opusfile wavpack
    juce::juce_audio_formats juce::juce_core juce::juce_recommended_config_flags)
add_dependencies(duplicity-tests duplicity-worker)

if(WIN32)
    foreach(target duplicity-worker Duplicity duplicity-tests)
        target_link_libraries(${target} PRIVATE mfplat mfreadwrite mfuuid propsys shlwapi dwmapi)
    endforeach()
endif()

if(UNIX AND NOT APPLE)
    foreach(target duplicity-worker Duplicity duplicity-tests)
        target_link_libraries(${target} PRIVATE faad alac_decoder)
    endforeach()
endif()
