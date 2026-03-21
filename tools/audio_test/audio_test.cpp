// Audio Input Test Tool for Qu-bit Surface
//
// Tests the audio input hardware mod (voltage divider on Choke Gate jack)
// and the D14 digital sensing pin.
//
// Audio routing:
//   Codec L in → L out (with 2x gain for voltage divider)
//   Codec R in → R out (with 2x gain)
//
// LED feedback:
//   Trig LED:   Left input level + clipping
//     off=silence, blue=low, green=medium, red=hot, WHITE=CLIPPING
//   Choke LED:  Right input level + clipping (same color scheme)
//   Voices LED: D14 (Choke Gate) digital activity
//     off=no transitions, green flash=individual edge, blue=sustained audio detected
//
// Clipping detection: any raw sample at ±0.98f or beyond (before gain) triggers
// a white flash that persists for 500ms so it's clearly visible even for brief clips.
//
// On startup all LEDs flash white briefly, then the test begins.
// Plug audio into the modded Choke Gate jack and check:
//   1. Trig LED should light up (L channel has signal)
//   2. Choke LED may or may not (depends on codec R channel wiring)
//   3. Voices LED should go blue when audio is present (D14 toggling)

#include "daisy_seed.h"

using namespace daisy;
using namespace daisy::seed;

DaisySeed hw;

struct LedPins { GPIO r, g, b; };
LedPins led_trig, led_choke, led_voices;

GPIO gate_d14;
bool     d14_prev        = true;
int      d14_transitions = 0;
int      d14_blocks      = 0;
bool     d14_active      = false;
uint32_t d14_flash_time  = 0;

float level_l = 0.0f;
float level_r = 0.0f;

// Clipping detection: raw sample magnitude >= this threshold (before gain)
const float kClipThreshold = 0.98f;
const uint32_t kClipHoldMs = 500; // hold white LED for visibility
uint32_t clip_l_time = 0;
uint32_t clip_r_time = 0;
float peak_l = 0.0f; // track peak raw value for reference
float peak_r = 0.0f;

const float kInputGain = 2.0f;

void SetLed(LedPins& led, bool r, bool g, bool b)
{
    led.r.Write(!r);
    led.g.Write(!g);
    led.b.Write(!b);
}

void InitLed(LedPins& led, Pin rp, Pin gp, Pin bp)
{
    led.r.Init(rp, GPIO::Mode::OUTPUT);
    led.g.Init(gp, GPIO::Mode::OUTPUT);
    led.b.Init(bp, GPIO::Mode::OUTPUT);
    SetLed(led, false, false, false);
}

void SetLevelLed(LedPins& led, float level, uint32_t clip_time)
{
    uint32_t now = System::GetNow();
    if((now - clip_time) < kClipHoldMs)
        SetLed(led, true, true, true);      // WHITE: clipping!
    else if(level > 0.1f)
        SetLed(led, true, false, false);    // Red: hot
    else if(level > 0.01f)
        SetLed(led, false, true, false);    // Green: medium
    else if(level > 0.0005f)
        SetLed(led, false, false, true);    // Blue: low signal
    else
        SetLed(led, false, false, false);   // Off: silence
}

void AudioCallback(AudioHandle::InputBuffer  in,
                   AudioHandle::OutputBuffer out,
                   size_t                    size)
{
    for(size_t i = 0; i < size; i++)
    {
        float raw_l = in[0][i];
        float raw_r = in[1][i];

        // Clip detection on raw (pre-gain) samples
        float abs_l = raw_l > 0.0f ? raw_l : -raw_l;
        float abs_r = raw_r > 0.0f ? raw_r : -raw_r;
        if(abs_l > peak_l) peak_l = abs_l;
        if(abs_r > peak_r) peak_r = abs_r;
        if(abs_l >= kClipThreshold) clip_l_time = System::GetNow();
        if(abs_r >= kClipThreshold) clip_r_time = System::GetNow();

        float l = raw_l * kInputGain;
        float r = raw_r * kInputGain;
        out[0][i] = l;
        out[1][i] = r;

        // Envelope follower for level metering
        float err_l = l * l - level_l;
        level_l += err_l * (err_l > 0.0f ? 0.1f : 0.0001f);

        float err_r = r * r - level_r;
        level_r += err_r * (err_r > 0.0f ? 0.1f : 0.0001f);
    }

    // D14 transition counting (once per audio block)
    bool d14_now = gate_d14.Read();
    if(d14_now != d14_prev)
    {
        d14_transitions++;
        d14_flash_time = System::GetNow();
    }
    d14_prev = d14_now;

    d14_blocks++;
    if(d14_blocks >= 64)
    {
        d14_active = (d14_transitions > 4);
        d14_transitions = 0;
        d14_blocks = 0;
    }

    // Update level LEDs (clip indicator overrides level color)
    SetLevelLed(led_trig, level_l, clip_l_time);
    SetLevelLed(led_choke, level_r, clip_r_time);

    // D14 activity LED
    uint32_t now = System::GetNow();
    if(d14_active)
        SetLed(led_voices, false, false, true);     // Blue: sustained toggling
    else if((now - d14_flash_time) < 100)
        SetLed(led_voices, false, true, false);      // Green flash: single edge
    else
        SetLed(led_voices, false, false, false);     // Off
}

int main(void)
{
    hw.Init();
    hw.SetAudioBlockSize(48);

    InitLed(led_trig,   D2, D1, D0);
    InitLed(led_choke,  D6, D5, D4);
    InitLed(led_voices, D10, D9, D8);

    gate_d14.Init(D14, GPIO::Mode::INPUT, GPIO::Pull::PULLUP);

    // Startup flash
    SetLed(led_trig,   true, true, true);
    SetLed(led_choke,  true, true, true);
    SetLed(led_voices, true, true, true);
    hw.DelayMs(300);
    SetLed(led_trig,   false, false, false);
    SetLed(led_choke,  false, false, false);
    SetLed(led_voices, false, false, false);

    hw.StartAudio(AudioCallback);

    while(1)
    {
        hw.DelayMs(1);
    }
}
