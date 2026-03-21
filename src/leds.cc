#include "leds.h"

using namespace daisy;
using namespace daisy::seed;

namespace manifolds
{

// Pin assignments: [led][R, G, B]
// Common-anode: LOW = on, HIGH = off
static const Pin led_pins[LED_COUNT][3] = {
    {D2,  D1,  D0},   // Trig:   R=D2, G=D1, B=D0
    {D6,  D5,  D4},   // Choke:  R=D6, G=D5, B=D4
    {D10, D9,  D8},   // Voices: R=D10, G=D9, B=D8
};

void Leds::Init()
{
    for(int i = 0; i < LED_COUNT; i++)
    {
        for(int c = 0; c < 3; c++)
        {
            pins_[i][c].Init(led_pins[i][c], GPIO::Mode::OUTPUT);
            pins_[i][c].Write(true); // HIGH = off (common-anode)
        }
    }
}

void Leds::SetColor(LedIndex led, bool r, bool g, bool b)
{
    // Common-anode: invert logic (true = on → write false)
    pins_[led][0].Write(!r);
    pins_[led][1].Write(!g);
    pins_[led][2].Write(!b);
}

void Leds::SetOff(LedIndex led)
{
    SetColor(led, false, false, false);
}

void Leds::SetAll(bool r, bool g, bool b)
{
    for(int i = 0; i < LED_COUNT; i++)
    {
        SetColor((LedIndex)i, r, g, b);
    }
}

void Leds::AllOff()
{
    SetAll(false, false, false);
}

} // namespace manifolds
