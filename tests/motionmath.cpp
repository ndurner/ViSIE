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
    const Motion::Quaternion start{1, 0, 0, 0};
    const auto rate = Motion::angularVelocity(start, {h, 0, h, 0}, 0.5);
    assert(std::abs(rate[1] * Motion::degrees - 180) < 1e-8);
    assert(rate == Motion::angularVelocity(start, {-h, 0, -h, 0}, 0.5));
    const auto still = Motion::angularVelocity(start, {-1, 0, 0, 0}, 1);
    assert(std::hypot(still[0], still[1], still[2]) == 0);
    std::map<std::string, double> motion;
    Motion::estimateSweep(motion, 0.01);
    assert(motion.empty());
    motion["AngularSpeed"] = rate[1];
    Motion::estimateSweep(motion, 0.01);
    assert(std::abs(motion.at("EstimatedExposureRotationDegrees") - 1.8) < 1e-8);
}
