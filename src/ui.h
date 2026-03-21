#ifndef MANIFOLDS_UI_H_
#define MANIFOLDS_UI_H_

#include "daisy_seed.h"
#include "leds.h"
#include "storage.h"
#include "calibrate.h"
#include "dsp/performance_state.h"

namespace torus { class Part; class StringSynthPart; }

namespace manifolds
{

enum UiState
{
    UI_NORMAL,
    UI_CALIBRATE,
    UI_NORMALIZE,
};

class Ui
{
  public:
    Ui() {}
    ~Ui() {}

    void Init(float samplerate);

    // Called from 1kHz timer ISR — debounce, buttons, gates, LEDs
    void Poll(Settings& settings, torus::Part& part,
              torus::StringSynthPart& string_synth,
              Calibrate& calibration);

    Leds leds;

    volatile bool trigger_save;

    // State set by Poll(), read by audio callback
    volatile bool strum_fired;
    volatile bool internal_strum;
    volatile bool internal_note;
    volatile bool internal_exciter;

  private:
    daisy::Switch btn_trig_;
    daisy::Switch btn_choke_;
    daisy::Switch btn_voices_;
    daisy::Switch gate_trig_;
    daisy::GPIO   gate_choke_;

    UiState state_;

    bool    gate_choke_prev_;
    int     d14_transition_count_;
    int     d14_block_count_;
    bool     d14_audio_detected_;
    uint32_t d14_hold_until_;

    uint32_t strum_flash_start_;

    // Long-press guard flags (Rings-style: fire at threshold, reset on release)
    bool trig_long_fired_;
    bool choke_long_fired_;
    bool voices_long_fired_;
    bool calibrate_fired_;
    bool norm_exit_fired_;

    void ProcessButtons(Settings& settings, torus::Part& part,
                        torus::StringSynthPart& string_synth,
                        Calibrate& calibration);
    void ProcessGates();
    void UpdateLeds(const Settings& settings, const Calibrate& calibration);

    struct Color { bool r, g, b; };
    static const Color model_colors_[6];
    static const Color poly_colors_[4];
};

} // namespace manifolds

#endif // MANIFOLDS_UI_H_
