/* Gateway board (docs/architecture/link_frame.md, vehicle_architecture.md section 4).
 *
 * It is a relay and nothing more: every frame that arrives by radio is wrapped for the wire (COBS and a zero delimiter) and written to the USB
 * port, unchanged and unchecked, because the safety core on the Pi checks every frame itself. The one frame it builds is its own status, once a
 * second, so the Pi can tell a silent vehicle from a dead gateway and the whole path to the Pi can be tested with no vehicle at all.
 *
 * The USB port carries frames and nothing else: this program never prints text on it. Result of the start-up self-check (the golden frame
 * of sdv_common_components/link/golden.hpp, run on this chip): the LED stays on for 1 s if it passed, and blinks fast for ever if it did not.
 *
 * The other direction: frames the Pi writes on the USB port (the safety core's drive commands, unit 3) are found in the byte stream (esp32/common/relay_rx.hpp).
 * The latest one is kept, and a task of its own sends it over the radio, unchanged, every kSendPeriodMs, on the gateway's clock, not the Pi's: a late or
 * bunched write from the Pi does not reach the radio as a late or bunched send, and a frame the Pi writes again before the next send replaces the one
 * waiting (the vehicle wants the newest command, not every one). While nothing new came, the latest is sent again (a repeat, same counter), until the Pi
 * has been quiet for kPiQuietMs. So that a stall or a loss can be placed, the gateway reports in its status what it saw of the Pi: frames, the gaps in the
 * core's counter (frames lost before the gateway, in the Pi or on the cable), the longest wait between two frames, and the waits over kPiGapMs; and what
 * it did with them: new frames sent, refused by the radio. The time since the last frame from the Pi is there too (the core's commands are its heartbeat).
 *
 * Failsafe: when nothing has come from the Pi for kPiQuietMs (the safety core is out, or the Pi is not there), the gateway makes the drive command itself, one for
 * each frame of the remote's demands it hears, at once (esp32/common/failsafe_relay.hpp: sent as the core's unit 3, type 4, with the error code that says the core
 * is out). The vehicle stays driveable; the core's protections are not there. As soon as the Pi's frames come again, they are what goes on the radio.
 *
 * Simulation build (env gateway_sim, -DSDV_SIMULATE; development only, the production build contains none of this code): it also stands in for the vehicle and
 * the remote. It sends the frames of a simulated vehicle (unit 1) and remote (unit 2) on the USB port, from esp32/common/sim_node.hpp, the same code the fault
 * injector board sends over the radio; the vehicle is a small closed-loop model that obeys the drive commands the Pi sends back, so a round trip through the
 * safety core can be seen. They are written straight to the port: the radio path is not exercised by the simulation. */
#include <Arduino.h>

#include <algorithm>
#include <array>
#include <atomic>

#include "failsafe_relay.hpp"
#include "frame.hpp"
#include "golden.hpp"
#include "radio.hpp"
#include "radio_queue.hpp"
#include "relay_rx.hpp"
#include "sim_signals.hpp"
#ifdef SDV_SIMULATE
#include "sim_node.hpp"
#endif

using namespace sdv::link;
using namespace sdv::esp32;

namespace {

constexpr uint32_t kBaud = 921600;   // as the safety core sets the port (qnx/safety_core/main.cpp)
constexpr uint8_t kLedPin = 2;
constexpr uint8_t kGatewayUnit = 0;
constexpr uint8_t kTypeGatewayStatus = 16;  // payload (u32 each): radio frames queued, dropped for a full queue, dropped for a full USB buffer, frames from the Pi,
                                            // new frames from the Pi sent over the radio, frames from the Pi dropped (refused by the radio, or not unwrapped),
                                            // milliseconds since the last frame from the Pi (0xFFFFFFFF: none yet), failsafe commands made from the remote's demands,
                                            // of those refused by the radio, frames missing in the core's counter, the longest wait between two frames from the Pi
                                            // since the last status (ms), waits over kPiGapMs (since the start)
constexpr uint8_t kStatusLength = 48;
constexpr uint32_t kSendPeriodMs = 30;      // the Pi's latest frame goes on the radio this often, as every sender of the link
constexpr UBaseType_t kSendPriority = 2;    // above the loop (1): the send does not wait for the USB copy
constexpr BaseType_t kSendCore = 1;
constexpr uint32_t kPiGapMs = 100;          // a wait this long between two frames from the Pi is counted: the core sends at least every 30 ms
constexpr uint32_t kPiQuietMs = 500;        // nothing from the Pi for this long: the failsafe makes the commands (as long as the core's own stale limit)
constexpr uint32_t kRemoteQuietMs = 500;    // the remote silent this long: a joystick held when it comes back counts as no push
constexpr uint32_t kNeverMs = 0xFFFFFFFFU;
constexpr uint32_t kStatusPeriodMs = 1000;

/* The radio task puts frames in, the main loop takes them out. The gateway is a relay: it does not look inside, so the bytes stay unchecked until the Pi checks them. */
RadioQueue radioQueue;

std::atomic<uint32_t> queued{0};
std::atomic<uint32_t> droppedQueueFull{0};
std::atomic<uint32_t> droppedUsbFull{0};
std::atomic<uint32_t> framesFromPi{0};
std::atomic<uint32_t> framesToRadio{0};
std::atomic<uint32_t> droppedFromPi{0};
uint32_t failsafeSent = 0;
uint32_t failsafeRefused = 0;
uint32_t failsafeCounter = 0;
uint32_t lastRemoteMs = 0;
bool haveRemote = false;
FailsafeRelay failsafe;
volatile uint32_t lastFromPiMs = 0;
volatile bool haveFromPi = false;

/* The latest frame from the Pi, written by the loop, sent by the send task. */
portMUX_TYPE latestLock = portMUX_INITIALIZER_UNLOCKED;
std::array<uint8_t, kMaxRawSize> latestRaw{};
size_t latestSize = 0;
bool latestSent = true;     // false while a frame waits that has not been sent yet

/* What the gateway saw of the Pi, for the status. */
uint32_t piMissing = 0;
uint32_t piLastCounter = 0;
bool piCounterSeen = false;
uint32_t piLongestGapMs = 0;   // since the last status
std::atomic<uint32_t> piLongGaps{0};
sdv::esp32::UsbFrameAssembler usbAssembler;
uint32_t statusCounter = 0;
uint32_t lastStatusMs = 0;
uint32_t ledOffAtMs = 0;

void onRadio(const uint8_t* uncheckedData, size_t uncheckedSize)
{
    if (!RadioQueue::fits(uncheckedSize)) {
        return;  // cannot be a frame of ours; the Pi would refuse it anyway
    }
    if (radioQueue.push(uncheckedData, uncheckedSize)) {
        queued.fetch_add(1);
    } else {
        droppedQueueFull.fetch_add(1);
    }
}

void blink()
{
    digitalWrite(kLedPin, HIGH);
    ledOffAtMs = millis() + 20;
}

/* Never blocks on a USB port that nobody reads: if the whole wire frame does not fit, it is dropped and counted. */
void writeWire(const uint8_t* uncheckedRaw, size_t uncheckedRawSize)
{
    std::array<uint8_t, kMaxWireSize> wire{};
    const size_t n = wrapWire(uncheckedRaw, uncheckedRawSize, wire.data(), wire.size());
    if (n == 0) {
        return;
    }
    if (static_cast<size_t>(Serial.availableForWrite()) < n) {
        droppedUsbFull.fetch_add(1);
        return;
    }
    Serial.write(wire.data(), n);
}

#ifdef SDV_SIMULATE
sdv::sim::SimNode simNode;

void simulate(uint32_t nowMs)
{
    const sdv::sim::SimNode::Due due = simNode.poll(nowMs);
    for (size_t i = 0; i < due.packetCount; ++i) {
        writeWire(due.packets[i].bytes.data(), due.packets[i].size);
    }
}
#endif

bool piQuiet(uint32_t nowMs)
{
    return !haveFromPi || ((nowMs - lastFromPiMs) >= kPiQuietMs);
}

/* With the Pi quiet, a frame of the remote's demands becomes a drive command, sent at once. Any other frame, or a damaged one, is left alone. */
void failsafeRelay(const uint8_t* uncheckedRaw, size_t uncheckedSize, uint32_t nowMs)
{
    Frame remote;
    if (decodeRaw(uncheckedRaw, uncheckedSize, remote) != DecodeStatus::Ok) {
        return;
    }
    if ((remote.unit != sdv::sim::kUnitRemote) || (remote.type != sdv::sim::kTypeRemoteDemands)) {
        return;
    }
    if (haveRemote && ((nowMs - lastRemoteMs) >= kRemoteQuietMs)) {
        failsafe.forgetButtons();
    }
    lastRemoteMs = nowMs;
    haveRemote = true;
    sdv::sim::DriveCommand command;
    if (!piQuiet(nowMs) || !failsafe.relay(remote, command)) {
        return;
    }
    Frame out = sdv::sim::driveCommandFrame(command);
    out.counter = failsafeCounter++;
    out.timestampMs = nowMs;
    std::array<uint8_t, kMaxRawSize> raw{};
    const size_t n = encodeRaw(out, raw.data(), raw.size());
    if ((n != 0) && radioSend(raw.data(), n)) {
        ++failsafeSent;
    } else {
        ++failsafeRefused;
    }
}

/* Reads what the Pi wrote on the USB port; every complete frame becomes the latest, for the send task. The frame goes on unchanged; it is decoded here only
 * to follow the core's counter. */
void pollPi(uint32_t nowMs)
{
    while (Serial.available() > 0) {
        const UsbFrameAssembler::Frame frame = usbAssembler.feed(static_cast<uint8_t>(Serial.read()));
        if ((frame.uncheckedSize == 0) || (frame.uncheckedSize > kMaxRawSize)) {
            continue;
        }
        framesFromPi.fetch_add(1);
        if (haveFromPi) {
            const uint32_t gap = nowMs - lastFromPiMs;
            piLongestGapMs = (gap > piLongestGapMs) ? gap : piLongestGapMs;
            if (gap >= kPiGapMs) {
                piLongGaps.fetch_add(1);
            }
        }
        Frame decoded;
        if (decodeRaw(frame.uncheckedRaw, frame.uncheckedSize, decoded) == DecodeStatus::Ok) {
            if (piCounterSeen && (decoded.counter > piLastCounter)) {
                piMissing += decoded.counter - piLastCounter - 1U;
            }
            piLastCounter = decoded.counter;
            piCounterSeen = true;
        }
        portENTER_CRITICAL(&latestLock);
        std::copy(frame.uncheckedRaw, frame.uncheckedRaw + frame.uncheckedSize, latestRaw.begin());
        latestSize = frame.uncheckedSize;
        latestSent = false;
        lastFromPiMs = nowMs;
        haveFromPi = true;
        portEXIT_CRITICAL(&latestLock);
#ifdef SDV_SIMULATE
        simNode.accept(frame.uncheckedRaw, frame.uncheckedSize, nowMs);
#endif
    }
}

/* Every kSendPeriodMs, on the gateway's clock: the Pi's latest frame on the radio, while the Pi is not quiet (then the failsafe takes over). */
void sendTask(void*)
{
    TickType_t last = xTaskGetTickCount();
    std::array<uint8_t, kMaxRawSize> raw{};
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(kSendPeriodMs));
        size_t size = 0;
        bool fresh = false;
        bool isNew = false;
        portENTER_CRITICAL(&latestLock);
        if (haveFromPi && ((millis() - lastFromPiMs) < kPiQuietMs) && (latestSize != 0)) {
            std::copy(latestRaw.begin(), latestRaw.begin() + latestSize, raw.begin());
            size = latestSize;
            fresh = true;
            isNew = !latestSent;
            latestSent = true;
        }
        portEXIT_CRITICAL(&latestLock);
        if (!fresh) {
            continue;
        }
        const bool sent = radioSend(raw.data(), size);
        if (isNew) {
            (sent ? framesToRadio : droppedFromPi).fetch_add(1);
        }
    }
}

void sendStatus()
{
    Frame f;
    f.unit = kGatewayUnit;
    f.type = kTypeGatewayStatus;
    f.counter = statusCounter++;
    f.timestampMs = millis();
    f.length = kStatusLength;
    putLe32(f.payload.data(), queued.load());
    putLe32(f.payload.data() + 4, droppedQueueFull.load());
    putLe32(f.payload.data() + 8, droppedUsbFull.load());
    putLe32(f.payload.data() + 12, framesFromPi.load());
    putLe32(f.payload.data() + 16, framesToRadio.load());
    putLe32(f.payload.data() + 20, droppedFromPi.load() + usbAssembler.droppedMalformed());
    putLe32(f.payload.data() + 24, haveFromPi ? millis() - lastFromPiMs : kNeverMs);
    putLe32(f.payload.data() + 28, failsafeSent);
    putLe32(f.payload.data() + 32, failsafeRefused);
    putLe32(f.payload.data() + 36, piMissing);
    putLe32(f.payload.data() + 40, piLongestGapMs);
    putLe32(f.payload.data() + 44, piLongGaps.load());
    piLongestGapMs = 0;
    std::array<uint8_t, kMaxRawSize> raw{};
    const size_t n = encodeRaw(f, raw.data(), raw.size());
    if (n != 0) {
        writeWire(raw.data(), n);
    }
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
    if (!golden::check()) {
        failForever();
    }
    if (!radioQueue.begin() || !radioStart(onRadio)) {
        failForever();
    }
    if (xTaskCreatePinnedToCore(sendTask, "send", 4096, nullptr, kSendPriority, nullptr, kSendCore) != pdPASS) {
        failForever();
    }
    digitalWrite(kLedPin, HIGH);
    delay(1000);
    digitalWrite(kLedPin, LOW);
}

void loop()
{
    RadioItem item;
    while (radioQueue.pop(item)) {
        failsafeRelay(item.uncheckedBytes.data(), item.uncheckedSize, millis());   // first: the vehicle waits for it; the USB copy can wait a moment
        writeWire(item.uncheckedBytes.data(), item.uncheckedSize);
        blink();
    }
    const uint32_t nowMs = millis();
    pollPi(nowMs);
#ifdef SDV_SIMULATE
    simulate(nowMs);
#endif
    if (nowMs - lastStatusMs >= kStatusPeriodMs) {
        lastStatusMs = nowMs;
        sendStatus();
    }
    if (ledOffAtMs != 0 && static_cast<int32_t>(nowMs - ledOffAtMs) >= 0) {
        digitalWrite(kLedPin, LOW);
        ledOffAtMs = 0;
    }
    delay(1);
}
