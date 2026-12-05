/* Native test of what the vehicle passes on of an ultrasonic corner's readings (run on the laptop; C++17): src/range_filter.hpp. */
#include <cstdint>
#include <initializer_list>
#include <iostream>

#include "range_filter.hpp"

namespace {

using sdv::vehicle::MiddleRange;

int failures = 0;

void check(bool ok, const char* what)
{
    std::cout << (ok ? "PASS  " : "FAIL  ") << what << '\n';
    failures += ok ? 0 : 1;
}

uint32_t after(MiddleRange& filter, std::initializer_list<uint32_t> readings)
{
    uint32_t out = 0;
    for (const uint32_t mm : readings) {
        out = filter.add(mm);
    }
    return out;
}

}  // namespace

int main()
{
    MiddleRange start;
    check(after(start, {900, 900}) == 0, "two readings after the start: nothing passed on yet");
    check(after(start, {900}) == 900, "the third passes it on");

    MiddleRange stray;
    after(stray, {2230, 2230, 2230, 2230, 2230});
    check(after(stray, {560}) == 2230, "one stray near echo is not passed on");
    check(after(stray, {2230, 580}) == 2230, "nor two among five");
    check(after(stray, {2230, 2230, 2230, 2230, 2230}) == 2230, "and the distance stays");

    MiddleRange near;
    after(near, {2230, 2230, 2230, 2230, 2230});
    check(after(near, {500, 500}) == 2230, "something really near: not yet at the second reading");
    check(after(near, {500}) == 500, "passed on at the third");

    MiddleRange gone;
    after(gone, {700, 700, 700, 700, 700});
    check(after(gone, {0, 0}) == 700, "two missing echoes do not take an obstacle away");
    check(after(gone, {0}) == 0, "three do: nothing there");

    std::cout << ((failures == 0) ? "all checks passed\n" : "SOME CHECKS FAILED\n");
    return (failures == 0) ? 0 : 1;
}
