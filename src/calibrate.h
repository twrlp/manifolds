#ifndef MANIFOLDS_CALIBRATE_H_
#define MANIFOLDS_CALIBRATE_H_

#include "daisy.h"

namespace manifolds
{
enum CalibrationProcedureState
{
    PATCH_1V,
    PATCH_3V,
    PATCH_DONE_CALIBRATING,
};

class Calibrate
{
  public:
    daisy::VoctCalibration cal;
    Calibrate() {}
    ~Calibrate() {}

    bool         ProcessCalibration(float &cv_in, bool &button_pressed);
    inline void  Start() { cal_state_ = PATCH_1V; };
    inline float GetBrightness() { return brightness_; };
    inline CalibrationProcedureState GetState() const { return cal_state_; };

  private:
    CalibrationProcedureState cal_state_{PATCH_DONE_CALIBRATING};
    float                     value_1v_;
    float                     brightness_;
};

} // namespace manifolds

#endif // MANIFOLDS_CALIBRATE_H_
