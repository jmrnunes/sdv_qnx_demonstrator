#include "report.hpp"

#include <cstdio>

namespace sdv::injection {

namespace {

constexpr std::size_t kLineSize = 400U;
constexpr std::size_t kTimeSize = 16U;

/* A time of a result in seconds, or "-" if the result has none. */
void timeText(bool present, std::uint32_t ms, char (&out)[kTimeSize]) noexcept
{
    if (present) {
        std::snprintf(out, kTimeSize, "%.3f s", static_cast<double>(ms) / 1000.0);
    } else {
        std::snprintf(out, kTimeSize, "-");
    }
}

const char* groupName(Group group) noexcept
{
    for (const GroupInfo& info : kGroups) {
        if (info.group == group) {
            return info.name;
        }
    }
    return "-";
}

const char* verdictName(Verdict verdict) noexcept
{
    switch (verdict) {
        case Verdict::Pass:
            return "PASS";
        case Verdict::Fail:
            return "FAIL";
        case Verdict::NotRun:
            break;
    }
    return "NOT RUN";
}

void markdown(Output& out, const char* text) noexcept
{
    out.write(text);
    out.write("\r\n");
}

}  // namespace

void Report::add(const Event& event) noexcept
{
    if ((event.kind != EventKind::Finished) || (event.test == nullptr)) {
        return;
    }
    results_[total_ % kCapacity] = event;
    ++total_;
    switch (event.verdict) {
        case Verdict::Pass:
            ++passed_;
            break;
        case Verdict::Fail:
            ++failed_;
            break;
        case Verdict::NotRun:
            ++notRun_;
            break;
    }
}

void Report::print(Output& out, std::uint32_t nowMs) const noexcept
{
    char line[kLineSize];
    out.write("\r\n");
    markdown(out, kReportBegin);
    markdown(out, "# Fault injection report");
    markdown(out, "");
    std::snprintf(line, sizeof(line), "Injector board running for %lu s. Results since it started: %lu (passed %lu, failed %lu, not run %lu).",
                  static_cast<unsigned long>(nowMs / 1000U), static_cast<unsigned long>(total_), static_cast<unsigned long>(passed_),
                  static_cast<unsigned long>(failed_), static_cast<unsigned long>(notRun_));
    markdown(out, line);
    const std::uint32_t first = (total_ > kCapacity) ? (total_ - static_cast<std::uint32_t>(kCapacity)) : 0U;
    if (first != 0U) {
        std::snprintf(line, sizeof(line), "The first %lu results are no longer kept and are not in the table.", static_cast<unsigned long>(first));
        markdown(out, line);
    }
    for (std::uint32_t n = first; n < total_;) {   // the chaos runs among the results, so that each can be repeated
        const std::uint32_t seed = results_[n % kCapacity].seed;
        std::uint32_t end = n + 1U;
        while ((end < total_) && (results_[end % kCapacity].seed == seed)) {
            ++end;
        }
        if (seed != 0U) {
            std::snprintf(line, sizeof(line), "Runs %lu to %lu are a chaos run with seed %lu (run -c %lu <tests>).", static_cast<unsigned long>(n + 1U),
                          static_cast<unsigned long>(end), static_cast<unsigned long>(seed), static_cast<unsigned long>(seed));
            markdown(out, line);
        }
        n = end;
    }
    markdown(out, "");
    markdown(out, "A result is about the safety core's drive commands only, as the injector board received them. It does not show that a damaged or repeated frame");
    markdown(out, "was refused, or why: that is in the auditor's record on the Pi. Times are from the start of the test. The rows are those of the failure analysis");
    markdown(out, "(docs/safety/fmea.csv). A rule says what the analysis requires, so a test of something not built yet fails. The time limits are fault tolerant time");
    markdown(out, "intervals of the hazard analysis, a draft estimate; they are compared with when the core's command arrived, not with the vehicle's reaction.");
    markdown(out, "");
    markdown(out, "| Run | Test | Group | Name | Analysis rows | Passes if | Result | Safe state after | Normal again after | Rear after | Longest gap | Frames affected | Pi reported | Reason |");
    markdown(out, "|---|---|---|---|---|---|---|---|---|---|---|---|---|---|");
    for (std::uint32_t n = first; n < total_; ++n) {
        const Event& result = results_[n % kCapacity];
        const bool judged = result.verdict != Verdict::NotRun;
        char safeAfter[kTimeSize];
        char normalAfter[kTimeSize];
        timeText(judged && result.safeStateSeen, result.safeStateAfterMs, safeAfter);
        timeText(judged && result.safeStateSeen && (result.normalAfterMs != 0U), result.normalAfterMs, normalAfter);
        char rearAfter[kTimeSize];
        timeText(judged && result.rearActed, result.rearAfterMs, rearAfter);
        char longestGap[kTimeSize];
        timeText(result.longestGapMs != 0U, result.longestGapMs, longestGap);
        const char* const piReported = (result.test->piFault == PiFault::None) ? "-" : (result.piReported ? "yes" : "no");
        std::snprintf(line, sizeof(line), "| %lu | %u | %s | %s | %s | %s | %s | %s | %s | %s | %s | %lu | %s | %s |", static_cast<unsigned long>(n + 1U),
                      static_cast<unsigned>(result.test->id), groupName(result.test->group), result.test->name, result.test->rows, result.test->criterion,
                      verdictName(result.verdict), safeAfter, normalAfter, rearAfter, longestGap, static_cast<unsigned long>(result.framesAffected), piReported,
                      (result.verdict == Verdict::Pass) ? "-" : result.reason);
        markdown(out, line);
    }
    markdown(out, kReportEnd);
}

}  // namespace sdv::injection
