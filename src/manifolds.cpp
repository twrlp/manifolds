// Manifolds — Mutable Instruments Rings port for Qu-bit Surface
// Based on Torus (Daisy Patch SM port)
// Hardware: Daisy Seed2 DFM on Surface carrier board
//
// Architecture (follows Rings):
//   Audio callback (highest priority): DSP only
//   TIM5 callback (1kHz, low priority): UI polling (buttons, gates, LEDs)
//   Main loop: flash saves, serial logging

#include "dsp/part.h"
#include "dsp/strummer.h"
#include "dsp/string_synth_part.h"
#include "cv_scaler.h"
#include "storage.h"
#include "calibrate.h"
#include "ui.h"
#include "daisy_seed.h"
#include "per/tim.h"

using namespace daisy;
using namespace daisy::seed;
using namespace torus;
using namespace manifolds;

DaisySeed hw;

uint16_t reverb_buffer[32768];

manifolds::Calibrate                   calibration;
manifolds::CvScaler                    cv_scaler;
manifolds::Ui                          ui;
Part                                   part;
StringSynthPart                        string_synth;
Strummer                               strummer;
PersistentStorage<manifolds::Settings> storage(hw.qspi);
manifolds::Settings                    default_settings{
    0.f,    // offset
    1.f,    // scale
    true,   // strum_normalized (internal auto-strum)
    true,   // note_normalized (no V/OCT assumed — matches Rings power-on default)
    true,   // exciter_normalized (internal exciter)
    false,  // easter_egg_on
    0,      // model_mode
    0,      // poly_mode
    0,      // egg_mode
};

TimerHandle ui_timer;

float input[kMaxBlockSize];
float output[kMaxBlockSize];
float aux[kMaxBlockSize];

// Compensate for the voltage divider (82k+18k) on the audio input hardware mod.
// Divider ratio is 0.18, so ±5V eurorack → ±0.9V at codec (±1.8V full-scale).
// Signal arrives at ~50% of codec full-scale; multiply by 2 to restore expected level.
const float kInputGain          = 2.0f;
const float kNoiseGateThreshold = 0.00003f;
float       in_level            = 0.0f;

// Debug snapshots — written by ISRs, read+printed by main loop only
volatile uint32_t dbg_audio_blocks = 0;
volatile int      dbg_model        = 0;
volatile int      dbg_poly         = 0;
volatile bool     dbg_strum        = false;
volatile uint32_t dbg_strum_count  = 0;
volatile bool     dbg_gate_trig    = false;
volatile bool     dbg_d14_active   = false;
volatile bool     dbg_easter_egg   = false;
volatile bool     dbg_int_strum    = false;
volatile bool     dbg_int_note     = false;
volatile bool     dbg_int_exciter  = false;
volatile bool     dbg_exc_setting  = false;
volatile float    dbg_voct         = 0.0f;
volatile float    dbg_tonic        = 0.0f;
volatile float    dbg_structure    = 0.0f;
volatile float    dbg_brightness   = 0.0f;
volatile float    dbg_damping      = 0.0f;
volatile float    dbg_position     = 0.0f;
volatile float    dbg_peak_out     = 0.0f;
volatile float    dbg_peak_aux     = 0.0f;
volatile float    dbg_peak_in      = 0.0f;
volatile int      dbg_samplerate   = 0;

// 1kHz timer callback — UI polling (buttons, gates, LEDs)
// Lower priority than audio DMA — cannot preempt AudioCallback.
void UiTimerCallback(void* data)
{
    manifolds::Settings& settings = storage.GetSettings();
    ui.Poll(settings, part, string_synth, calibration);
}

// Audio callback — DSP only, no UI, no flash writes
void AudioCallback(AudioHandle::InputBuffer  in,
                   AudioHandle::OutputBuffer out,
                   size_t                    size)
{
    manifolds::Settings& settings = storage.GetSettings();
    PerformanceState     performance_state = {};
    Patch                patch = {};

    // 1. Read ADCs, fill Patch + PerformanceState
    cv_scaler.Read(&patch, &performance_state, &calibration.cal,
                   ui.internal_note);

    // 2. Apply UI state (set by timer ISR)
    performance_state.strum            = ui.strum_fired;
    performance_state.internal_strum   = ui.internal_strum;
    performance_state.internal_note    = ui.internal_note;
    performance_state.internal_exciter = ui.internal_exciter;
    ui.strum_fired = false;  // consume the strum

    // 3. Read audio input + run DSP
    if(settings.easter_egg_on)
    {
        for(size_t i = 0; i < size; ++i)
        {
            input[i] = in[0][i] * kInputGain;
        }
        strummer.Process(NULL, size, &performance_state);
        string_synth.Process(
            performance_state, patch, input, output, aux, size);
    }
    else
    {
        // Apply noise gate
        for(size_t i = 0; i < size; i++)
        {
            float in_sample = in[0][i] * kInputGain;
            float error, gain;
            error = in_sample * in_sample - in_level;
            in_level += error * (error > 0.0f ? 0.1f : 0.0001f);
            gain     = in_level <= kNoiseGateThreshold
                           ? (1.0f / kNoiseGateThreshold) * in_level
                           : 1.0f;
            input[i] = gain * in_sample;
        }

        strummer.Process(input, size, &performance_state);
        part.Process(performance_state, patch, input, output, aux, size);
    }

    // 4. Output: left = odd, right = even
    for(size_t i = 0; i < size; i++)
    {
        out[0][i] = output[i];
        out[1][i] = aux[i];
    }

    // 5. Snapshot debug state (~10ns, never blocks)
    dbg_audio_blocks++;
    dbg_model       = settings.model_mode;
    dbg_poly        = settings.poly_mode;
    dbg_strum       = performance_state.strum;
    if(performance_state.strum) dbg_strum_count++;
    dbg_easter_egg  = settings.easter_egg_on;
    dbg_int_strum   = performance_state.internal_strum;
    dbg_int_note    = performance_state.internal_note;
    dbg_int_exciter = performance_state.internal_exciter;
    dbg_voct        = performance_state.note;
    dbg_tonic       = performance_state.tonic;
    dbg_gate_trig   = ui.strum_fired;
    dbg_exc_setting = settings.exciter_normalized;
    dbg_d14_active  = !ui.internal_exciter && settings.exciter_normalized;
    dbg_structure   = patch.structure;
    dbg_brightness  = patch.brightness;
    dbg_damping     = patch.damping;
    dbg_position    = patch.position;

    // Track peak output amplitude (reset by main loop after printing)
    for(size_t i = 0; i < size; i++)
    {
        float abs_out = output[i] > 0.0f ? output[i] : -output[i];
        float abs_aux = aux[i] > 0.0f ? aux[i] : -aux[i];
        float abs_in  = input[i] > 0.0f ? input[i] : -input[i];
        if(abs_out > dbg_peak_out) dbg_peak_out = abs_out;
        if(abs_aux > dbg_peak_aux) dbg_peak_aux = abs_aux;
        if(abs_in > dbg_peak_in)   dbg_peak_in = abs_in;
    }
}

int main(void)
{
    // 1. Init hardware
    hw.Init();
    hw.SetAudioBlockSize(kMaxBlockSize);
    float samplerate = hw.AudioSampleRate();
    float blocksize  = hw.AudioBlockSize();

    // 2. Init lookup tables
    InitResources();

    // 3. Configure 11 ADC channels
    AdcChannelConfig adc_cfg[manifolds::ADC_CHANNEL_COUNT];
    adc_cfg[0].InitSingle(A0);    // Model knob
    adc_cfg[1].InitSingle(A1);    // Tone knob
    adc_cfg[2].InitSingle(A2);    // Strike CV
    adc_cfg[3].InitSingle(A3);    // Decay knob
    adc_cfg[4].InitSingle(A4);    // V/OCT CV
    adc_cfg[5].InitSingle(A5);    // Model CV
    adc_cfg[6].InitSingle(A6);    // Decay CV
    adc_cfg[7].InitSingle(A7);    // Strike knob
    adc_cfg[8].InitSingle(A8);    // Freq Fine knob
    adc_cfg[9].InitSingle(A9);    // Freq Coarse knob
    adc_cfg[10].InitSingle(A10);  // Tone CV
    hw.adc.Init(adc_cfg, manifolds::ADC_CHANNEL_COUNT);

    // 4. Init UI (buttons, gates, LEDs)
    ui.Init(samplerate);

    // 5. Init DSP
    strummer.Init(0.01f, samplerate / blocksize);
    part.Init(reverb_buffer);
    string_synth.Init(reverb_buffer);

    // 6. Init persistent storage (only reset on first-ever boot)
    storage.Init(default_settings);
    if(storage.GetState() == PersistentStorage<manifolds::Settings>::State::FACTORY)
    {
        storage.RestoreDefaults();
    }

    // 7. Restore settings from previous power cycle
    manifolds::Settings& settings = storage.GetSettings();

    // Validate settings (protects against corrupted flash data)
    if(settings.model_mode < 0 || settings.model_mode > 5) settings.model_mode = 0;
    if(settings.poly_mode < 0 || settings.poly_mode > 3)   settings.poly_mode = 0;
    if(settings.egg_mode < 0 || settings.egg_mode > 5)     settings.egg_mode = 0;

    calibration.cal.SetData(settings.scale, settings.offset);

    // Apply restored model & polyphony
    part.set_model(static_cast<ResonatorModel>(settings.model_mode));
    string_synth.set_fx(static_cast<FxType>(settings.egg_mode));
    static const int poly_map[] = {1, 2, 4, 3};
    int poly = (settings.poly_mode >= 0 && settings.poly_mode <= 3)
               ? poly_map[settings.poly_mode] : 1;
    part.set_polyphony(poly);
    string_synth.set_polyphony(poly);

    // 8. Init CV scaler
    cv_scaler.Init();

    // 9. Init 1kHz UI timer (TIM5, low priority — audio preempts this)
    TimerHandle::Config tim_cfg;
    tim_cfg.periph     = TimerHandle::Config::Peripheral::TIM_5;
    tim_cfg.enable_irq = true;
    tim_cfg.period     = System::GetPClk2Freq() / 1000;
    ui_timer.Init(tim_cfg);
    ui_timer.SetCallback(UiTimerCallback);
    ui_timer.Start();

    // 10. Start audio
    hw.adc.Start();
    hw.StartAudio(AudioCallback);

    // 11. Start serial logging
    hw.StartLog();
    dbg_samplerate = (int)samplerate;

    // Main loop: flash saves + debug logging (never in ISR context)
    uint32_t last_print    = 0;
    uint32_t last_blocks   = 0;
    const char* model_names[] = {"Modal", "Sympa", "Inhrm", "FM", "Westn", "Str+R"};
    static const int dbg_poly_map[] = {1, 2, 4, 3};
    while(1)
    {
        if(ui.trigger_save)
        {
            storage.Save();
            ui.trigger_save = false;
        }

        // Print debug state at 2Hz — never blocks audio
        uint32_t now = System::GetNow();
        if(now - last_print >= 500)
        {
            last_print = now;
            if(dbg_audio_blocks != last_blocks)
            {
                int poly_voices = (dbg_poly >= 0 && dbg_poly <= 3)
                                  ? dbg_poly_map[dbg_poly] : 1;
                int tonic_i = (int)dbg_tonic;
                int voct_i = (int)dbg_voct;
                int struc_pct = (int)(dbg_structure * 100.0f);
                int bright_pct = (int)(dbg_brightness * 100.0f);
                int damp_pct = (int)(dbg_damping * 100.0f);
                int pos_pct = (int)(dbg_position * 100.0f);
                hw.PrintLine("mdl=%s %dv egg=%d strums=%lu "
                             "jacks[trig=%s voct=%s exct=%s] d14=%d tonic=%d voct=%d",
                             model_names[dbg_model], poly_voices,
                             dbg_easter_egg,
                             (unsigned long)dbg_strum_count,
                             dbg_int_strum ? "int" : "ext",
                             dbg_int_note ? "int" : "ext",
                             dbg_exc_setting ? "int" : "ext",
                             dbg_d14_active, tonic_i, voct_i);
                int peak_out_pct = (int)(dbg_peak_out * 1000.0f);
                int peak_aux_pct = (int)(dbg_peak_aux * 1000.0f);
                int peak_in_pct  = (int)(dbg_peak_in * 1000.0f);
                hw.PrintLine("  struct=%d%% bright=%d%% damp=%d%% pos=%d%% "
                             "peak[L=%d A=%d in=%d]/1k sr=%d",
                             struc_pct, bright_pct, damp_pct, pos_pct,
                             peak_out_pct, peak_aux_pct, peak_in_pct,
                             dbg_samplerate);
                // Reset peaks for next period
                dbg_peak_out = 0.0f;
                dbg_peak_aux = 0.0f;
                dbg_peak_in  = 0.0f;
                last_blocks = dbg_audio_blocks;
            }
            else
            {
                hw.PrintLine("AUDIO STALLED");
            }
        }
        hw.DelayMs(1);
    }
}
