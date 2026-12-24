#ifdef NDEBUG
#undef NDEBUG
#endif
#include "overlay_frame.hpp"
#include <cassert>

int main() {
    OverlayFrame frame;
    assert(frame.begin());
    assert(!frame.begin());
    assert(!frame.begin());
    frame.queue_size(720, 480);
    frame.queue_dpi(144);
    frame.queue_size(620, 450);
    assert(frame.geometry_changed());
    assert(frame.finish());

    assert(frame.begin());
    assert(frame.take_dpi() == 144);
    // A resize arriving during DPI application replaces the queued dimensions.
    frame.queue_size(900, 700);
    auto next = frame.take_size();
    assert(next.width == 900 && next.height == 700);
    assert(!frame.geometry_changed());
    assert(frame.finish());

    assert(frame.begin());
    assert(!frame.finish());

    // Returning to the current geometry cancels a stale pending resize.
    frame.queue_size(800, 600);
    frame.queue_dpi(192);
    frame.queue_size(0, 0);
    frame.queue_dpi(0);
    assert(!frame.geometry_changed());
    assert(frame.begin());
    assert(!frame.finish());
}
