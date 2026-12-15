#pragma once
#include "Fixtures/Generics/Strip.h"

namespace Fixtures
{
    // Bobi's WS2815 strips (89 and 120 LEDs); the
    // count comes from the stored record: engine.addFixture<BobiStrip<>>(120, "Bobi").
    template <uint8_t Pin = 5>
    using BobiStrip = Strip<"BobiStrip", Drivers::Ws2815, Pin>;
}
