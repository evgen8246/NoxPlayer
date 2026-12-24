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
    assert(frame.defer_size(720, 480, true));
    assert(frame.defer_dpi(144, true));
    assert(frame.defer_size(620, 450, true));
    assert(frame.geometry_changed());
    assert(frame.finish());

    assert(frame.begin());
    auto next = frame.take_geometry();
    assert(next.width == 620 && next.height == 450 && next.dpi == 144);
    assert(!frame.geometry_changed());
    assert(!frame.finish());

    // Moving the window without changing dimensions must not starve painting.
    assert(frame.begin());
    assert(frame.defer_size(620, 450, false));
    assert(frame.defer_dpi(144, false));
    assert(!frame.geometry_changed());
    assert(!frame.finish());

    // A newer resize outside a frame supersedes an earlier queued resize.
    assert(frame.begin());
    assert(frame.defer_size(800, 600, true));
    assert(frame.finish());
    assert(!frame.defer_size(900, 700, true));
    assert(!frame.geometry_changed());
}
