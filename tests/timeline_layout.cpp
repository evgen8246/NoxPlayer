#ifdef NDEBUG
#undef NDEBUG
#endif
#include "timeline_layout.hpp"

#include <cassert>

int main() {
    const UiRect capsule{100, 400, 600, 450};
    const auto normal = compute_timeline_layout(capsule, false, 3599, 0);
    assert(normal.show_times && normal.track.left == 172 && normal.track.right == 522);
    assert(normal.contains(164, 406) && !normal.contains(163, 406));
    assert(!normal.contains(200, 445));
    assert(normal.fraction_at(164) == 0 && normal.fraction_at(530) == 1);
    assert(normal.x_at(-1) == 172 && normal.x_at(2) == 522);
    assert(normal.fraction_at(normal.x_at(0.75)) == 0.75);
    const auto hours = compute_timeline_layout(capsule, false, 3600, 1);
    assert(hours.track.left == 192 && hours.track.right == 502);
    assert(hours.track.bottom - hours.track.top == 8);
    const auto pip = compute_timeline_layout(capsule, true, 3600, 0);
    assert(!pip.show_times && pip.track.left == 114 && pip.track.right == 586);
    const auto empty = compute_timeline_layout({0, 0, 30, 50}, false, 0, 0);
    assert(!empty.contains(0, 25) && empty.fraction_at(12) == 0);

    const auto label = compute_timeline_preview(800, 400, 0, 88, std::nullopt);
    assert(label.card.left == 12 && label.card.bottom == 388 && label.text_x == 12);
    const auto wide = compute_timeline_preview(800, 400, 800, 88, 16.f / 9.f);
    assert(wide.card.right == 788 && wide.image.right == 782);
    assert(wide.image.bottom - wide.image.top == 108 && wide.image.bottom < wide.text_y);
    const auto portrait = compute_timeline_preview(800, 400, 400, 340, 0.5f);
    assert(portrait.image.bottom - portrait.image.top == 160);
    assert(portrait.text_x == 230 && portrait.image.left == 304);
}
