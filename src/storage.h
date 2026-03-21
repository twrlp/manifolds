#ifndef MANIFOLDS_STORAGE_H_
#define MANIFOLDS_STORAGE_H_

namespace manifolds
{
struct Settings
{
    float offset, scale;
    bool  strum_normalized, note_normalized, exciter_normalized;
    bool  easter_egg_on;
    int   model_mode, poly_mode, egg_mode;

    bool operator==(const Settings& rhs) const
    {
        return offset == rhs.offset && scale == rhs.scale
               && strum_normalized == rhs.strum_normalized
               && note_normalized == rhs.note_normalized
               && exciter_normalized == rhs.exciter_normalized
               && easter_egg_on == rhs.easter_egg_on
               && model_mode == rhs.model_mode && poly_mode == rhs.poly_mode
               && egg_mode == rhs.egg_mode;
    }
    bool operator!=(const Settings& rhs) const { return !operator==(rhs); }
};

} // namespace manifolds

#endif // MANIFOLDS_STORAGE_H_
