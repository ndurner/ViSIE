// Run with c++ -std=c++17 tests/motionmath.cpp -o /tmp/test-motion && /tmp/test-motion
#include "../motionmath.h"
#include <cassert>

int main()
{
    const double h = std::sqrt(0.5);
    const auto level = Motion::attitudeTilt({h, 0, 0, h});
    assert(level.pitch == 0 && level.roll == 0 && level.rollDefined);
    const auto sideways = Motion::attitudeTilt({h, h, 0, 0});
    assert(std::abs(sideways.roll - 90) < 1e-8);
    const auto vertical = Motion::attitudeTilt({h, 0, -h, 0});
    assert(!vertical.rollDefined && std::abs(vertical.pitch + 90) < 1e-8);
    const auto diagonal = Motion::tilt(0, 1, 1);
    assert(std::abs(diagonal.roll + 45) < 1e-8);
}
