/* The record of the tests run since the injector board started, and the report made of it (docs/architecture/fault_injection.md; C++17, no operating system,
 * no heap). The board cannot write a file on the laptop: it prints the report between two marker lines, as a Markdown text, and the laptop program
 * (esp32/fault_injector/injector_console.py) saves what is between them. */
#ifndef SDV_INJECTION_REPORT_HPP
#define SDV_INJECTION_REPORT_HPP
#include <array>
#include <cstddef>
#include <cstdint>

#include "runner.hpp"
#include "screen.hpp"

namespace sdv::injection {

/* The laptop program looks for these two lines. */
constexpr const char* kReportBegin = "--- report begin ---";
constexpr const char* kReportEnd = "--- report end ---";

class Report {
public:
    static constexpr std::size_t kCapacity = 64U;   // results kept (three runs of all tests and more); after that the oldest goes

    /* Keeps the result of a finished test; any other event is ignored. */
    void add(const Event& event) noexcept;

    bool empty() const noexcept { return total_ == 0U; }

    /* The report with its marker lines; `nowMs` is the board's milliseconds since it started. */
    void print(Output& out, std::uint32_t nowMs) const noexcept;

private:
    /* A result, as the event that carried it. The pointers in it are to constant text and the catalogue. */
    std::array<Event, kCapacity> results_{};   // result number n is at n % kCapacity
    std::uint32_t total_ = 0U;
    std::uint32_t passed_ = 0U;
    std::uint32_t failed_ = 0U;
    std::uint32_t notRun_ = 0U;
};

}  // namespace sdv::injection
#endif
