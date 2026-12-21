#pragma once

namespace zoompan {

enum class GestureAction {
    None,
    Zoom,
    Pan,
};

struct GestureSample {
    bool autocad_lt_foreground;
    bool control_pressed;
    bool injected;
    int wheel_delta;
};

GestureAction classify_gesture(const GestureSample& sample);

int pan_pixels_for_delta(int wheel_delta, int pixels_per_notch);

}
