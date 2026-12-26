//----------------------------------------------------------------------------------------------------------------------
// The fonts for $EMOJI
//----------------------------------------------------------------------------------------------------------------------

#pragma once

#include <cstdint>
#include <span>

namespace Emoji {
    std::span<const uint8_t> GetColorFont();
    std::span<const uint8_t> GetTextFont();
} // namespace Emoji
