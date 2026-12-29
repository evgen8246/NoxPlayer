#ifdef NDEBUG
#undef NDEBUG
#endif
#include "window_geometry.hpp"
#include <cassert>

int main() {
    auto b = fit_window_bounds({20, 30, 480, 320}, {0, 0, 1920, 1040}, 144);
    assert(b.width == 1200 && b.height == 750 && b.x == 20 && b.y == 30);
    b = fit_window_bounds({9000, -9000, 8000, 5000}, {-1600, 0, 1600, 900}, 96);
    assert(b.x == -1600 && b.y == 0 && b.width == 1600 && b.height == 900);
    b = fit_window_bounds({0, 0, 480, 320}, {0, 0, 640, 400}, 192);
    assert(b.width == 640 && b.height == 400);
    b = fit_window_bounds({1800, 1000, 1000, 600}, {0, 0, 1920, 1040}, 96);
    assert(b.x == 920 && b.y == 440);
}
