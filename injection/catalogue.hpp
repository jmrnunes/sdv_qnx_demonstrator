/* The test list of the fault injection (docs/architecture/fault_injection.md; C++17, no operating system, no heap): every test has a stable identifier, which is
 * also the test code: the test tag the sender puts into its frames while the test runs (A-039). Tests are grouped by the feature of the safety core they
 * exercise, so that a group can be run by itself. Each test names the failure analysis rows it exercises (docs/safety/fmea.csv). An identifier is never reused. */
#ifndef SDV_INJECTION_CATALOGUE_HPP
#define SDV_INJECTION_CATALOGUE_HPP
#include <array>
#include <cstddef>
#include <cstdint>

namespace sdv::injection {

/* What is done to the frames of the target while the test runs. */
enum class Fault : std::uint8_t {
    CorruptOne,   // one bit of the first frame is flipped after the check value was made
    Corrupt,      // the same for every frame
    Repeat,       // the last frame sent before the test is sent again in place of each new one
    Silence       // nothing is sent
};

/* Whose frames: the values are the unit numbers of the link frame. */
enum class Target : std::uint8_t { Vehicle = 1U, Remote = 2U };

/* The feature of the safety core a test exercises. */
enum class Group : std::uint8_t { Integrity, Counter, Loss };

struct GroupInfo {
    Group group;
    const char* name;      // as typed on the console
    const char* feature;   // as the failure analysis names it
};

constexpr std::array<GroupInfo, 3U> kGroups{{
    {Group::Integrity, "integrity", "frame integrity check"},
    {Group::Counter, "counter", "counter and timestamp check"},
    {Group::Loss, "loss", "loss of inputs"},
}};

struct Test {
    std::uint16_t id;
    Group group;
    Target target;
    Fault fault;
    std::uint16_t durationMs;   // how long it is active: the test tag is set this long
    bool expectsSafeState;      // what the safety core should do: enter its safe state and come back, or not react at all
    const char* name;
    const char* detail;
    const char* rows;   // the failure analysis rows
};

constexpr std::size_t kTestCount = 5U;

constexpr std::array<Test, kTestCount> kCatalogue{{
    {1U, Group::Integrity, Target::Vehicle, Fault::CorruptOne, 500U, false, "One corrupted frame", "one bit of one vehicle frame", "FM-005"},
    {2U, Group::Integrity, Target::Vehicle, Fault::Corrupt, 3000U, true, "Corrupted vehicle data", "every vehicle frame, 3 s", "FM-005, FM-009"},
    {3U, Group::Counter, Target::Vehicle, Fault::Repeat, 3000U, true, "Repeated vehicle data", "the same frame again, 3 s", "FM-006, FM-009"},
    {4U, Group::Loss, Target::Vehicle, Fault::Silence, 3000U, true, "Vehicle silent", "no vehicle frames, 3 s", "FM-009"},
    {5U, Group::Loss, Target::Remote, Fault::Silence, 3000U, true, "Remote silent", "no remote frames, 3 s", "FM-009"},
}};

/* The test with this identifier, or nullptr: identifier 0 means "no test". */
constexpr const Test* findTest(std::uint16_t id) noexcept
{
    for (const Test& test : kCatalogue) {
        if (test.id == id) {
            return &test;
        }
    }
    return nullptr;
}

}  // namespace sdv::injection
#endif
