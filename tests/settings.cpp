#include "upscaler_shaders.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "player_settings.hpp"
#include "playback_format.hpp"

#include <cassert>
#include <limits>
#include <sstream>

int main() {
    constexpr auto source_file = u8"" __FILE__;
    const auto shader_dir = std::filesystem::path(source_file).parent_path().parent_path() / "shaders";
    const auto shaders = media::upscaler_shader_paths(shader_dir, 4);
    assert(shaders && shaders->size() == 6);
    assert(!media::upscaler_shader_paths(shader_dir / "nonexistent", 4));
    const auto disabled = media::upscaler_shader_paths(shader_dir / "nonexistent", 0);
    assert(disabled && disabled->empty());

    PlayerSettings settings;
    std::istringstream input(
        "win_x=-300\r\nwin_y=52\nwin_w=10\nwin_h=9000\n"
        "  auto_next = false \r\nnetwork_disk_cache=false\nalways_on_top=1\nmaximized=1\n"
        "ram_cache_mb=257\nvolume=202\nspeed=1.27\n"
        "volume=nan\nspeed=inf\nauto_next=oops\nwin_w=800px\nwin_x=99999999999999\n");
    settings.read(input);
    assert(settings.win_x == -300 && settings.win_y == 52);
    assert(settings.win_w == 480 && settings.win_h == 4320);
    assert(!settings.auto_next && settings.always_on_top);
    assert(settings.ram_cache_mb == 512 && settings.volume == 150 && settings.speed == 1.25);
    std::stringstream saved;
    settings.write(saved);
    PlayerSettings loaded;
    loaded.read(saved);
    assert(saved.str().find("maximized") == std::string::npos);
    assert(saved.str().find("network_disk_cache") == std::string::npos);
    std::ostringstream again;
    loaded.write(again);
    assert(again.str() == saved.str());
    assert(loaded.speed == 1.25 && loaded.volume == 150 && !loaded.auto_next);

    for (const auto& preset : kRamCachePresets) {
        assert(&ram_cache_preset(preset.total_mb) == &preset);
        assert(preset.forward_mb() == 3 * preset.backward_mb());
        assert(preset.forward_mb() + preset.backward_mb() == preset.total_mb);
    }
    assert(ram_cache_preset(-5).readahead_seconds == 120);
    assert(ram_cache_preset(65).readahead_seconds == 300);
    assert(ram_cache_preset(5000).forward_mb() == 768);
    assert(ram_cache_preset(512).readahead_seconds == 600);
    assert(clamp_volume(-1) == 0 && clamp_zoom(3) == 2);
    for (const int percent : {75, 100, 125, 150, 200}) {
        assert(zoom_percent(zoom_from_percent(percent)) == percent);
    }
    assert(std::abs(zoom_from_percent(150) - std::log2(1.5)) < 1e-9);
    assert(zoom_from_percent(0) == 0 && zoom_percent(2) == 400);
    assert(clamp_playback_speed(std::numeric_limits<double>::quiet_NaN()) == 1);
    assert(format_speed_chip(1.25) == L"1,25×");
    assert(format_media_time(3601.9) == L"1:00:01");
    assert(format_remaining_time(20, 10) == L"−0:00");
    assert(format_seek_osd(-5, 3, 10) == L"−5 сек · 0:00");
}
