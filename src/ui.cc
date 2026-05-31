#include "ui.h"

// Include full DSP headers in .cc only (not in .h to avoid Random collision)
#include "dsp/part.h"
#include "dsp/string_synth_part.h"

#include "cv_scaler.h"

using namespace daisy;
using namespace daisy::seed;

extern daisy::DaisySeed hw;

namespace manifolds
{

// Model/FX colors: Modal=Red, Sympathetic=Green, Inharmonic=Blue,
//                  FM=Yellow, Western=Cyan, String+Reverb=Magenta
// Also used for easter egg FX: Formant=Red, Chorus=Green, Reverb=Blue,
//                               Formant2=Yellow, Ensemble=Cyan, Reverb2=Magenta
const Ui::Color Ui::model_colors_[6] = {
    {true,  false, false},  // 0 Red
    {false, true,  false},  // 1 Green
    {false, false, true},   // 2 Blue
    {true,  true,  false},  // 3 Yellow
    {false, true,  true},   // 4 Cyan
    {true,  false, true},   // 5 Magenta
};

// Poly colors: 1=Blue, 2=Green, 3=White, 4=Red
const Ui::Color Ui::poly_colors_[4] = {
    {false, false, true},   // 1 voice: Blue
    {false, true,  false},  // 2 voices: Green
    {true,  true,  true},   // 3 voices: White
    {true,  false, false},  // 4 voices: Red
};

void Ui::Init(float samplerate)
{
    leds.Init();

    btn_trig_.Init(D3, samplerate, Switch::TYPE_MOMENTARY,
                   Switch::POLARITY_INVERTED, Switch::PULL_UP);
    btn_choke_.Init(D7, samplerate, Switch::TYPE_MOMENTARY,
                    Switch::POLARITY_INVERTED, Switch::PULL_UP);
    btn_voices_.Init(D11, samplerate, Switch::TYPE_MOMENTARY,
                     Switch::POLARITY_INVERTED, Switch::PULL_UP);
    gate_trig_.Init(D13, samplerate, Switch::TYPE_MOMENTARY,
                    Switch::POLARITY_INVERTED, Switch::PULL_UP);

    gate_choke_.Init(D14, GPIO::Mode::INPUT, GPIO::Pull::PULLUP);

    state_ = UI_NORMAL;
    trigger_save = false;
    strum_fired = false;
    internal_strum = true;
    internal_note = true;
    internal_exciter = true;
    gate_choke_prev_ = true;
    d14_transition_count_ = 0;
    d14_block_count_ = 0;
    d14_audio_detected_ = false;
    d14_hold_until_ = 0;
    strum_flash_start_ = 0;
    trig_long_fired_ = false;
    choke_long_fired_ = false;
    voices_long_fired_ = false;
    calibrate_fired_ = false;
    norm_exit_fired_ = false;
}

void Ui::Poll(Settings& settings, torus::Part& part,
              torus::StringSynthPart& string_synth,
              Calibrate& calibration)
{
    btn_trig_.Debounce();
    btn_choke_.Debounce();
    btn_voices_.Debounce();
    gate_trig_.Debounce();

    ProcessButtons(settings, part, string_synth, calibration);
    ProcessGates();
    UpdateLeds(settings, calibration);
}

void Ui::ProcessButtons(Settings& settings, torus::Part& part,
                        torus::StringSynthPart& string_synth,
                        Calibrate& calibration)
{
    // --- Calibration mode ---
    if(state_ == UI_CALIBRATE)
    {
        float cv = 1.0f - hw.adc.GetFloat(ADC_CV_VOCT);
        bool pressed = btn_trig_.FallingEdge();
        if(calibration.ProcessCalibration(cv, pressed))
        {
            calibration.cal.GetData(settings.scale, settings.offset);
            trigger_save = true;
            state_ = UI_NORMAL;
        }
        if(btn_choke_.FallingEdge())
        {
            state_ = UI_NORMAL;
        }
        return;
    }

    // --- Normalization mode: button toggles ---
    if(state_ == UI_NORMALIZE)
    {
        // Trig: toggle strum normalization
        if(btn_trig_.FallingEdge())
            settings.strum_normalized = !settings.strum_normalized;

        // Voices: toggle note normalization
        if(btn_voices_.FallingEdge())
            settings.note_normalized = !settings.note_normalized;

        // Choke 1.5s hold: save and exit (fires at threshold)
        if(btn_choke_.Pressed() && btn_choke_.TimeHeldMs() >= 1000)
        {
            if(!norm_exit_fired_)
            {
                trigger_save = true;
                state_ = UI_NORMAL;
                norm_exit_fired_ = true;
                // Set choke_long_fired_ so the normal-mode release handler
                // doesn't immediately re-enter normalization
                choke_long_fired_ = true;
            }
        }
        // Choke short press: toggle exciter (on release, if hold didn't fire)
        if(btn_choke_.FallingEdge())
        {
            if(!norm_exit_fired_)
                settings.exciter_normalized = !settings.exciter_normalized;
            norm_exit_fired_ = false;
        }

        // Apply normalization to shared state
        internal_strum   = settings.strum_normalized;
        internal_note    = settings.note_normalized;
        internal_exciter = settings.exciter_normalized && !d14_audio_detected_;
        return;
    }

    // --- Normal mode ---

    // Calibration combo: Trig+Choke held 3s (check before individual buttons)
    if(btn_trig_.Pressed() && btn_choke_.Pressed())
    {
        uint32_t t = btn_trig_.TimeHeldMs();
        uint32_t c = btn_choke_.TimeHeldMs();
        uint32_t shorter = (t < c) ? t : c;
        if(shorter >= 3000 && !calibrate_fired_)
        {
            state_ = UI_CALIBRATE;
            calibration.Start();
            calibrate_fired_ = true;
        }
        return;  // While both held, skip individual button processing
    }
    // Reset combo guard when either button is released
    if(calibrate_fired_)
    {
        // State is already UI_CALIBRATE, so FallingEdge events go to
        // the calibration handler above. Just reset the guard.
        if(btn_trig_.FallingEdge() || btn_choke_.FallingEdge())
            calibrate_fired_ = false;
        return;
    }

    // Choke 2s hold: toggle easter egg (fires at threshold)
    if(btn_choke_.Pressed() && btn_choke_.TimeHeldMs() >= 1000)
    {
        if(!choke_long_fired_)
        {
            settings.easter_egg_on = !settings.easter_egg_on;
            trigger_save = true;
            choke_long_fired_ = true;
        }
    }
    // Choke release: enter normalization (if long hold didn't fire)
    if(btn_choke_.FallingEdge())
    {
        if(!choke_long_fired_)
        {
            state_ = UI_NORMALIZE;
            norm_exit_fired_ = false;
        }
        choke_long_fired_ = false;
    }

    // Trig 2s hold: swap model group (fires at threshold, not in easter egg)
    if(btn_trig_.Pressed() && btn_trig_.TimeHeldMs() >= 1000)
    {
        if(!trig_long_fired_ && !settings.easter_egg_on)
        {
            if(settings.model_mode < 3)
                settings.model_mode += 3;
            else
                settings.model_mode -= 3;
            trigger_save = true;
            trig_long_fired_ = true;
        }
    }
    // Trig release: cycle model or FX (if long hold didn't fire)
    if(btn_trig_.FallingEdge())
    {
        if(!trig_long_fired_)
        {
            if(settings.easter_egg_on)
            {
                settings.egg_mode = (settings.egg_mode + 1) % 6;
                trigger_save = true;
            }
            else
            {
                if(settings.model_mode < 3)
                    settings.model_mode = (settings.model_mode + 1) % 3;
                else
                    settings.model_mode = 3 + ((settings.model_mode - 3 + 1) % 3);
                trigger_save = true;
            }
        }
        trig_long_fired_ = false;
    }

    // Voices 2s hold: 3-voice mode (fires at threshold)
    if(btn_voices_.Pressed() && btn_voices_.TimeHeldMs() >= 1000)
    {
        if(!voices_long_fired_)
        {
            settings.poly_mode = 3;
            trigger_save = true;
            voices_long_fired_ = true;
        }
    }
    // Voices release: cycle polyphony (if long hold didn't fire)
    if(btn_voices_.FallingEdge())
    {
        if(!voices_long_fired_)
        {
            settings.poly_mode = (settings.poly_mode + 1) % 3;
            trigger_save = true;
        }
        voices_long_fired_ = false;
    }

    // Apply model and polyphony to DSP (guarded — set_polyphony sets dirty_
    // which causes ConfigureResonators to re-init all SVF filters, wiping state)
    part.set_model(static_cast<torus::ResonatorModel>(settings.model_mode));
    string_synth.set_fx(static_cast<torus::FxType>(settings.egg_mode));

    static const int poly_map[] = {1, 2, 4, 3};
    int poly = (settings.poly_mode >= 0 && settings.poly_mode <= 3)
               ? poly_map[settings.poly_mode] : 1;
    if(poly != part.polyphony())
    {
        part.set_polyphony(poly);
        string_synth.set_polyphony(poly);
    }

    // Normalization
    internal_strum   = settings.strum_normalized;
    internal_note    = settings.note_normalized;
    internal_exciter = settings.exciter_normalized && !d14_audio_detected_;
}

void Ui::ProcessGates()
{
    // Trig Gate (D13): strum trigger, debounced via Switch class
    if(gate_trig_.FallingEdge())
    {
        strum_fired = true;
        if(!internal_strum)
            strum_flash_start_ = System::GetNow();
    }

    // D14 audio detect: count transitions (raw GPIO, no debounce)
    bool gate_choke_now = gate_choke_.Read();
    if(gate_choke_now != gate_choke_prev_)
    {
        d14_transition_count_++;
    }
    gate_choke_prev_ = gate_choke_now;

    d14_block_count_++;
    if(d14_block_count_ >= 128)
    {
        if(d14_transition_count_ > 3)
            d14_hold_until_ = System::GetNow() + 500;
        d14_audio_detected_ = (System::GetNow() < d14_hold_until_);
        d14_transition_count_ = 0;
        d14_block_count_ = 0;
    }
}

void Ui::UpdateLeds(const Settings& settings, const Calibrate& calibration)
{
    uint32_t now = System::GetNow();

    // --- Calibration mode ---
    if(state_ == UI_CALIBRATE)
    {
        CalibrationProcedureState cal_state = calibration.GetState();
        if(cal_state == PATCH_1V)
        {
            bool on = (now & 1023) > 511;
            leds.SetColor(LED_CHOKE, on, false, false);
        }
        else if(cal_state == PATCH_3V)
        {
            bool on = (now & 255) > 127;
            leds.SetColor(LED_CHOKE, on, false, false);
        }
        // Trig and Voices LEDs off during calibration
        leds.SetOff(LED_TRIG);
        leds.SetOff(LED_VOICES);
        return;
    }

    // --- Normalization mode: show flag state on all three LEDs ---
    if(state_ == UI_NORMALIZE)
    {
        // Trig LED: strum flag
        if(!settings.strum_normalized)
            leds.SetColor(LED_TRIG, false, true, false);   // Green = external
        else
            leds.SetOff(LED_TRIG);                          // Off = internal

        // Voices LED: note flag
        if(!settings.note_normalized)
            leds.SetColor(LED_VOICES, false, true, false);  // Green = external
        else
            leds.SetOff(LED_VOICES);                        // Off = internal

        // Choke LED: exciter flag + mode indicator (always pulses)
        bool blink = (now & 511) > 255;
        if(!settings.exciter_normalized)
            leds.SetColor(LED_CHOKE, false, blink, false);  // Pulsing green = external
        else
            leds.SetColor(LED_CHOKE, false, false, blink);  // Pulsing blue = internal
        return;
    }

    // --- Normal mode ---

    // --- Trig LED: model color or easter egg FX color ---
    if(settings.easter_egg_on)
    {
        int fx = settings.egg_mode;
        if(fx >= 0 && fx < 6)
        {
            const Color& c = model_colors_[fx];
            if((now - strum_flash_start_) < 50)
                leds.SetColor(LED_TRIG, true, true, true);
            else
                leds.SetColor(LED_TRIG, c.r, c.g, c.b);
        }
    }
    else
    {
        int model = settings.model_mode;
        if(model >= 0 && model < 6)
        {
            const Color& c = model_colors_[model];
            if((now - strum_flash_start_) < 50)
                leds.SetColor(LED_TRIG, true, true, true);
            else
                leds.SetColor(LED_TRIG, c.r, c.g, c.b);
        }
    }

    // --- Voices LED: polyphony color ---
    int poly = settings.poly_mode;
    if(poly >= 0 && poly <= 3)
    {
        const Color& c = poly_colors_[poly];
        leds.SetColor(LED_VOICES, c.r, c.g, c.b);
    }

    // --- Choke LED: just read module state ---
    if(settings.easter_egg_on)
        leds.SetColor(LED_CHOKE, true, false, true);    // Magenta = easter egg active
    else if(d14_audio_detected_)
        leds.SetColor(LED_CHOKE, false, true, false);   // Green = audio input detected
    else
        leds.SetOff(LED_CHOKE);
}

} // namespace manifolds
