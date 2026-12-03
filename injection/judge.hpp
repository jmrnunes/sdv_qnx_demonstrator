/* Decides whether a test passed, from the safety core's drive commands as they reach the injector (docs/architecture/fault_injection.md; C++17, no operating
 * system, no heap). The rules are named in the catalogue (Check). A rule about following a demand gives the command kFollowMs to arrive after a demand changes:
 * periods of 30 ms and the radio both ways. */
#ifndef SDV_INJECTION_JUDGE_HPP
#define SDV_INJECTION_JUDGE_HPP
#include <cstdint>

#include "catalogue.hpp"

namespace sdv::injection {

/* A drive command of the safety core, with the true speed of the simulated vehicle when it arrived (which may differ from the speed the vehicle reports). */
struct Observation {
    std::uint8_t throttlePct = 0U;
    std::uint8_t brakePct = 0U;
    std::int8_t steeringPct = 0;
    std::uint8_t gear = 0U;   // 'P' 'R' 'N' 'D', or 0: none commanded
    bool safeState = false;
    bool hazard = false;
    std::uint16_t testTag = 0U;   // of the command: the test whose fault the Pi reports it is carrying out, 0 for none
    std::uint16_t speedMmPerS = 0U;
    std::int16_t rearDeciDeg = 0;   // the rear wheels' angle in 0.1 degree, positive left
    bool emergencyBraking = false;
    bool brakingUnavailable = false;
    bool stabilityUnavailable = false;
};

class Judge {
public:
    static constexpr std::uint32_t kFollowMs = 300U;
    static constexpr std::uint16_t kStandstillMmPerS = 50U;

    /* A test starts. */
    void begin(const Test& test) noexcept;

    /* Every command from the start of the test until the end of the watching, with the milliseconds since the start. */
    void observe(const Observation& command, std::uint32_t elapsedMs) noexcept;

    /* The watching ends, so many milliseconds after the start: the silence up to then counts as a gap. */
    void end(std::uint32_t elapsedMs) noexcept;

    /* The longest time without a command since the start of the test. */
    std::uint32_t longestGapMs() const noexcept { return longestGapMs_; }

    /* After end(): why the test failed, or nullptr if its rule was met. */
    const char* failure() const noexcept;

    bool safeStateSeen() const noexcept { return safeSeen_; }
    std::uint32_t safeStateAfterMs() const noexcept { return safeAfterMs_; }
    std::uint32_t normalAfterMs() const noexcept { return normalAfterMs_; }   // 0 if the safe state was not left
    /* For a rule that asks the rear wheels to correct: whether they did at all, and how long after the motion data began to change. */
    bool rearActed() const noexcept { return rearActed_; }
    std::uint32_t rearAfterMs() const noexcept { return rearAfterMs_; }

private:
    void violate(const char* reason) noexcept;
    void follow(const Observation& command, std::uint32_t elapsedMs) noexcept;
    void gap(std::uint32_t elapsedMs) noexcept;
    void assist(const Observation& command, std::uint32_t elapsedMs) noexcept;

    const Test* test_ = nullptr;
    const char* violation_ = nullptr;   // the first thing seen that breaks the rule
    bool safeSeen_ = false;
    bool safeNow_ = false;
    std::uint32_t safeAfterMs_ = 0U;
    std::uint32_t normalAfterMs_ = 0U;
    bool met_ = false;                 // for rules that ask for something to happen at least once
    bool haveSteering_ = false;
    std::int8_t steering_ = 0;
    std::uint8_t steeringChanges_ = 0U;
    bool intervened_ = false;           // emergency braking was seen
    bool cameBack_ = false;             // and again after an override had ended
    bool rearActed_ = false;
    std::uint32_t rearAfterMs_ = 0U;
    bool corrected_ = false;            // a slide was corrected when the rule asks it (AsIntended, LetsGoWithoutData)
    std::int8_t rear_ = 0;              // the side the rear wheels last steered to
    std::uint8_t rearStarts_ = 0U;      // how often the rear wheels began to steer
    std::int8_t rearSide_ = 0;          // the side they steer to, 0 straight
    bool rearChangedSide_ = false;
    bool rearStraight_ = true;
    std::uint8_t brakingStarts_ = 0U;   // how often emergency braking began
    bool braking_ = false;
    void count(const Observation& command) noexcept;
    std::uint32_t lastMs_ = 0U;
    std::uint32_t longestGapMs_ = 0U;
};

}  // namespace sdv::injection
#endif
