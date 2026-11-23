/* The flaw recorder (qnx/auditor/README.md, docs/architecture/auditor.md section 5; C++17, no operating system calls, so the laptop test uses the same code).
 * Keeps the last few seconds of the auditor's lines in memory. When a line is marked as a flaw it asks the caller to open a file and gives it those seconds, then
 * keeps asking for every later line until things have been quiet for a while, so that one burst of related flaws (a stalled core, then its missing safe state)
 * ends up in one file. It does the bookkeeping only: the files are opened, written and synced by the caller (main.cpp).
 *
 * Times are the host's monotonic clock in ms, the same as the auditor's lines. */
#ifndef SDV_AUDITOR_FLAW_RECORDER_HPP
#define SDV_AUDITOR_FLAW_RECORDER_HPP

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace sdv::auditor {

constexpr uint64_t kPreFlawMs = 5000U;      // how much of what happened before the flaw goes into the file
constexpr uint64_t kQuietMs = 5000U;        // a file is closed after this long without another flaw
constexpr uint64_t kEpisodeMaxMs = 60000U;  // and never kept open longer than this, so a flapping fault cannot grow one file without end
constexpr size_t kMaxDumpFiles = 20U;       // per run of the auditor; further flaws stay in the normal log only

/* What the caller must do after a call, in this order: close the current file, open a new one named `name`, write `lines` (to the new file if one was opened, else
 * to the current one), and sync the file if `sync` is set. `skipped` means a flaw came but the limit on files was reached. */
struct DumpAction {
    bool close = false;
    bool open = false;
    bool skipped = false;
    bool sync = false;
    std::string name;
    std::vector<std::string> lines;
};

class FlawRecorder {
public:
    /* Records `line` (a complete line, without the end of line). `flaw` marks the line that starts or extends a dump. */
    void add(uint64_t nowMs, const std::string& line, bool flaw, DumpAction& action);

    /* Time passing with no line: closes the current file when it has been quiet for long enough. Called every cycle. */
    void tick(uint64_t nowMs, DumpAction& action);

    /* The file being written is closed because the auditor stops. */
    void finish(DumpAction& action);

    bool dumping() const { return dumping_; }
    size_t filesOpened() const { return opened_; }

private:
    struct Entry {
        uint64_t hostMs = 0U;
        std::string line;
    };

    std::deque<Entry> ring_;
    bool dumping_ = false;
    uint64_t lastFlawMs_ = 0U;
    uint64_t openedAtMs_ = 0U;
    size_t opened_ = 0U;
};

}  // namespace sdv::auditor
#endif
