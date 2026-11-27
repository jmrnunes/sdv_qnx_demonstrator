/* Dummy vehicle: stands in for the vehicle and the remote at the far end of the radio, so that the radio link, the gateway in its production build and the
 * safety core can be tested before the real vehicle and remote exist (docs/plan/three_week_plan.md). It sends the simulated vehicle and remote frames
 * (common/sim_node.hpp) over the radio and obeys the safety core's drive commands that the gateway sends back. The signals are made up
 * (common/sim_signals.hpp); the real ones come from the signal tables of vehicle_api.md.
 * It is also the fault injector: a test started on its console makes it damage, repeat or hold back its own frames for a while, and the console reports how
 * the safety core answered (injection/, docs/architecture/fault_injection.md).
 *
 * Console (USB, 115200): "run -l", "run -t <test>", "run -g <group>" and "run -a" (injection/console.hpp), ended with Enter. A line every 2 s with what was
 * sent and received, except while tests run. LED: on while drive commands arrive in time, off while the simulated vehicle is in
 * its own safe state; a fast blink for ever if the start-up check or the radio start failed. */
#include <Arduino.h>

#include <array>
#include <atomic>

#include "catalogue.hpp"
#include "console.hpp"
#include "frame.hpp"
#include "golden.hpp"
#include "radio.hpp"
#include "radio_queue.hpp"
#include "runner.hpp"
#include "sim_node.hpp"

using namespace sdv::link;
using namespace sdv::esp32;

namespace {

constexpr uint32_t kBaud = 115200;
constexpr uint8_t kLedPin = 2;
constexpr uint32_t kReportPeriodMs = 2000;

RadioQueue radioQueue;
std::atomic<uint32_t> droppedQueueFull{0};
sdv::sim::SimNode node;
uint32_t sentCount = 0;
uint32_t refusedCount = 0;   // the radio did not take the frame
uint32_t commandCount = 0;
uint32_t otherCount = 0;     // packets that arrived and were no drive command
uint32_t lastReportMs = 0;
sdv::injection::Runner runner;
std::array<char, 40> typed{};   // the console line being typed
size_t typedLength = 0;
bool typedTooLong = false;

void onRadio(const uint8_t* uncheckedData, size_t uncheckedSize)
{
    if (RadioQueue::fits(uncheckedSize) && !radioQueue.push(uncheckedData, uncheckedSize)) {
        droppedQueueFull.fetch_add(1);
    }
}

void receive(uint32_t nowMs)
{
    RadioItem item;
    while (radioQueue.pop(item)) {
        if (node.accept(item.uncheckedBytes.data(), item.uncheckedSize, nowMs)) {
            ++commandCount;
            runner.command((node.lastCommand().flags & sdv::sim::kFlagSafeState) != 0U, nowMs);
        } else {
            ++otherCount;
        }
    }
}

void send(uint32_t nowMs)
{
    const sdv::sim::SimNode::Due due = node.poll(nowMs);
    for (size_t i = 0; i < due.packetCount; ++i) {
        if (radioSend(due.packets[i].bytes.data(), due.packets[i].size)) {
            ++sentCount;
        } else {
            ++refusedCount;
        }
    }
}

void listTests()
{
    for (const sdv::injection::GroupInfo& group : sdv::injection::kGroups) {
        Serial.printf("group %s (%s):\n", group.name, group.feature);
        for (const sdv::injection::Test& test : sdv::injection::kCatalogue) {
            if (test.group == group.group) {
                Serial.printf("  test %u  %s: %s\n", static_cast<unsigned>(test.id), test.name, test.detail);
            }
        }
    }
}

void obey(const char* line, uint32_t nowMs)
{
    const sdv::injection::Command command = sdv::injection::parseCommand(line);
    switch (command.action) {
        case sdv::injection::Action::Nothing:
            break;
        case sdv::injection::Action::List:
            listTests();
            break;
        case sdv::injection::Action::Run:
            Serial.println(runner.begin(command.selection, nowMs) ? "injection: waiting for the core to be in normal mode" : "injection: tests are already running");
            break;
        case sdv::injection::Action::Invalid:
            Serial.println(sdv::injection::kUsage);
            break;
    }
}

/* Collects what is typed until a line ending, shows the line (the terminal need not echo) and does what it asks. */
void readConsole(uint32_t nowMs)
{
    while (Serial.available() > 0) {
        const char c = static_cast<char>(Serial.read());
        if (c != '\r' && c != '\n') {
            if (typedLength < typed.size() - 1U) {
                typed[typedLength++] = c;
            } else {
                typedTooLong = true;
            }
            continue;
        }
        typed[typedLength] = '\0';
        if (typedTooLong) {
            Serial.println(sdv::injection::kUsage);
        } else if (typedLength != 0U) {
            Serial.printf("> %s\n", typed.data());
            obey(typed.data(), nowMs);
        }
        typedLength = 0;
        typedTooLong = false;
    }
}

void runTests(uint32_t nowMs)
{
    const sdv::injection::Event event = runner.poll(node.injector(), nowMs);
    if (event.kind != sdv::injection::EventKind::Nothing) {
        std::array<char, sdv::injection::kLineSize> line{};
        sdv::injection::describe(event, line.data(), line.size());
        Serial.printf("injection: %s\n", line.data());
    }
}

void report()
{
    const sdv::sim::SimVehicle& vehicle = node.vehicle();
    Serial.printf("dummy vehicle: sent %lu, radio refused %lu (last: %s), commands %lu, other packets %lu, queue full %lu; gear %c, speed %u mm/s, own safe state: %s\n",
                  static_cast<unsigned long>(sentCount), static_cast<unsigned long>(refusedCount), radioLastSendError(), static_cast<unsigned long>(commandCount),
                  static_cast<unsigned long>(otherCount), static_cast<unsigned long>(droppedQueueFull.load()), vehicle.gear(),
                  static_cast<unsigned>(vehicle.speedMmPerS()), vehicle.inOwnSafeState() ? "yes" : "no");
}

[[noreturn]] void failForever()
{
    for (;;) {
        digitalWrite(kLedPin, HIGH);
        delay(100);
        digitalWrite(kLedPin, LOW);
        delay(100);
    }
}

}  // namespace

void setup()
{
    pinMode(kLedPin, OUTPUT);
    Serial.begin(kBaud);
    delay(300);
    const bool goldenOk = golden::check();
    Serial.printf("dummy vehicle: golden frame check on this chip: %s\n", goldenOk ? "PASS" : "FAIL");
    const bool radioOk = goldenOk && radioQueue.begin() && radioStart(onRadio);
    Serial.printf("dummy vehicle: radio start: %s\n", radioOk ? "ok" : "FAILED");
    if (!radioOk) {
        failForever();
    }
    Serial.println(sdv::injection::kUsage);
}

void loop()
{
    const uint32_t nowMs = millis();
    receive(nowMs);
    readConsole(nowMs);
    runTests(nowMs);
    send(nowMs);
    digitalWrite(kLedPin, node.vehicle().inOwnSafeState() ? LOW : HIGH);
    if (!runner.busy() && nowMs - lastReportMs >= kReportPeriodMs) {
        lastReportMs = nowMs;
        report();
    }
    delay(1);
}
