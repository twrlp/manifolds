// pin_scanner.cpp — Qu-bit Surface GPIO discovery tool
//
// Scans all ADC pins + candidate digital GPIO pins and streams values over
// USB serial so you can map physical controls to Seed2 DFM pins.
//
// Usage:
//   1. Flash to Surface, connect USB
//   2. screen /dev/tty.usbmodem* 115200
//   3. Turn each knob / press each button slowly, watch what moves
//
// ADC values: 0-999. '*' = moved >1% since last frame.
// GPIO values: H/L. '*' = changed since last frame.

#include "daisy_seed.h"

using namespace daisy;
using namespace seed;

DaisySeed hw;

// --- ADC pins ---
// A7 (PA5) and A8 (PA4) are DAC-capable but we haven't init'd the DAC,
// so they're safe to read as ADC. Include them both.
static const Pin kAdcPins[] = {
    A0,   // D15, PC0
    A1,   // D16, PA3
    A2,   // D17, PB1
    A3,   // D18, PA7
    A4,   // D19, PA6
    A5,   // D20, PC1
    A6,   // D21, PC4
    A7,   // D22, PA5  (DAC2 — included anyway, no DAC init)
    A8,   // D23, PA4  (DAC1 — included anyway, no DAC init)
    A9,   // D24, PA1
    A10,  // D25, PA0
    A11,  // D28, PA2
    A12,  // D31, PC2  (Seed2 DFM only)
    A13,  // D32, PC3  (Seed2 DFM only)
};
static constexpr int kNumAdc = sizeof(kAdcPins) / sizeof(kAdcPins[0]);

// --- GPIO pins to scan for buttons ---
// Cast a wide net — includes SDMMC/I2C/SAI pins since we don't use those
// peripherals here. USB pins (D29/D30) excluded as they're actively in use.
static const Pin kGpioPins[] = {
    D0,   // PB12
    D1,   // PC11
    D2,   // PC10
    D3,   // PC9
    D4,   // PC8
    D5,   // PD2
    D6,   // PC12
    D7,   // PG10
    D8,   // PG11
    D9,   // PB4
    D10,  // PB5
    D11,  // PB8  (I2C1_SCL)
    D12,  // PB9  (I2C1_SDA)
    D13,  // PB6
    D14,  // PB7
    D26,  // PD11 (SAI2_SD_A)
    D27,  // PG9  (SAI2_FS_B)
};
static constexpr int kNumGpio = sizeof(kGpioPins) / sizeof(kGpioPins[0]);
static const char* kGpioNames[] = {
    "D0 ","D1 ","D2 ","D3 ","D4 ","D5 ","D6 ",
    "D7 ","D8 ","D9 ","D10","D11","D12","D13","D14","D26","D27",
};

static constexpr float kAdcThreshold = 0.01f;

int main(void)
{
    hw.Configure();
    hw.Init();
    hw.StartLog(false);

    // Start audio passthrough to bring the codec online and establish VCOM.
    // Without this the PCM3060's VCOM (1.65V analog mid-rail) may not be up,
    // which would break the op-amp level shifter on the carrier board.
    hw.StartAudio([](AudioHandle::InputBuffer  in,
                     AudioHandle::OutputBuffer out,
                     size_t                    size) {
        for(size_t i = 0; i < size; i++)
        {
            out[0][i] = in[0][i];
            out[1][i] = in[1][i];
        }
    });

    // Init ADC
    AdcChannelConfig adc_cfg[kNumAdc];
    for(int i = 0; i < kNumAdc; i++)
        adc_cfg[i].InitSingle(kAdcPins[i]);
    hw.adc.Init(adc_cfg, kNumAdc);
    hw.adc.Start();

    // Init GPIO as inputs with pullup (buttons typically pull to ground)
    GPIO gpio[kNumGpio];
    for(int i = 0; i < kNumGpio; i++)
        gpio[i].Init(kGpioPins[i], GPIO::Mode::INPUT, GPIO::Pull::PULLUP);

    hw.PrintLine("=== Surface Pin Scanner ===");
    hw.PrintLine("ADC: 0-999, * = moved >1%%");
    hw.PrintLine("GPIO: H/L, * = changed (buttons pull LOW when pressed)");
    hw.PrintLine("---");

    float last_adc[kNumAdc] = {};
    for(int i = 0; i < kNumAdc; i++)
        last_adc[i] = hw.adc.GetFloat(i);

    bool last_gpio[kNumGpio] = {};
    for(int i = 0; i < kNumGpio; i++)
        last_gpio[i] = gpio[i].Read();

    while(1)
    {
        System::Delay(100);

        // --- ADC ---
        int  val[kNumAdc];
        bool adc_active[kNumAdc];
        for(int i = 0; i < kNumAdc; i++)
        {
            float f       = hw.adc.GetFloat(i);
            adc_active[i] = fabsf(f - last_adc[i]) > kAdcThreshold;
            last_adc[i]   = f;
            val[i]        = (int)(f * 999.f + 0.5f);
            val[i]        = val[i] > 999 ? 999 : val[i] < 0 ? 0 : val[i];
        }

        hw.PrintLine(
            "A0:%03d%c A1:%03d%c A2:%03d%c A3:%03d%c A4:%03d%c A5:%03d%c A6:%03d%c",
            val[0], adc_active[0] ? '*' : ' ',
            val[1], adc_active[1] ? '*' : ' ',
            val[2], adc_active[2] ? '*' : ' ',
            val[3], adc_active[3] ? '*' : ' ',
            val[4], adc_active[4] ? '*' : ' ',
            val[5], adc_active[5] ? '*' : ' ',
            val[6], adc_active[6] ? '*' : ' ');

        hw.PrintLine(
            "A7:%03d%c A8:%03d%c A9:%03d%c A10:%03d%c A11:%03d%c A12:%03d%c A13:%03d%c",
            val[7],  adc_active[7]  ? '*' : ' ',
            val[8],  adc_active[8]  ? '*' : ' ',
            val[9],  adc_active[9]  ? '*' : ' ',
            val[10], adc_active[10] ? '*' : ' ',
            val[11], adc_active[11] ? '*' : ' ',
            val[12], adc_active[12] ? '*' : ' ',
            val[13], adc_active[13] ? '*' : ' ');

        // --- GPIO ---
        bool state[kNumGpio];
        bool changed[kNumGpio];
        for(int i = 0; i < kNumGpio; i++)
        {
            state[i]     = gpio[i].Read();
            changed[i]   = state[i] != last_gpio[i];
            last_gpio[i] = state[i];
        }
        hw.Print("DIG1: ");
        for(int i = 0; i < 9; i++)
            hw.Print("%s:%c%c ", kGpioNames[i], state[i] ? 'H' : 'L', changed[i] ? '*' : ' ');
        hw.PrintLine("");
        hw.Print("DIG2: ");
        for(int i = 9; i < kNumGpio; i++)
            hw.Print("%s:%c%c ", kGpioNames[i], state[i] ? 'H' : 'L', changed[i] ? '*' : ' ');
        hw.PrintLine("");
    }
}
