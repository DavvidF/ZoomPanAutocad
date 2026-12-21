#include "gesture_engine.h"

#include <cassert>
#include <iostream>

int main() {
    using namespace zoompan;

    assert(classify_gesture({true, false, false, 120}) == GestureAction::Pan);
    assert(classify_gesture({true, false, false, -120}) == GestureAction::Pan);
    assert(classify_gesture({true, true, false, 120}) == GestureAction::Zoom);
    assert(classify_gesture({true, true, false, -120}) == GestureAction::Zoom);
    assert(classify_gesture({false, false, false, 120}) == GestureAction::None);
    assert(classify_gesture({false, true, false, 120}) == GestureAction::None);
    assert(classify_gesture({true, true, true, 120}) == GestureAction::None);
    assert(classify_gesture({true, false, true, -120}) == GestureAction::None);
    assert(classify_gesture({true, true, false, 0}) == GestureAction::None);
    assert(classify_gesture({true, false, false, 1}) == GestureAction::Pan);

    assert(pan_pixels_for_delta(120, 36) == 36);
    assert(pan_pixels_for_delta(-120, 36) == -36);
    assert(pan_pixels_for_delta(60, 36) == 18);
    assert(pan_pixels_for_delta(-60, 36) == -18);
    assert(pan_pixels_for_delta(40, 36) == 12);
    assert(pan_pixels_for_delta(120, 0) == 0);
    assert(pan_pixels_for_delta(120, -36) == 0);
    assert(pan_pixels_for_delta(240, 36) == 72);
    assert(pan_pixels_for_delta(1, 36) == 1);
    assert(pan_pixels_for_delta(-1, 36) == -1);
    assert(pan_pixels_for_delta(0, 36) == 0);

    std::cout << "All gesture engine tests passed\n";
    return 0;
}
