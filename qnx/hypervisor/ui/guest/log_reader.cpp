/* See log_reader.hpp. */
#include "log_reader.hpp"

#include <atomic>

namespace sdv::ui {

LogReader::LogReader(shm_log& region) noexcept : region_(region)
{
    region_.magic = SHM_LOG_MAGIC;
}

void LogReader::read(double now, LogBook& book) noexcept
{
    const std::uint32_t generation = region_.generation;
    if (generation != generation_) {   // the host started the record anew
        generation_ = generation;
        taken_ = {};
        const std::uint32_t restarts = book.restarts + 1U;
        book.lines = {};
        book.count = 0U;
        book.test = 0U;
        book.singles = 0U;
        book.restarts = restarts;
    }
    const std::uint32_t beat = region_.beat;
    if ((generation_ != 0U) && (beat != beat_)) {
        beat_ = beat;
        beatAt_ = now;
        heard_ = true;
    }
    book.heard = heard_ && ((now - beatAt_) <= kSilentS);
    const std::uint32_t count = region_.count;
    std::atomic_thread_fence(std::memory_order_seq_cst);
    for (std::size_t i = 0U; i < SHM_LOG_CAP; ++i) {
        const shm_log_entry& entry = region_.ring[i];
        const std::uint32_t before = entry.sequence;
        if (((before & 1U) != 0U) || (before == taken_[i])) {
            continue;   // being written, or already held
        }
        std::atomic_thread_fence(std::memory_order_seq_cst);
        LogLine line;
        line.number = entry.number;
        line.level = entry.level;
        line.timeMs = entry.time_ms;
        for (std::size_t word = 0U; word < SHM_LOG_WORDS; ++word) {
            const std::uint32_t value = entry.text[word];
            for (std::size_t byte = 0U; byte < 4U; ++byte) {
                line.text[(word * 4U) + byte] = static_cast<char>((value >> (8U * byte)) & 0xFFU);
            }
        }
        line.text.back() = '\0';
        std::atomic_thread_fence(std::memory_order_seq_cst);
        if (entry.sequence == before) {
            book.lines[i] = line;
            taken_[i] = before;
        }
    }
    book.count = count;
    book.test = region_.test;
    book.singles = region_.singles;
}

}  // namespace sdv::ui
