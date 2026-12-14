#include "log_board.hpp"

#include <atomic>
#include <cstdlib>
#include <cstring>

#include "../../../injection/catalogue.hpp"
#include "../../auditor/auditor.hpp"
#include "../../guardian/guardian_logic.hpp"

namespace sdv::host {

namespace {

/* The value that follows `before` in `text`, up to `after` (or to the end); empty if `before` is not there. */
std::string between(const std::string& text, const char* before, const char* after)
{
    const std::size_t at = text.find(before);
    if (at == std::string::npos) {
        return std::string();
    }
    const std::size_t from = at + std::strlen(before);
    const std::size_t to = (after[0] == '\0') ? std::string::npos : text.find(after, from);
    return text.substr(from, (to == std::string::npos) ? std::string::npos : (to - from));
}

uint64_t number(const std::string& text)
{
    return std::strtoull(text.c_str(), nullptr, 10);
}

std::string sourceName(const std::string& source)
{
    if (source == "vehicle") {
        return "vehicle state";
    }
    if (source == "drive") {
        return "vehicle drive state";
    }
    if (source == "remote") {
        return "remote demands";
    }
    if (source == "gateway") {
        return "gateway status";
    }
    return source;
}

const char* guardianReason(uint64_t reason)
{
    using sdv::guardian::Reason;
    switch (static_cast<Reason>(reason)) {
        case Reason::NoFirstFrame: return "it drew nothing after its start";
        case Reason::FramesStopped: return "its frames stopped";
        case Reason::OverBudget: return "over its processor budget";
        case Reason::None: break;
    }
    return "no reason given";
}

std::string spaced(std::string kind)
{
    for (char& c : kind) {
        if (c == '_') {
            c = ' ';
        }
    }
    return kind;
}

}  // namespace

void LogBoard::clear()
{
    lines_ = {};
    count_ = 0U;
    active_ = 0U;
    singles_ = 0U;
    testLine_ = 0U;
    tags_ = {};
}

const BoardLine& LogBoard::line(uint32_t wanted) const noexcept
{
    static const BoardLine none{};
    const BoardLine& found = lines_[(wanted - 1U) % SHM_LOG_CAP];
    return ((wanted != 0U) && (found.number == wanted)) ? found : none;
}

void LogBoard::add(uint64_t timeMs, uint32_t level, const std::string& text, const std::string& key, uint64_t times)
{
    ++count_;
    BoardLine& slot = lines_[(count_ - 1U) % SHM_LOG_CAP];
    slot.number = count_;
    slot.level = level;
    slot.timeMs = timeMs;
    slot.lastMs = timeMs;
    slot.text = text.substr(0U, kLineBytes - 1U);
    slot.key = key;
    slot.times = times;
    slot.revision = ++revision_;
}

BoardLine* LogBoard::repeatOf(const std::string& key, uint64_t timeMs) noexcept
{
    for (uint32_t back = 0U; (back < kRepeatLines) && (back < count_); ++back) {
        BoardLine& slot = lines_[(count_ - 1U - back) % SHM_LOG_CAP];
        if ((slot.number > testLine_) && (slot.key == key) && ((timeMs - slot.lastMs) <= kRepeatMs)) {
            return &slot;
        }
    }
    return nullptr;
}

/* An event the auditor reports as "+N (total M)": the N are summed on one line. */
void LogBoard::counted(uint64_t timeMs, uint32_t level, const std::string& what, const std::string& detail)
{
    const uint64_t more = number(between(detail, "+", " "));
    const std::string total = between(detail, "(total ", ")");
    BoardLine* const same = repeatOf(what, timeMs);
    const uint64_t sum = more + ((same != nullptr) ? same->times : 0U);
    const std::string text = what + "  x" + std::to_string(sum) + "  (total " + total + ")";
    if (same == nullptr) {
        add(timeMs, level, text, what, sum);
        return;
    }
    same->times = sum;
    same->lastMs = timeMs;
    same->text = text.substr(0U, kLineBytes - 1U);
    same->revision = ++revision_;
}

/* "A -> B at unit U ...": the test code in a unit's frames changed. The test that runs is announced once, whichever unit shows it first, and is over when no
 * unit shows it any more. */
void LogBoard::testTag(uint64_t timeMs, const std::string& detail)
{
    const uint64_t tag = number(between(detail, "-> ", " "));
    const uint64_t unit = number(between(detail, "at unit ", " "));
    if (unit >= tags_.size()) {
        return;
    }
    tags_[unit] = static_cast<uint32_t>(tag);
    uint32_t next = static_cast<uint32_t>(tag);
    if (next == 0U) {
        for (const uint32_t other : tags_) {
            if ((other != 0U) && ((next == 0U) || (other == active_))) {
                next = other;
            }
        }
    }
    if (next == active_) {
        return;
    }
    if ((next == 0U) || (tag == 0U)) {
        add(timeMs, SHM_LOG_PLAIN, "test " + std::to_string(active_) + " ended");
        testLine_ = count_;
    }
    active_ = next;
    if ((next == 0U) || (tag == 0U)) {
        return;
    }
    const sdv::injection::Test* const test = sdv::injection::findTest(static_cast<uint16_t>(next));
    if (test == nullptr) {
        add(timeMs, SHM_LOG_INJECTED, "TEST " + std::to_string(next) + " started");
        testLine_ = count_;
        return;
    }
    add(timeMs, SHM_LOG_INJECTED, "TEST " + std::to_string(next) + "  " + test->name);
    add(timeMs, SHM_LOG_INJECTED, std::string("    injected: ") + test->detail);
    testLine_ = count_;
}

void LogBoard::feed(const std::string& record)
{
    const std::size_t first = record.find('\t');
    const std::size_t second = (first == std::string::npos) ? std::string::npos : record.find('\t', first + 1U);
    if ((second == std::string::npos) || (first == 0U)) {
        return;
    }
    const uint64_t timeMs = number(record.substr(0U, first));
    const std::string kind = record.substr(first + 1U, second - first - 1U);
    const std::string detail = record.substr(second + 1U);
    if ((kind == "summary") || (kind == "guardian_told") || (kind == "guardian_subscribed") || (kind == "guardian_unsubscribed")) {
        return;   // the guardian's notices by message passing repeat guest_restarted and guest_off, which are shown; they stay in the record
    }
    if (kind == "test_tag") {
        testTag(timeMs, detail);
    } else if (kind == "refused") {
        counted(timeMs, SHM_LOG_REACTION, "frame refused: " + between(detail, "reason=[", "]"), detail);
    } else if (kind == "frames_missing") {
        if ((active_ == 0U) && (number(between(detail, "+", " ")) == 1U)) {
            ++singles_;
        } else {
            counted(timeMs, SHM_LOG_REACTION, "frames missing", detail);
        }
    } else if (kind == "sender_restart") {
        counted(timeMs, SHM_LOG_REACTION, "a sender restarted", detail);
    } else if (kind == "source_stale") {
        add(timeMs, SHM_LOG_REACTION, sourceName(between(detail, "source=", " ")) + " lost (" + between(detail, "age ", " ms") + " ms old)");
    } else if (kind == "source_fresh") {
        add(timeMs, SHM_LOG_RECOVERY, sourceName(between(detail, "source=", " ")) + " back");
    } else if (kind == "command_mode") {
        const std::string mode = between(detail, "-> ", "");
        if (mode == "normal") {
            add(timeMs, SHM_LOG_RECOVERY, "safety core: normal again");
        } else {
            add(timeMs, SHM_LOG_REACTION, "safety core: SAFE STATE (" + mode + ")");
        }
    } else if (kind == "core_resumed") {
        add(timeMs, SHM_LOG_RECOVERY, "safety core: " + detail);
    } else if (kind == "guest_restarted") {
        add(timeMs, SHM_LOG_REACTION, "partition guardian restarted Linux (restart " + between(detail, "restart ", ",") + "): " + guardianReason(number(between(detail, "reason ", ""))));
    } else if (kind == "guest_off") {
        add(timeMs, SHM_LOG_REACTION, std::string("partition guardian switched Linux off: ") + guardianReason(number(between(detail, "reason ", ""))));
    } else if (sdv::auditor::isFlaw(kind)) {
        const std::string key = "flaw " + kind;
        BoardLine* const same = repeatOf(key, timeMs);
        const std::string text = "FLAW  " + spaced(kind) + ": " + detail;
        if (same == nullptr) {
            add(timeMs, SHM_LOG_FLAW, text, key);
        } else {
            ++same->times;
            same->lastMs = timeMs;
            same->text = ("FLAW  " + spaced(kind) + "  x" + std::to_string(same->times) + ": " + detail).substr(0U, kLineBytes - 1U);
            same->revision = ++revision_;
        }
    } else {
        add(timeMs, SHM_LOG_PLAIN, spaced(kind) + ": " + detail);
    }
}

void LogWriter::reset(uint32_t generation) noexcept
{
    written_.fill(UINT32_MAX);   // every slot is written again, empty ones too: nothing of an earlier writer stays in the region
    generation_ = generation;
    fresh_ = true;
}

void LogWriter::write(const LogBoard& board, shm_log& region) noexcept
{
    if (fresh_) {   // nothing of an earlier writer stays: the count first, so that a reader does not take old entries for new ones
        region.count = 0U;
        std::atomic_thread_fence(std::memory_order_seq_cst);
        region.generation = generation_;
        fresh_ = false;
    }
    for (std::size_t i = 0U; i < SHM_LOG_CAP; ++i) {
        const BoardLine& line = board.slot(i);
        if (line.revision == written_[i]) {
            continue;
        }
        shm_log_entry& entry = region.ring[i];
        const uint32_t sequence = entry.sequence | 1U;
        entry.sequence = sequence;
        std::atomic_thread_fence(std::memory_order_seq_cst);
        entry.number = line.number;
        entry.level = line.level;
        entry.time_ms = static_cast<uint32_t>(line.timeMs);
        for (std::size_t word = 0U; word < SHM_LOG_WORDS; ++word) {
            uint32_t value = 0U;
            for (std::size_t byte = 0U; byte < 4U; ++byte) {
                const std::size_t at = (word * 4U) + byte;
                if (at < line.text.size()) {
                    value |= static_cast<uint32_t>(static_cast<unsigned char>(line.text[at])) << (8U * byte);
                }
            }
            entry.text[word] = value;
        }
        std::atomic_thread_fence(std::memory_order_seq_cst);
        entry.sequence = sequence + 1U;
        written_[i] = line.revision;
    }
    std::atomic_thread_fence(std::memory_order_seq_cst);
    region.count = board.count();
    region.test = board.test();
    region.singles = board.singles();
    region.beat = region.beat + 1U;
}

}  // namespace sdv::host
