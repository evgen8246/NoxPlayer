#ifdef NDEBUG
#undef NDEBUG
#endif

#include "playback_events.hpp"
#include "playback_state.hpp"

#include <cassert>

int main() {
    EndOfFile eof;
    eof.observe(true, false);
    assert(!eof.take_pending());
    eof.observe(true, true);
    eof.observe(true, true);
    assert(eof.take_pending());
    eof.observe(true, true);
    assert(!eof.take_pending());
    eof.observe(false, true);
    eof.observe(true, true);
    eof.observe(false, true);
    assert(!eof.take_pending());
    eof.observe(true, true);
    assert(eof.take_pending());
    eof.observe(false, true);
    eof.observe(true, true);
    eof = {};
    assert(!eof.take_pending());

    BufferingNotice notice;
    assert(!notice.update(false, 50));
    assert(notice.update(true, -10) == 0);
    assert(!notice.update(true, 0));
    assert(notice.update(true, 1000) == 100);
    assert(!notice.update(false, 100));
    assert(notice.update(true, 100) == 100);

    PlaybackState state;
    assert(state.position_fraction() == 0);
    state.duration = 20;
    state.time_pos = 10;
    assert(state.position_fraction() == 0.5);
    state.time_pos = 21;
    assert(state.position_fraction() == 1);
    state.time_pos = -1;
    assert(state.position_fraction() == 0);
}
