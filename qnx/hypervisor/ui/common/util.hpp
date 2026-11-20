/* Small numeric helpers shared by the user interfaces (C++17, docs/studies/S12). */
#ifndef SDV_COMMON_UTIL_HPP
#define SDV_COMMON_UTIL_HPP

namespace sdv::ui {

constexpr double kPi = 3.14159265358979323846;

constexpr double clampValue(double v, double lo, double hi) noexcept
{
    double result = v;
    if (v < lo) {
        result = lo;
    } else if (v > hi) {
        result = hi;
    } else {
        // in range: unchanged
    }
    return result;
}

}  // namespace sdv::ui
#endif
