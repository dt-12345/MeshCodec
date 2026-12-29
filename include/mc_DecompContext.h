#pragma once

#include "mc_Types.h"
#include "mc_BitStream.h"

namespace mc {

struct DecompContext {
    BitStreamReader bitStream0; // used for generic metadata and x component of three component metadata decoding
    BitStreamReader bitStream1; // used for y component of three component metadata decoding
    BitStreamReader bitStream2; // used for z component of three component metadata decoding
    const u8* currentPos;
    u64 _50;
};

} // namespace mc