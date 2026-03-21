#ifndef MANIFOLDS_CV_SCALER_H_
#define MANIFOLDS_CV_SCALER_H_

#include "stmlib/stmlib.h"
#include "daisy.h"
#include "dsp/patch.h"
#include "dsp/performance_state.h"

namespace manifolds
{

enum AdcChannel
{
    ADC_KNOB_MODEL       = 0,   // A0  — Structure knob
    ADC_KNOB_TONE        = 1,   // A1  — Brightness knob
    ADC_CV_STRIKE        = 2,   // A2  — Position CV (inverted)
    ADC_KNOB_DECAY       = 3,   // A3  — Damping knob
    ADC_CV_VOCT          = 4,   // A4  — V/OCT CV (inverted)
    ADC_CV_MODEL         = 5,   // A5  — Structure CV (inverted)
    ADC_CV_DECAY         = 6,   // A6  — Damping CV (inverted)
    ADC_KNOB_STRIKE      = 7,   // A7  — Position knob
    ADC_KNOB_FREQ_FINE   = 8,   // A8  — Fine frequency knob
    ADC_KNOB_FREQ_COARSE = 9,   // A9  — Coarse frequency knob
    ADC_CV_TONE          = 10,  // A10 — Brightness CV (inverted)
    ADC_CHANNEL_COUNT    = 11
};

class CvScaler
{
  public:
    CvScaler() {}
    ~CvScaler() {}

    void Init();
    void Read(torus::Patch*            patch,
              torus::PerformanceState* performance_state,
              daisy::VoctCalibration*  calibration_data_,
              bool                     internal_note);

  private:
    float adc_lp_[ADC_CHANNEL_COUNT];
    float transpose_;
    int32_t chord_;

    static bool IsCV(int ch);
    static float LpCoeff(int ch);
};

} // namespace manifolds

#endif // MANIFOLDS_CV_SCALER_H_
