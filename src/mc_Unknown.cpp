#include "mc_Unknown.h"

namespace mc {
    
bool UnkValueIsValid(u32 value) {
    return value < 0x400;
}

} // namespace mc