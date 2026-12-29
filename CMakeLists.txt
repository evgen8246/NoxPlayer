cmake_minimum_required(VERSION 3.24)
project(NoxPlayer VERSION 1.6.20 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/W4;/permissive-;/utf-8;/EHsc>")
    if (CMAKE_GENERATOR MATCHES "Visual Studio")
        add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/MP>") # Files of one target in parallel.
    endif()
    add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

find_package(Threads REQUIRED)
add_library(nox_core STATIC
    src/http_media_url.cpp
    src/hud_layout.cpp
    src/timeline_layout.cpp
    src/popup_layout.cpp
    src/json_text.cpp
    src/launch_inputs.cpp
    src/media_import.cpp
    src/media_inputs.cpp
    src/media_request.cpp
    src/quality.cpp
    src/log_redaction.cpp
    src/hls_manifest.cpp
    src/playback_format.cpp
    src/player_settings.cpp
    src/playlist_import.cpp
    src/playback_queue.cpp
    src/playlist_model.cpp
    src/thumb_cache.cpp
)
target_include_directories(nox_core PUBLIC src)
target_link_libraries(nox_core PUBLIC Threads::Threads)

include(CTest)
if (BUILD_TESTING)
    function(nox_test name source)
        add_executable(${name}-test tests/${source}.cpp)
        target_link_libraries(${name}-test PRIVATE nox_core)
        add_test(NAME ${name} COMMAND ${name}-test)
    endfunction()
    nox_test(quality quality)
    nox_test(log-redaction log_redaction)
    nox_test(playlist playlist)
    nox_test(hud-layout hud_layout)
    nox_test(hud-animation hud_animation)
    nox_test(timeline-layout timeline_layout)
    nox_test(volume-popover volume_popover)
    nox_test(popup-content popup_content)
    nox_test(overlay-frame overlay_frame)
    nox_test(json-text json_text)
    nox_test(media-request media_request)
    nox_test(launch-inputs launch_inputs)
    nox_test(scrub scrub_throttle)
    nox_test(http-media-url http_media_url)
    nox_test(settings settings)
    nox_test(window-geometry window_geometry)
    nox_test(playback playback)
    nox_test(thumbnail-cache thumbnail_cache)

    find_program(NODE_EXECUTABLE node)
    if (NODE_EXECUTABLE)
        add_test(NAME extension-background
            COMMAND "${NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/extension_background.test.js")
    endif()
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
find_library(MPV_LIBRARY
    NAMES mpv libmpv libmpv-2
    HINTS "${MPV_ROOT}/lib" "${MPV_ROOT}/bin"
)
if (NOT MPV_LIBRARY OR NOT EXISTS "${MPV_ROOT}/include/mpv/client.h"
    OR NOT EXISTS "${MPV_ROOT}/bin/libmpv-2.dll")
    message(FATAL_ERROR "Incomplete libmpv SDK under ${MPV_ROOT}. See third_party/mpv/README.txt.")
endif()

# The DLL loads on first use, so the window appears without waiting for it.
add_library(nox_mpv INTERFACE)
target_include_directories(nox_mpv INTERFACE "${MPV_ROOT}/include")
target_link_libraries(nox_mpv INTERFACE "${MPV_LIBRARY}" delayimp)
target_link_options(nox_mpv INTERFACE "/DELAYLOAD:libmpv-2.dll")

add_library(nox_platform STATIC src/win_util.cpp src/single_instance.cpp)
target_include_directories(nox_platform PUBLIC src)
target_link_libraries(nox_platform PUBLIC nox_core user32)

add_library(nox_thumbnails STATIC src/home_frame_loader.cpp src/thumb_generator.cpp src/thumb_decoder.cpp)
target_link_libraries(nox_thumbnails PUBLIC nox_core PRIVATE nox_platform nox_mpv)

add_library(nox_hud STATIC
    src/window_appearance.cpp
    src/overlay_window.cpp
    src/overlay_graphics.cpp
    src/overlay_draw.cpp
    src/overlay_glass.cpp
    src/backdrop_capture.cpp
    src/overlay_home.cpp
    src/overlay_menus.cpp
    src/overlay_input.cpp
)
target_include_directories(nox_hud PRIVATE resources)
target_link_libraries(nox_hud PUBLIC nox_core PRIVATE
    nox_thumbnails nox_platform
    d3d11 dxgi d2d1 dwrite dcomp dxguid gdiplus dwmapi uxtheme comctl32
    runtimeobject shell32 ole32 uuid user32 gdi32
)

if (BUILD_TESTING)
    add_executable(overlay-input-test tests/overlay_input.cpp)
    target_link_libraries(overlay-input-test PRIVATE nox_hud)
    add_test(NAME overlay-input COMMAND overlay-input-test)
    add_executable(backdrop-lifetime-test tests/backdrop_lifetime.cpp)
    target_link_libraries(backdrop-lifetime-test PRIVATE nox_hud d3d11 runtimeobject user32)
    add_test(NAME backdrop-lifetime COMMAND backdrop-lifetime-test)
    set_tests_properties(backdrop-lifetime PROPERTIES SKIP_RETURN_CODE 77)

    add_executable(thumbnails-test tests/thumbnails.cpp)
    target_link_libraries(thumbnails-test PRIVATE nox_thumbnails)

    add_executable(recent-test tests/recent.cpp src/recent.cpp src/app_config.cpp)
    target_link_libraries(recent-test PRIVATE nox_platform shell32 ole32)
    add_test(NAME recent COMMAND recent-test)

    add_executable(single-instance-test tests/single_instance.cpp)
    target_link_libraries(single-instance-test PRIVATE nox_platform)
    add_test(NAME single-instance COMMAND single-instance-test)

    add_executable(ipc-bridge-test tests/ipc_bridge.cpp src/ipc_bridge.cpp)
    target_link_libraries(ipc-bridge-test PRIVATE nox_platform)
    add_test(NAME ipc-bridge COMMAND ipc-bridge-test)
endif()

# Resources take the version from project() above, installer.iss from the EXE.
set(NOX_GENERATED "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(resources/version.h.in "${NOX_GENERATED}/version.h" @ONLY)
configure_file(resources/app.manifest.in "${NOX_GENERATED}/app.manifest" @ONLY)

add_executable(NoxPlayer WIN32
    src/main.cpp
    src/app_config.cpp
    src/taskbar_progress.cpp
    src/smtc_controller.cpp
    src/mpv_engine.cpp
    src/hls_loader.cpp
    src/mpv_startup.cpp
    src/mpv_commands.cpp
    src/mpv_metadata.cpp
    src/mpv_log.cpp
    src/recent.cpp
    src/main_window.cpp
    src/main_window_layout.cpp
    src/window_modes.cpp
    src/main_window_playback.cpp
    src/playback_controller.cpp
    src/main_window_commands.cpp
    src/main_window_url.cpp
    src/main_window_settings.cpp
    src/update_helper.cpp
    src/ipc_bridge.cpp
    src/browser_registration.cpp
    resources/NoxPlayer.rc
)

target_include_directories(NoxPlayer PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources"
    "${NOX_GENERATED}"
)
target_compile_definitions(NoxPlayer PRIVATE NOXPLAYER_VERSION=L"${PROJECT_VERSION}")
target_link_options(NoxPlayer PRIVATE "/MANIFESTINPUT:${NOX_GENERATED}/app.manifest")

target_link_libraries(NoxPlayer PRIVATE
    winhttp
    nox_mpv
    nox_thumbnails
    nox_hud
    nox_platform
    uuid
    dwmapi
    shcore
    uxtheme
    comctl32
    runtimeobject
    shell32
    comdlg32
    ole32
    advapi32
    user32
    gdi32
)

add_custom_command(TARGET NoxPlayer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/mpv.conf"
        "$<TARGET_FILE_DIR:NoxPlayer>/mpv.conf"
)

if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
    add_custom_command(TARGET NoxPlayer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/shaders"
            "$<TARGET_FILE_DIR:NoxPlayer>/shaders"
    )
endif()

foreach(runtime IN ITEMS libmpv-2.dll vulkan-1.dll)
    if (EXISTS "${MPV_ROOT}/bin/${runtime}")
        add_custom_command(TARGET NoxPlayer POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${MPV_ROOT}/bin/${runtime}"
                "$<TARGET_FILE_DIR:NoxPlayer>/${runtime}"
            VERBATIM
        )
    endif()
endforeach()
