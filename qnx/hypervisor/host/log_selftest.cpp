/* Native test of the record shown by the guest's Logs application (C++17): the auditor's lines turned into lines on the board (log_board.hpp), written into a
 * region and read back as the guest reads it (../ui/guest/log_reader.hpp).
 *   log_selftest              runs the checks
 *   log_selftest <record>     prints the lines the screen would hold for an auditor's record, for looking at */
#include <cstdint>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>

#include "../ui/guest/log_reader.hpp"
#include "log_board.hpp"
#include "test_requests.hpp"
#include "../ui/guest/logs.hpp"

namespace {

using sdv::host::LogBoard;
using sdv::host::LogWriter;
using sdv::ui::LogBook;
using sdv::ui::LogReader;

int failures = 0;

void check(bool good, const char* what)
{
    std::cout << (good ? "PASS  " : "FAIL  ") << what << '\n';
    failures += good ? 0 : 1;
}

bool has(const LogBoard& board, uint32_t number, uint32_t level, const char* text)
{
    const sdv::host::BoardLine& line = board.line(number);
    const bool good = (line.number == number) && (line.level == level) && (line.text.find(text) != std::string::npos);
    if (!good) {
        std::cout << "      line " << number << " is level " << line.level << ": '" << line.text << "'\n";
    }
    return good;
}

void testKinds()
{
    const auto board = std::make_unique<LogBoard>();
    board->feed("1000\tattached\tregion version 9; accepted 0");
    board->feed("1100\tsummary\taccepted 3, missing 0");
    board->feed("not a line of the record");
    check((board->count() == 1U) && has(*board, 1U, SHM_LOG_PLAIN, "attached: region version 9"), "lines: a plain event; summaries and what is not a line are left out");
    board->feed("2000\ttest_tag\t0 -> 4 at unit 2 type 3 counter 5 sender time 9 ms (joins to the injection record)");
    board->feed("2020\ttest_tag\t0 -> 4 at unit 1 type 1 counter 5 sender time 9 ms (joins to the injection record)");
    check((board->count() == 3U) && has(*board, 2U, SHM_LOG_INJECTED, "TEST 4  Vehicle silent") && has(*board, 3U, SHM_LOG_INJECTED, "injected: no vehicle frames, 3 s") &&
              (board->test() == 4U),
          "test: announced once, by its name and what is injected, when its code first shows");
    board->feed("2600\tsource_stale\tsource=vehicle age 520 ms (limit 500 ms)");
    board->feed("2620\tcommand_mode\tnormal -> vehicle stale");
    board->feed("5000\tsource_fresh\tsource=vehicle age 3 ms");
    board->feed("6000\tcommand_mode\tvehicle stale -> normal");
    check(has(*board, 4U, SHM_LOG_REACTION, "vehicle state lost (520 ms old)") && has(*board, 5U, SHM_LOG_REACTION, "SAFE STATE (vehicle stale)") &&
              has(*board, 6U, SHM_LOG_RECOVERY, "vehicle state back") && has(*board, 7U, SHM_LOG_RECOVERY, "normal again"),
          "reaction in its level, return to normal in its own");
    board->feed("7000\ttest_tag\t4 -> 0 at unit 2 type 3 counter 9 sender time 9 ms (joins to the injection record)");
    check((board->count() == 7U) && (board->test() == 4U), "test: not over while a unit still shows its code");
    board->feed("7020\ttest_tag\t4 -> 0 at unit 1 type 1 counter 9 sender time 9 ms (joins to the injection record)");
    check((board->count() == 8U) && has(*board, 8U, SHM_LOG_PLAIN, "test 4 ended") && (board->test() == 0U), "test: over when no unit shows it");
    for (uint32_t i = 0U; i < 100U; ++i) {
        const std::string at = std::to_string(8000U + (i * 20U));
        board->feed(at + "\trefused\treason=[bad CRC] +2 (total " + std::to_string(2U * (i + 1U)) + ")");
        board->feed(at + "\tframes_missing\t+2 (total " + std::to_string(2U * (i + 1U)) + ")");
    }
    check((board->count() == 10U) && has(*board, 9U, SHM_LOG_REACTION, "frame refused: bad CRC  x200  (total 200)") && has(*board, 10U, SHM_LOG_REACTION, "frames missing  x200"),
          "a flood: counted on its lines, two kinds in turn included");
    board->feed("20000\trefused\treason=[bad CRC] +1 (total 201)");
    check((board->count() == 11U) && has(*board, 11U, SHM_LOG_REACTION, "x1  (total 201)"), "after a pause it is a new line");
    board->feed("20010\ttest_tag\t0 -> 19 at unit 1 type 1 counter 5 sender time 9 ms");
    board->feed("20020\trefused\treason=[bad CRC] +1 (total 202)");
    check((board->count() == 14U) && has(*board, 14U, SHM_LOG_REACTION, "x1  (total 202)"), "what follows the start of a test is counted below it, not on a line from before");
    board->feed("21000\tcore_stalled\tno command written for 260 ms");
    board->feed("21500\tcore_resumed\tcommands are being written again");
    board->feed("22000\tguest_restarted\tby the guardian, restart 1, reason 2");
    check(has(*board, 15U, SHM_LOG_FLAW, "FLAW  core stalled: no command") && has(*board, 16U, SHM_LOG_RECOVERY, "commands are being written") &&
              has(*board, 17U, SHM_LOG_REACTION, "restarted Linux (restart 1): its frames stopped"),
          "a flaw stands apart; the guardian's restart with its reason in words");
    board->feed("22001\tguardian_told\trestart 1, reason 2");
    board->feed("22002\tguardian_subscribed\tits notices come by message passing");
    board->feed("22003\tguardian_unsubscribed\tthe guardian is not answering");
    check(board->count() == 17U, "the guardian's notices by message passing are not shown: they repeat the restart above");
}

/* The losses of a radio link without acknowledgement: one at a time outside tests they are only counted. */
void testSingleLosses()
{
    const auto board = std::make_unique<LogBoard>();
    board->feed("1000\tframes_missing\t+1 (total 1)");
    board->feed("5000\tframes_missing\t+1 (total 2)");
    check((board->count() == 0U) && (board->singles() == 2U), "losses: one at a time outside tests, counted and not a line");
    board->feed("9000\tframes_missing\t+2 (total 4)");
    check((board->count() == 1U) && has(*board, 1U, SHM_LOG_REACTION, "frames missing  x2  (total 4)") && (board->singles() == 2U), "losses: two or more at once are a line");
    board->feed("20000\ttest_tag\t0 -> 4 at unit 1 type 1 counter 5 sender time 9 ms");
    board->feed("20100\tframes_missing\t+1 (total 5)");
    check((board->count() == 4U) && has(*board, 4U, SHM_LOG_REACTION, "frames missing  x1") && (board->singles() == 2U), "losses: during a test every one is a line");
    board->feed("23000\ttest_tag\t4 -> 0 at unit 1 type 1 counter 9 sender time 9 ms");
    board->feed("30000\tframes_missing\t+1 (total 6)");
    check((board->count() == 5U) && (board->singles() == 3U), "losses: after the test, counted again");
    board->clear();
    check(board->singles() == 0U, "losses: a record started anew starts the count anew");
}

bool same(const LogBoard& board, const LogBook& book)
{
    bool good = (book.count == board.count()) && (book.test == board.test()) && (book.singles == board.singles());
    for (uint32_t n = 1U; n <= board.count(); ++n) {
        const sdv::host::BoardLine& line = board.line(n);
        if (line.number == 0U) {
            continue;   // no longer kept
        }
        const sdv::ui::LogLine& held = book.lines[(n - 1U) % SHM_LOG_CAP];
        good = good && (held.number == n) && (held.level == line.level) && (held.timeMs == line.timeMs) && (line.text == held.text.data());
    }
    return good;
}

void testRegion()
{
    const auto board = std::make_unique<LogBoard>();
    const auto region = std::make_unique<shm_log>();
    const auto book = std::make_unique<LogBook>();
    LogReader reader(*region);
    const auto writer = std::make_unique<LogWriter>();
    reader.read(0.0, *book);
    check((region->magic == SHM_LOG_MAGIC) && !book->heard && (book->count == 0U), "region: the guest marks it ready; nothing is shown before the host writes");
    writer->reset(7U);
    board->feed("1000\tattached\tx");
    board->feed("1100\trefused\treason=[bad CRC] +1 (total 1)");
    writer->write(*board, *region);
    reader.read(0.1, *book);
    check(book->heard && same(*board, *book), "region: the lines arrive as written");
    board->feed("1120\trefused\treason=[bad CRC] +4 (total 5)");
    writer->write(*board, *region);
    reader.read(0.2, *book);
    check(same(*board, *book), "region: a line counted again arrives again");
    board->feed("1130\tframes_missing\t+1 (total 1)");
    writer->write(*board, *region);
    reader.read(0.25, *book);
    check((book->singles == 1U) && same(*board, *book), "region: the count of single losses arrives");
    for (uint32_t i = 0U; i < (SHM_LOG_CAP + 40U); ++i) {
        board->feed(std::to_string(2000U + (i * 10000U)) + "\tdump_opened\tflaw_" + std::to_string(i));
    }
    writer->write(*board, *region);
    reader.read(0.3, *book);
    check(same(*board, *book) && (board->line(1U).number == 0U), "region: after more lines than are kept, the newest are held");
    reader.read(2.0, *book);
    check(!book->heard && (book->count == board->count()), "region: a host that stops is noticed and the lines stay");
    const auto second = std::make_unique<LogBoard>();
    second->feed("10\tauditor_started\twaiting");
    writer->reset(9U);
    writer->write(*second, *region);
    reader.read(2.1, *book);
    check((book->count == 1U) && (book->restarts == 2U) && same(*second, *book) && (book->lines[1].number == 0U), "region: a record started anew replaces what was held");
}

int print(const char* path)
{
    std::ifstream in(path);
    if (!in) {
        std::cerr << "cannot read " << path << '\n';
        return 2;
    }
    const auto board = std::make_unique<LogBoard>();
    uint32_t printed = 0U;
    std::string record;
    const char* const levels[] = {"      ", "INJECT", "react ", "back  ", "FLAW  "};
    while (std::getline(in, record)) {
        board->feed(record);
        while ((printed + sdv::host::kRepeatLines) < board->count()) {
            ++printed;
            std::cout << levels[board->line(printed).level] << "  " << board->line(printed).text << '\n';
        }
    }
    while (printed < board->count()) {
        ++printed;
        std::cout << levels[board->line(printed).level] << "  " << board->line(printed).text << '\n';
    }
    return 0;
}

}  // namespace

/* From a button of the Logs application to the word the safety core reads. */
void testButtons()
{
    sdv::ui::LogsApp app;
    std::uint32_t word = 0U;
    const bool none = !app.takeRequest(word);
    static_cast<void>(app.touchDown(sdv::ui::kStressX + 5, sdv::ui::kAskY + 5));
    std::uint32_t stress = 0U;
    const bool pressed = app.takeRequest(stress) && ((stress & 0xFFU) == SHM_LOG_ASK_STRESS) && !app.takeRequest(word);
    static_cast<void>(app.touchDown(sdv::ui::kRunX + 5, sdv::ui::kAskY + 5));
    std::uint32_t run = 0U;
    check(none && pressed && app.takeRequest(run) && ((run & 0xFFU) == SHM_LOG_ASK_RUN) && (run != stress), "buttons: each press is a request of its own, handed out once");
    sdv::host::TestRequests host;
    const bool old = !host.take(run, 1000U, word);
    const bool passed = host.take(stress, 2000U, word) && ((word & 0xFFU) == SHM_LOG_ASK_STRESS);
    const std::uint32_t first = word;
    const bool soon = !host.take(run + 0x100U, 2500U, word) && host.take(run + 0x100U, 3200U, word) && (word != first);
    const bool unknown = !host.take(0x500U + 9U, 9000U, word) && !host.take(0x500U + 9U, 12000U, word);
    check(old && passed && soon && unknown, "requests: what is there at first is old; only new and known ones pass, at most one a second");
    const bool startsOn = !app.emergencyOff();
    static_cast<void>(app.touchDown(sdv::ui::kAebX + 5, sdv::ui::kAskY + 5));
    std::uint32_t off = 0U;
    const bool asksOff = app.takeRequest(off) && ((off & 0xFFU) == SHM_LOG_ASK_AEB_OFF) && app.emergencyOff();
    static_cast<void>(app.touchDown(sdv::ui::kAebX + 5, sdv::ui::kAskY + 5));
    std::uint32_t on = 0U;
    const bool asksOn = app.takeRequest(on) && ((on & 0xFFU) == SHM_LOG_ASK_AEB_ON) && !app.emergencyOff();
    check(startsOn && asksOff && asksOn, "buttons: the AEB button asks emergency braking off, then on again, and shows what was asked");
    const bool offPasses = host.take(off, 20000U, word) && ((word & 0xFFU) == SHM_LOG_ASK_AEB_OFF);
    const bool onPasses = host.take(on, 21500U, word) && ((word & 0xFFU) == SHM_LOG_ASK_AEB_ON);
    const bool beyond = !host.take(0x900U + 5U, 30000U, word);
    check(offPasses && onPasses && beyond, "requests: emergency braking off and on pass to the core; a word beyond them does not");
}

int main(int argc, char** argv)
{
    if (argc > 1) {
        return print(argv[1]);
    }
    testKinds();
    testSingleLosses();
    testRegion();
    testButtons();
    std::cout << (failures == 0 ? "all checks passed" : "FAILED") << '\n';
    return failures == 0 ? 0 : 1;
}
