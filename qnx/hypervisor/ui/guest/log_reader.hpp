/* The record as the host gives it to this guest (tests/shm_log.h; C++17, no operating system calls, so the laptop test uses it too), kept in the Logs
 * application's book. Development builds only. */
#ifndef SDV_GUEST_LOG_READER_HPP
#define SDV_GUEST_LOG_READER_HPP
#include <array>
#include <cstdint>

#include "logs.hpp"

namespace sdv::ui {

class LogReader {
public:
    static constexpr double kSilentS = 1.0;   // a host that has not written for this long is not writing

    /* The region must outlive the reader; it is marked as ready for the host. */
    explicit LogReader(shm_log& region) noexcept;

    /* Brings `book` up to date at `now` (seconds, any steady clock). What the book holds stays when the host stops. */
    void read(double now, LogBook& book) noexcept;

    /* Puts the application's request where the host reads it. */
    void ask(std::uint32_t word) noexcept { region_.request = word; }

private:
    shm_log& region_;
    std::array<std::uint32_t, SHM_LOG_CAP> taken_{};   // the sequence of each entry as the book holds it
    std::uint32_t generation_{0U};
    std::uint32_t beat_{0U};
    double beatAt_{0.0};
    bool heard_{false};
};

}  // namespace sdv::ui
#endif
