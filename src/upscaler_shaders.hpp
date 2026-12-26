#pragma once

#include <filesystem>
#include <optional>
#include <vector>

#include "playback_options.hpp"

namespace media {
// One row per entry of kUpscalerPresets, in the order the shaders run.
inline constexpr const wchar_t* kUpscalerShaders[kUpscalerPresets.size()][6] = {
    {},
    {L"Anime4K_Clamp_Highlights.glsl", L"Anime4K_Upscale_CNN_x2_M.glsl"},
    {L"Anime4K_Clamp_Highlights.glsl", L"Anime4K_Restore_CNN_M.glsl", L"Anime4K_Upscale_CNN_x2_M.glsl"},
    {L"Anime4K_Clamp_Highlights.glsl", L"Anime4K_Restore_CNN_VL.glsl", L"Anime4K_Upscale_CNN_x2_VL.glsl"},
    {L"Anime4K_Clamp_Highlights.glsl", L"Anime4K_Restore_CNN_VL.glsl", L"Anime4K_Upscale_CNN_x2_VL.glsl",
     L"Anime4K_AutoDownscalePre_x2.glsl", L"Anime4K_AutoDownscalePre_x4.glsl", L"Anime4K_Upscale_CNN_x2_M.glsl"},
};


inline std::optional<std::vector<std::filesystem::path>> upscaler_shader_paths(
    const std::filesystem::path& directory, int preset) {
    std::vector<std::filesystem::path> paths;
    for (const wchar_t* name : kUpscalerShaders[clamp_upscaler_preset(preset)]) {
        if (!name) break;
        auto path = directory / name;
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error)) return std::nullopt;
        paths.push_back(path);
    }
    return paths;
}
} // namespace media
