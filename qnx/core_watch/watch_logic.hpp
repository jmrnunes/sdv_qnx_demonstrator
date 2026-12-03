/* When the core watch ends the safety core (README.md; C++17, no operating system calls, so the laptop test uses it too). The core is alive as long as its count
 * of commands, sent or failed, moves. A core that exits is started again by the boot script; this is for one that stays and does nothing. */
#ifndef SDV_CORE_WATCH_WATCH_LOGIC_HPP
#define SDV_CORE_WATCH_WATCH_LOGIC_HPP
#include <cstdint>

namespace sdv::watch {

constexpr uint64_t kStallMs = 150U;    // a core that has commanded and then not for this long: it commands at least every 45 ms (control_logic.hpp)
constexpr uint64_t kStartMs = 1000U;   // a core that has just made its region has this long for its first command

/* What is read from the core's region. */
struct Heartbeat {
    bool readable = false;   // there is a region the core has made
    uint32_t pid = 0U;       // the core's process, as it wrote it there
    uint64_t beats = 0U;     // commands sent and commands that failed
};

class CoreWatch {
public:
    /* Call often. Returns the process to end, 0 for none. After that the same silence is judged again only after kStartMs. */
    uint32_t poll(const Heartbeat& seen, uint64_t nowMs) noexcept;

private:
    uint32_t pid_ = 0U;
    uint64_t beats_ = 0U;
    uint64_t sinceMs_ = 0U;   // when the process or its count was last seen to change
    uint64_t limitMs_ = kStartMs;
};

}  // namespace sdv::watch
#endif
