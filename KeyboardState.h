#pragma once

#include <cstdint>

namespace keyboard {
constexpr bool held(std::uint32_t state) { return (state & 1u) != 0; }
constexpr std::uint32_t presses(std::uint32_t state) { return state >> 1; }

// Raw Input has one writer. Keep the held bit and count in one snapshot.
constexpr std::uint32_t transition(std::uint32_t state, bool down, bool displayed)
{
    if (!down) return state & ~1u;
    if (held(state)) return state;
    return state + (displayed ? 3u : 1u);
}
}
