#include "../KeyboardState.h"
#include <cassert>
#include <limits>

int main()
{
    using namespace keyboard;
    const auto down = transition(0, true, true);
    assert(held(down) && presses(down) == 1);
    assert(transition(down, true, true) == down);  // OS key repeat
    const auto up = transition(down, false, true);
    assert(!held(up) && presses(up) == 1);  // Tap survived both events
    assert(transition(up, false, true) == up);
    assert(presses(transition(up, true, true)) == 2);
    assert(transition(transition(0, true, false), false, false) == 0);
    const auto wrapped = transition(std::numeric_limits<std::uint32_t>::max() - 1, true, true);
    assert(held(wrapped) && presses(wrapped) == 0);
}
