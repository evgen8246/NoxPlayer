cmake_minimum_required(VERSION 3.24)
project(MiniPlayer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(MPV_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mpv" CACHE PATH "Path to libmpv SDK")

add_executable(MiniPlayer WIN32
    src/main.cpp
    src/app_config.hpp
    src/app_config.cpp
    src/win_util.hpp
    src/win_util.cpp
    src/playlist_model.hpp
    src/playlist_model.cpp
    src/media_inputs.cpp
    src/media_inputs.hpp
    src/taskbar_progress.hpp
    src/taskbar_progress.cpp
    src/smtc_controller.hpp
    src/smtc_controller.cpp
    src/thumb_cache.hpp
    src/thumb_cache.cpp
    src/thumb_generator.hpp
    src/thumb_generator.cpp
    src/mpv_engine.hpp
    src/mpv_engine.cpp
    src/overlay_window.hpp
    src/overlay_window.cpp
    src/main_window.hpp
    src/main_window.cpp
    resources/resource.h
    resources/MiniPlayer.rc
    resources/app.manifest
)

target_include_directories(MiniPlayer PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources"
    "${MPV_ROOT}/include"
)

target_compile_definitions(MiniPlayer PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if (MSVC)
    target_compile_options(MiniPlayer PRIVATE /W4 /permissive- /utf-8 /EHsc)
endif()

find_library(MPV_LIBRARY
    NAMES mpv libmpv libmpv-2
    HINTS "${MPV_ROOT}/lib" "${MPV_ROOT}/bin"
)

if (NOT MPV_LIBRARY)
    message(WARNING "libmpv import library not found under ${MPV_ROOT}/lib. Place mpv.lib there before linking.")
else()
    target_link_libraries(MiniPlayer PRIVATE "${MPV_LIBRARY}")
endif()

target_link_libraries(MiniPlayer PRIVATE
    d3d11
    dxgi
    d2d1
    dwrite
    dcomp
    dwmapi
    windowscodecs
    runtimeobject
    shell32
    comdlg32
    ole32
    shlwapi
    user32
    gdi32
)

add_custom_command(TARGET MiniPlayer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/mpv.conf"
        "$<TARGET_FILE_DIR:MiniPlayer>/mpv.conf"
)

if (EXISTS "${MPV_ROOT}/bin/libmpv-2.dll")
    add_custom_command(TARGET MiniPlayer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${MPV_ROOT}/bin/libmpv-2.dll"
            "$<TARGET_FILE_DIR:MiniPlayer>/libmpv-2.dll"
    )
endif()

if (EXISTS "${MPV_ROOT}/bin/ffmpeg.exe")
    add_custom_command(TARGET MiniPlayer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${MPV_ROOT}/bin/ffmpeg.exe"
            "$<TARGET_FILE_DIR:MiniPlayer>/ffmpeg.exe"
    )
endif()
