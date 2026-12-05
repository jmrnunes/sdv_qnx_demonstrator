/* Turns the auditor's record into the lines the guest's Logs application shows (C++17, no operating system calls, so the laptop test uses it). Development builds
 * only. log_view.cpp reads the record and writes the lines into the guest's region (tests/shm_log.h).
 *
 * Each event becomes a line with a level, which is its colour on the screen: a failure a test injects (named from the test catalogue, injection/catalogue.hpp,
 * when the record shows the test's code), how the system reacts, its return to normal, a flaw, or plain. The auditor's periodic summaries are left out. An event
 * that repeats within a short time (a refused frame, for one) is counted on its line, so that a flood does not push everything else out of sight; never on a line
 * from before the last start or end of a test. A message lost on its own while no test runs, which a radio link without acknowledgement does now and then, gets no
 * line: it is only counted (singles()). Two or more lost at once, and every loss during a test, are lines like the rest. The auditor's record keeps all of them. */
#ifndef SDV_HOST_LOG_BOARD_HPP
#define SDV_HOST_LOG_BOARD_HPP
#include <array>
#include <cstdint>
#include <string>

#include "../tests/shm_log.h"

namespace sdv::host {

constexpr uint64_t kRepeatMs = 3000U;     // an event of the same kind within this long of its last is counted on the same line ...
constexpr uint32_t kRepeatLines = 4U;     // ... if that line is among the newest few
constexpr std::size_t kLineBytes = SHM_LOG_WORDS * 4U;

struct BoardLine {
    uint32_t number = 0U;     // 0: empty
    uint32_t level = SHM_LOG_PLAIN;
    uint64_t timeMs = 0U;     // when it first happened
    uint64_t lastMs = 0U;     // and last
    std::string text;
    std::string key;          // what counts as the same event again; empty: never counted together
    uint64_t times = 0U;      // events counted on the line
    uint32_t revision = 0U;   // goes up with every change of the line
};

class LogBoard {
public:
    /* One line of the auditor's record: time in ms, a tab, the kind, a tab, the detail. What does not have that form is ignored. */
    void feed(const std::string& record);

    /* Drops every line: the record started anew. */
    void clear();

    uint32_t count() const noexcept { return count_; }
    uint32_t test() const noexcept { return active_; }
    /* The messages lost one at a time while no test ran, which are not lines. */
    uint32_t singles() const noexcept { return singles_; }
    /* Line `number`, from 1 to count(); the oldest that are no longer kept come back empty. */
    const BoardLine& line(uint32_t number) const noexcept;
    const BoardLine& slot(std::size_t index) const noexcept { return lines_[index]; }

private:
    void add(uint64_t timeMs, uint32_t level, const std::string& text, const std::string& key = std::string(), uint64_t times = 1U);
    BoardLine* repeatOf(const std::string& key, uint64_t timeMs) noexcept;
    void counted(uint64_t timeMs, uint32_t level, const std::string& what, const std::string& detail);
    void testTag(uint64_t timeMs, const std::string& detail);

    std::array<BoardLine, SHM_LOG_CAP> lines_{};
    uint32_t count_ = 0U;
    uint32_t revision_ = 0U;
    uint32_t active_ = 0U;                  // the test that is running
    uint32_t singles_ = 0U;
    uint32_t testLine_ = 0U;                // the last line that began or ended a test: nothing is counted on a line before it
    std::array<uint32_t, 3> tags_{};        // per unit: the test code in its last frame the auditor saw
};

/* Writes into the guest's region what of the board it does not hold yet. Call reset() before the first write into a region. */
class LogWriter {
public:
    /* `generation` must be non-zero and differ from that of a writer before. */
    void reset(uint32_t generation) noexcept;
    void write(const LogBoard& board, shm_log& region) noexcept;

private:
    std::array<uint32_t, SHM_LOG_CAP> written_{};   // the revision of each slot as it is in the region
    uint32_t generation_ = 1U;
    bool fresh_ = false;                            // set by reset()
};

}  // namespace sdv::host
#endif
