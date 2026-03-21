#include "cv_scaler.h"

#include <algorithm>

#include "stmlib/dsp/dsp.h"
#include "stmlib/utils/random.h"

#include "dsp/part.h"
#include "dsp/patch.h"

#include "daisy.h"
#include "daisy_seed.h"

extern daisy::DaisySeed hw;

namespace manifolds
{

using namespace std;
using namespace stmlib;

static float fclamp(float in, float min, float max)
{
    return fmin(fmax(in, min), max);
}

static float PotRescale(float raw)
{
    const float kMin = 0.02f;
    const float kMax = 0.97f;
    return fclamp((raw - kMin) / (kMax - kMin), 0.0f, 1.0f);
}

bool CvScaler::IsCV(int ch)
{
    return ch == ADC_CV_STRIKE
        || ch == ADC_CV_VOCT
        || ch == ADC_CV_MODEL
        || ch == ADC_CV_DECAY
        || ch == ADC_CV_TONE;
}

float CvScaler::LpCoeff(int ch)
{
    if(ch == ADC_CV_VOCT)          return 1.0f;   // no filtering for pitch
    if(ch == ADC_KNOB_FREQ_COARSE) return 1.0f;   // fast response
    if(IsCV(ch))                   return 0.1f;    // responsive to modulation
    return 0.01f;                                  // smooth knobs
}

void CvScaler::Init()
{
    transpose_ = 0.0f;
    chord_     = 0;
    for(int i = 0; i < ADC_CHANNEL_COUNT; i++)
    {
        adc_lp_[i] = 0.0f;
    }
    // Default freq knob to center
    adc_lp_[ADC_KNOB_FREQ_COARSE] = 0.5f;
}

void CvScaler::Read(torus::Patch*            patch,
                    torus::PerformanceState* performance_state,
                    daisy::VoctCalibration*  calibration_,
                    bool                     internal_note)
{
    // 1. Read and filter all ADC channels
    for(int i = 0; i < ADC_CHANNEL_COUNT; i++)
    {
        float value = hw.adc.GetFloat(i);

        if(IsCV(i))
            value = 1.0f - value;   // CV op-amps invert: +5V → 0, -5V → ~1
        else
            value = PotRescale(value);  // trim pot dead zones to full 0–1

        // Low-pass filter
        float coeff = LpCoeff(i);
        adc_lp_[i] += coeff * (value - adc_lp_[i]);
    }

    // 2. Combine knob + CV (CV scaled to ±0.5 for half-range modulation)
    patch->structure = fclamp(
        adc_lp_[ADC_KNOB_MODEL] + (adc_lp_[ADC_CV_MODEL] - 0.5f),
        0.0f, 0.9995f);
    patch->brightness = fclamp(
        adc_lp_[ADC_KNOB_TONE] + (adc_lp_[ADC_CV_TONE] - 0.5f),
        0.0f, 1.0f);
    patch->damping = fclamp(
        adc_lp_[ADC_KNOB_DECAY] + (adc_lp_[ADC_CV_DECAY] - 0.5f),
        0.0f, 1.0f);
    patch->position = fclamp(
        adc_lp_[ADC_KNOB_STRIKE] + (adc_lp_[ADC_CV_STRIKE] - 0.5f),
        0.0f, 1.0f);

    // 3. Frequency: coarse (60 semitones) + fine (±1 semitone)
    float transpose_raw = adc_lp_[ADC_KNOB_FREQ_COARSE] * 60.0f;
    float hysteresis = (transpose_raw - transpose_) > 0.0f ? -0.3f : +0.3f;
    transpose_ = static_cast<int32_t>(transpose_raw + hysteresis + 0.5f);

    float fine = (adc_lp_[ADC_KNOB_FREQ_FINE] - 0.5f) * 2.0f;

    // 4. V/OCT
    float note = calibration_->ProcessInput(adc_lp_[ADC_CV_VOCT]);
    performance_state->note  = note;
    performance_state->tonic = 12.0f + transpose_ + fine;

    // 5. If internal note (no V/OCT patched): unquantized, no V/OCT
    if(internal_note)
    {
        performance_state->note  = 0.0f;
        performance_state->tonic = 12.0f + transpose_raw + fine;
    }

    // 6. No FM CV on Surface
    performance_state->fm = 0.0f;

    // 7. Chord from structure knob (for polyphonic modes)
    float chord = adc_lp_[ADC_KNOB_MODEL];
    chord *= static_cast<float>(torus::kNumChords - 1);
    hysteresis = (chord - chord_) > 0.0f ? -0.1f : +0.1f;
    chord_ = static_cast<int32_t>(chord + hysteresis + 0.5f);
    CONSTRAIN(chord_, 0, torus::kNumChords - 1);
    performance_state->chord = chord_;
}

} // namespace manifolds
