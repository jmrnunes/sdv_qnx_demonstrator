/* What the partition guardian decides (README.md; docs/architecture/partition_guardian.md; C++17, no operating system calls, so the laptop test uses it too).
 * It looks at the non-safety guest only: whether it still produces frames and how much processor time its virtual machine takes. A guest beyond either limit is
 * restarted; after kMostRestarts restarts within kRememberMs the next one switches the guest off instead, until the host is restarted. */
#ifndef SDV_GUARDIAN_LOGIC_HPP
#define SDV_GUARDIAN_LOGIC_HPP
#include <array>
#include <cstddef>
#include <cstdint>

namespace sdv::guardian {

constexpr uint64_t kBootMs = 45000U;       // a guest that has just started has this long for its first frame
constexpr uint64_t kStaleMs = 3000U;       // and after that no longer than this between two new frames
constexpr uint64_t kBudgetWindowMs = 10000U;
constexpr uint32_t kBudgetPct = 85U;       // of one processor, over the window; drawing normally the machine took 43 to 46 % (measured on the Pi, 2026-12-03)
constexpr std::size_t kMostRestarts = 3U;
constexpr uint64_t kRememberMs = 300000U;

/* The guest as seen now. */
struct Guest {
    uint32_t pid = 0U;           // its virtual machine's process, 0 if there is none
    bool haveFrame = false;      // its frame region exists and holds a frame
    uint64_t frame = 0U;         // the number of the newest frame
    bool haveCpu = false;        // the processor time could be read
    uint64_t cpuMs = 0U;         // processor time the process has used since it started
};

enum class Reason : uint8_t { None, NoFirstFrame, FramesStopped, OverBudget };
enum class Action : uint8_t { None, Restart, SwitchOff };

struct Decision {
    Action action = Action::None;
    Reason reason = Reason::None;
};

class Guardian {
public:
    /* Call a few times a second. An action is asked for once for a guest process. */
    Decision poll(const Guest& guest, uint64_t nowMs) noexcept;

    std::size_t restarts() const noexcept { return total_; }
    bool switchedOff() const noexcept { return off_; }

private:
    void watch(const Guest& guest, uint64_t nowMs) noexcept;
    Decision act(Reason reason, uint64_t nowMs) noexcept;

    uint32_t pid_ = 0U;
    bool acted_ = false;
    bool drawing_ = false;      // a frame of this process has been seen
    uint64_t startedMs_ = 0U;
    uint64_t frame_ = 0U;
    bool frameSeen_ = false;    // a frame number to compare with
    uint64_t frameMs_ = 0U;
    bool windowOpen_ = false;
    uint64_t windowMs_ = 0U;
    uint64_t windowCpuMs_ = 0U;
    std::array<uint64_t, kMostRestarts> at_{};   // the times of the latest restarts
    std::size_t total_ = 0U;
    bool off_ = false;
};

}  // namespace sdv::guardian
#endif
