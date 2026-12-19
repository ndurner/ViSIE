#pragma once

#include <array>
#include <cmath>

namespace Motion {
using Quaternion = std::array<double, 4>; // W, X, Y, Z
constexpr double degrees = 57.29577951308232;

struct Tilt {
    double pitch;
    double roll;
    bool rollDefined;
};

// Components of local up along camera forward, right and up, respectively.
inline Tilt tilt(double forward, double right, double up)
{
    const double horizontal = std::hypot(right, up);
    return {degrees * std::atan2(forward, horizontal),
            degrees * std::atan2(-right, up),
            horizontal > 1e-4 * std::hypot(forward, horizontal)};
}

// Z-Y-X Euler convention. The common scale cancels in atan2.
inline Tilt attitudeTilt(const Quaternion &q)
{
    const auto [w, x, y, z] = q;
    return tilt(2 * (w*y - x*z), -2 * (w*x + y*z), w*w - x*x - y*y + z*z);
}
}
