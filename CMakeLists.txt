cmake_minimum_required(VERSION 3.24)
project(NoxPlayer VERSION 1.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

include(CTest)
if (BUILD_TESTING)
    add_executable(playlist-test tests/playlist.cpp src/media_inputs.cpp src/media_import.cpp src/playlist_model.cpp src/http_media_url.cpp)
    target_include_directories(playlist-test PRIVATE src)
    target_link_libraries(playlist-test PRIVATE Threads::Threads)
    add_test(NAME playlist COMMAND playlist-test)
    add_executable(scrub-test tests/scrub_throttle.cpp)
    target_include_directories(scrub-test PRIVATE src)
    add_test(NAME scrub COMMAND scrub-test)
    add_executable(http-media-url-test tests/http_media_url.cpp src/http_media_url.cpp)
    target_include_directories(http-media-url-test PRIVATE src)
    add_test(NAME http-media-url COMMAND http-media-url-test)
endif()

option(BUILD_PLAYER "Build the native Windows player" ${WIN32})
if (NOT BUILD_PLAYER)
    return()
endif()
if (NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "The desktop player requires the Windows SDK and MSVC.")
endif()
enable_language(RC)

set(MPV_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mpv" CACHE PATH "Path to libmpv SDK")

add_library(nox_thumbnails STATIC src/thumb_cache.cpp src/thumb_generator.cpp src/thumb_decoder.cpp)
target_compile_definitions(nox_thumbnails PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(nox_thumbnails PRIVATE /W4 /permissive- /utf-8 /EHsc)
set_property(TARGET nox_thumbnails PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_include_directories(nox_thumbnails PUBLIC src)
target_link_libraries(nox_thumbnails PRIVATE windowscodecs ole32 uuid)

if (BUILD_TESTING)
    add_executable(thumbnails-test tests/thumbnails.cpp)
    set_property(TARGET thumbnails-test PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_link_libraries(thumbnails-test PRIVATE nox_thumbnails)
endif()

add_executable(NoxPlayer WIN32
    src/main.cpp
    src/app_config.hpp
    src/app_config.cpp
    src/win_util.hpp
    src/win_util.cpp
    src/playlist_model.hpp
    src/playlist_model.cpp
    src/media_inputs.cpp
    src/media_inputs.hpp
    src/media_import.cpp
    src/media_import.hpp
    src/taskbar_progress.hpp
    src/taskbar_progress.cpp
    src/smtc_controller.hpp
    src/smtc_controller.cpp
    src/playback_state.hpp
    src/mpv_engine.hpp
    src/mpv_engine.cpp
    src/overlay_window.hpp
    src/overlay_window.cpp
    src/overlay_graphics.cpp
    src/overlay_draw.cpp
    src/overlay_input.cpp
    src/main_window.hpp
    src/main_window.cpp
    src/main_window_commands.cpp
    src/main_window_url.cpp
    src/main_window_settings.cpp
    src/http_media_url.cpp
    src/ipc_bridge.hpp
    src/ipc_bridge.cpp
    resources/resource.h
    resources/NoxPlayer.rc
)

target_include_directories(NoxPlayer PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources"
    "${MPV_ROOT}/include"
)

target_compile_definitions(NoxPlayer PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if (MSVC)
    set_property(TARGET NoxPlayer PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_compile_options(NoxPlayer PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4;/permissive-;/utf-8;/EHsc>)
    target_link_options(NoxPlayer PRIVATE "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/resources/app.manifest")
endif()

find_library(MPV_LIBRARY
    NAMES mpv libmpv libmpv-2
    HINTS "${MPV_ROOT}/lib" "${MPV_ROOT}/bin"
)

if (NOT MPV_LIBRARY OR NOT EXISTS "${MPV_ROOT}/include/mpv/client.h"
    OR NOT EXISTS "${MPV_ROOT}/bin/libmpv-2.dll")
    message(FATAL_ERROR "Incomplete libmpv SDK under ${MPV_ROOT}. See third_party/mpv/README.txt.")
endif()
target_link_libraries(NoxPlayer PRIVATE "${MPV_LIBRARY}")

target_link_libraries(NoxPlayer PRIVATE
    uuid
    d3d11
    dxgi
    d2d1
    dwrite
    dcomp
    dwmapi
    nox_thumbnails
    Threads::Threads
    runtimeobject
    shell32
    comdlg32
    ole32
    shlwapi
    advapi32
    user32
    gdi32
)

add_custom_command(TARGET NoxPlayer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/mpv.conf"
        "$<TARGET_FILE_DIR:NoxPlayer>/mpv.conf"
)

if (EXISTS "${MPV_ROOT}/bin/libmpv-2.dll")
    add_custom_command(TARGET NoxPlayer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${MPV_ROOT}/bin/libmpv-2.dll"
            "$<TARGET_FILE_DIR:NoxPlayer>/libmpv-2.dll"
    )
endif()

if (EXISTS "${MPV_ROOT}/bin/vulkan-1.dll")
    add_custom_command(TARGET NoxPlayer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${MPV_ROOT}/bin/vulkan-1.dll"
            "$<TARGET_FILE_DIR:NoxPlayer>/vulkan-1.dll"
    )
endif()

if (EXISTS "${MPV_ROOT}/bin/ffmpeg.exe")
    add_custom_command(TARGET NoxPlayer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${MPV_ROOT}/bin/ffmpeg.exe"
            "$<TARGET_FILE_DIR:NoxPlayer>/ffmpeg.exe"
    )
endif()
