#pragma once

#include <array>
#include <cmath>
#include <map>
#include <string>

namespace Motion {
using Quaternion = std::array<double, 4>; // W, X, Y, Z
constexpr double degrees = 57.29577951308232;

// Constant-rate approximation. This describes camera movement before stabilization.
inline void estimateSweep(std::map<std::string, double> &motion, double seconds)
{
    const auto speed = motion.find("AngularSpeed");
    if (speed != motion.end() && seconds > 0 && seconds <= 4)
        motion["EstimatedExposureRotationDegrees"] = speed->second * seconds * degrees;
}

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

// Shortest rotation from a to b, expressed in the camera axes at a.
// Multiplying either quaternion by -1 must leave the rate unchanged.
inline std::array<double, 3> angularVelocity(const Quaternion &a, const Quaternion &b, double seconds)
{
    const auto [w, x, y, z] = a;
    const auto [u, i, j, k] = b;
    const double scalar = w*u + x*i + y*j + z*k;
    const double dx = w*i - x*u - y*k + z*j;
    const double dy = w*j + x*k - y*u - z*i;
    const double dz = w*k - x*j + y*i - z*u;
    const double length = std::hypot(dx, dy, dz);
    if (!length)
        return {};
    const double scale = 2 * std::atan2(length, std::abs(scalar)) /
                         (length * seconds) * (scalar < 0 ? -1 : 1);
    return {dx * scale, dy * scale, dz * scale};
}
}
