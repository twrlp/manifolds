#ifndef MANIFOLDS_LEDS_H_
#define MANIFOLDS_LEDS_H_

#include "daisy_seed.h"

namespace manifolds
{

enum LedIndex
{
    LED_TRIG,
    LED_CHOKE,
    LED_VOICES,
    LED_COUNT
};

class Leds
{
  public:
    Leds() {}
    ~Leds() {}

    void Init();
    void SetColor(LedIndex led, bool r, bool g, bool b);
    void SetOff(LedIndex led);
    void SetAll(bool r, bool g, bool b);
    void AllOff();

  private:
    daisy::GPIO pins_[LED_COUNT][3]; // [led][r,g,b]
};

} // namespace manifolds

#endif // MANIFOLDS_LEDS_H_
