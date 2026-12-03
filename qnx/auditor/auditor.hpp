/* The auditor, version 1 (qnx/auditor/README.md, docs/architecture/auditor.md; C++17, no operating system calls, so the laptop test uses the same code).
 * An observer: it reads the vehicle state region the safety core publishes, read-only, and turns what it sees into a record: what the core refused and why,
 * what it answered, when a source of data went stale, and where the core's behaviour disagrees with what the auditor itself can see in the inputs. It never writes
 * into the region and never acts on anything. Its thresholds are its own (written here, not taken from the core), so that a wrong value in the core is not repeated
 * in the check of it.
 *
 * Names: units are in the names (docs/architecture/naming_convention.md); times are the host's monotonic clock, the one `publishedAtMs` uses. */
#ifndef SDV_AUDITOR_AUDITOR_HPP
#define SDV_AUDITOR_AUDITOR_HPP

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "../safety_core/vehicle_state.hpp"

namespace sdv::auditor {

constexpr uint64_t kSourceStaleMs = 500U;     // vehicle, drive and remote frames arrive every 30 to 60 ms
constexpr uint64_t kGatewayStaleMs = 2500U;   // the gateway's status arrives once a second
constexpr uint64_t kCoreStallMs = 250U;       // the core writes a command every 30 ms
constexpr uint64_t kJudgeMs = 700U;           // an input this old must have put the core in its safe state
constexpr uint64_t kStuckMs = 1900U;           // the core takes a lost source back only after 1 s of it without a break: in safe state longer, with all current, is stuck
constexpr uint64_t kReactMs = 300U;           // how long the core may take to react before the auditor reports it

struct Event {
    uint64_t hostMs = 0U;
    std::string kind;
    std::string detail;
};

/* Whether an event of this kind is a flaw: something the chain should not do, as against something the chain did correctly in reaction to a fault (a refused frame,
 * a stale source and the core's change of mode are the item working). The flaws are the core stalling or restarting, a command that could not be written, a counter going
 * backwards without a sender restart, and the auditor's own two checks of the safe state. A flaw makes the recorder write the seconds before it to the card. */
bool isFlaw(const std::string& kind);

class Auditor {
public:
    /* Looks at the region at `nowMs` and appends the events that happened since the last call. The first call only takes the baseline (and reports `attached`). */
    void observe(const sdv::core::Region& region, uint64_t nowMs, std::vector<Event>& events);

    /* One line with the counters as the auditor last saw them, for the periodic summary. */
    std::string summary(uint64_t nowMs) const;

    /* The same figures as the summary, as the compact line the recorder keeps every 100 ms so that the seconds before a flaw show how things were moving. */
    std::string trace() const;

private:
    struct Source {
        bool seen = false;
        bool stale = false;
        uint32_t lastCounter = 0U;
    };
    struct Snapshot {
        uint64_t accepted = 0U;
        uint64_t framesMissing = 0U;
        uint64_t senderRestarts = 0U;
        uint64_t commandsSent = 0U;
        uint64_t commandFailures = 0U;
        std::array<uint64_t, sdv::core::kRejectCount> rejected{};
    };

    void checkCounters(const sdv::core::Region& region, uint64_t nowMs, std::vector<Event>& events);
    void checkSources(const sdv::core::Region& region, uint64_t nowMs, std::vector<Event>& events);
    void checkCore(const sdv::core::Region& region, uint64_t nowMs, std::vector<Event>& events);
    void checkTag(const sdv::core::Region& region, uint64_t nowMs, std::vector<Event>& events);
    uint16_t activeTag() const noexcept;   // for the summary and the trace: the tag of the first unit that carries one, else 0
    template <typename T>
    uint64_t ageMs(const sdv::core::Slot<T>& slot, uint64_t nowMs, Source& source, const char* name, uint64_t limitMs, std::vector<Event>& events, uint32_t counterOf(const T&));

    bool attached_ = false;
    Snapshot last_{};
    Source vehicle_{};
    Source drive_{};
    Source remote_{};
    Source gateway_{};
    uint64_t lastRestarts_ = 0U;
    uint32_t lastMode_ = 0U;
    uint64_t lastAdvanceMs_ = 0U;
    uint64_t commandTotalAtLastAdvance_ = 0U;
    bool sawCommands_ = false;
    bool stalled_ = false;
    std::array<uint16_t, 3> lastTags_{};   // per unit the core accepts frames from (gateway, vehicle, remote): each has its own test tag
    uint64_t vehicleAgeMs_ = 0U;
    uint64_t driveAgeMs_ = 0U;
    uint64_t remoteAgeMs_ = 0U;
    bool inputsAbsent_ = true;
    uint64_t badSinceMs_ = 0U;
    bool badFlag_ = false;
    bool missingReported_ = false;
    uint64_t goodModeSinceMs_ = 0U;
    bool stuckReported_ = false;
};

}  // namespace sdv::auditor
#endif
