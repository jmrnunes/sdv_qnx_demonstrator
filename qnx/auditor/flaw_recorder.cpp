#include "flaw_recorder.hpp"

#include <cstdio>

namespace sdv::auditor {

void FlawRecorder::tick(uint64_t nowMs, DumpAction& action)
{
    if (dumping_ && (((nowMs - lastFlawMs_) > kQuietMs) || ((nowMs - openedAtMs_) > kEpisodeMaxMs))) {
        dumping_ = false;
        action.close = true;
        action.sync = true;   // the caller syncs the file before it closes it
    }
}

void FlawRecorder::add(uint64_t nowMs, const std::string& line, bool flaw, DumpAction& action)
{
    tick(nowMs, action);
    while (!ring_.empty() && ((nowMs - ring_.front().hostMs) > kPreFlawMs)) {
        ring_.pop_front();
    }
    Entry entry;
    entry.hostMs = nowMs;
    entry.line = line;
    ring_.push_back(std::move(entry));

    if (dumping_) {
        action.lines.push_back(line);
        if (flaw) {
            lastFlawMs_ = nowMs;
            action.sync = true;
        }
        return;
    }
    if (!flaw) {
        return;
    }
    if (opened_ >= kMaxDumpFiles) {
        action.skipped = true;
        return;
    }
    char name[48];
    std::snprintf(name, sizeof(name), "flaw_%010llu.tsv", static_cast<unsigned long long>(nowMs));
    dumping_ = true;
    lastFlawMs_ = nowMs;
    openedAtMs_ = nowMs;
    ++opened_;
    action.open = true;
    action.sync = true;
    action.name = name;
    action.lines.clear();
    for (const Entry& e : ring_) {   // the seconds before the flaw, and the flaw's own line last
        action.lines.push_back(e.line);
    }
}

void FlawRecorder::finish(DumpAction& action)
{
    if (dumping_) {
        dumping_ = false;
        action.close = true;
        action.sync = true;
    }
}

}  // namespace sdv::auditor
