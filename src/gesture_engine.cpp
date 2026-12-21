#include "gesture_engine.h"

namespace zoompan {

GestureAction classify_gesture(const GestureSample& sample) {
    if (sample.injected || !sample.autocad_lt_foreground || sample.wheel_delta == 0) {
        return GestureAction::None;
    }

    return sample.shift_pressed ? GestureAction::Pan : GestureAction::Zoom;
}

int pan_pixels_for_delta(int wheel_delta, int pixels_per_notch) {
    if (pixels_per_notch <= 0) {
        return 0;
    }

    const long long pixels = static_cast<long long>(wheel_delta) * pixels_per_notch / 120;
    return static_cast<int>(pixels);
}

}
