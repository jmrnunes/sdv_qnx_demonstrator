/* Fault injector: the board that tests the system from outside it (docs/architecture/fault_injection.md). It stands in for the vehicle and the remote at the
 * far end of the radio, so that the radio link, the gateway in its production build and the safety core can be run and tested without them: it sends the
 * simulated vehicle and remote frames (common/sim_node.hpp, the signals made up by common/sim_signals.hpp) and obeys the safety core's drive commands that
 * the gateway sends back. A test makes it damage, repeat or hold back its own frames for a while and judge how the core answers.
 *
 * Console (USB, 115200): a menu in colour, from injection/console.hpp: run tests, watch live data, print the report. injector_console.py on the laptop shows it
 * and saves the report; any terminal that shows ANSI colours can show it too. LED: on while drive commands arrive in time, off while the simulated vehicle is
 * in its own safe state; a fast blink for ever if the start-up check or the radio start failed. */
#include <Arduino.h>

#include <array>
#include <atomic>

#include "console.hpp"
#include "frame.hpp"
#include "golden.hpp"
#include "radio.hpp"
#include "radio_queue.hpp"
#include "sim_node.hpp"

using namespace sdv::link;
using namespace sdv::esp32;

namespace {

constexpr uint32_t kBaud = 115200;
constexpr uint8_t kLedPin = 2;
constexpr uint32_t kLivePeriodMs = 2000;
constexpr size_t kTransmitBufferSize = 8192;   // holds a full report, so that printing never holds up the frames

class SerialOutput final : public sdv::injection::Output {
public:
    void write(const char* text) noexcept override { Serial.print(text); }
};

RadioQueue radioQueue;
std::atomic<uint32_t> droppedQueueFull{0};
sdv::sim::SimNode node;
uint32_t sentCount = 0;
uint32_t refusedCount = 0;   // the radio did not take the frame
uint32_t commandCount = 0;
uint32_t otherCount = 0;     // packets that arrived and were no drive command
uint32_t lastLiveMs = 0;
SerialOutput serialOutput;
sdv::injection::Console console(serialOutput);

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
            console.command((node.lastCommand().flags & sdv::sim::kFlagSafeState) != 0U, nowMs);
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

void readConsole(uint32_t nowMs)
{
    while (Serial.available() > 0) {
        console.key(static_cast<char>(Serial.read()), nowMs);
    }
}

/* One line of the live data view. */
void showLive()
{
    const sdv::sim::SimVehicle& vehicle = node.vehicle();
    Serial.printf(" sent %lu, radio refused %lu (last: %s), commands %lu, other packets %lu, queue full %lu; gear %c, speed %u mm/s, own safe state: %s\r\n",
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
    Serial.setTxBufferSize(kTransmitBufferSize);   // before begin()
    Serial.begin(kBaud);
    delay(300);
    const bool goldenOk = golden::check();
    Serial.printf("\r\ninjector: golden frame check on this chip: %s\r\n", goldenOk ? "PASS" : "FAIL");
    const bool radioOk = goldenOk && radioQueue.begin() && radioStart(onRadio);
    Serial.printf("injector: radio start: %s\r\n", radioOk ? "ok" : "FAILED");
    if (!radioOk) {
        failForever();
    }
    console.start(millis());
}

void loop()
{
    const uint32_t nowMs = millis();
    receive(nowMs);
    readConsole(nowMs);
    console.poll(node.injector(), nowMs);
    send(nowMs);
    digitalWrite(kLedPin, node.vehicle().inOwnSafeState() ? LOW : HIGH);
    if (console.live() && nowMs - lastLiveMs >= kLivePeriodMs) {
        lastLiveMs = nowMs;
        showLive();
    }
    delay(1);
}
