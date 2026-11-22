/* Gateway board (docs/architecture/link_frame.md, vehicle_architecture.md section 4).
 *
 * It is a relay and nothing more: every frame that arrives by radio is wrapped for the wire (COBS and a zero delimiter) and written to the USB
 * port, unchanged and unchecked, because the safety core on the Pi checks every frame itself. The one frame it builds is its own status, once a
 * second, so the Pi can tell a silent vehicle from a dead gateway and the whole path to the Pi can be tested with no vehicle at all.
 *
 * The USB port carries frames and nothing else: this program never prints text on it. Result of the start-up self-check (the golden frame
 * of sdv_common_components/link/golden.hpp, run on this chip): the LED stays on for 1 s if it passed, and blinks fast for ever if it did not.
 *
 * The other direction: frames the Pi writes on the USB port (the safety core's drive commands, unit 3) are found in the byte stream (esp32/common/relay_rx.hpp)
 * and sent over the radio unchanged, to the vehicle, which checks them itself. The gateway counts what it received, forwarded and dropped and reports it in
 * its status, with the time since the last frame from the Pi (the safety core's commands are also its heartbeat).
 *
 * Simulation build (env gateway_sim, -DSDV_SIMULATE; development only, the production build contains none of this code): it also stands in for the vehicle and
 * the remote. It sends the frames of a simulated vehicle (unit 1) and remote (unit 2) on the USB port, from esp32/common/sim_signals.hpp; the vehicle is a small
 * closed-loop model that obeys the drive commands the Pi sends back, so a round trip through the safety core can be seen. They are written straight to the port:
 * the radio path is not exercised by the simulation. */
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <array>
#include <atomic>
#include <cstring>

#include "frame.hpp"
#include "golden.hpp"
#include "radio.hpp"
#include "relay_rx.hpp"
#ifdef SDV_SIMULATE
#include "sim_signals.hpp"
#endif

using namespace sdv::link;
using namespace sdv::esp32;

namespace {

constexpr uint32_t kBaud = 115200;
constexpr uint8_t kLedPin = 2;
constexpr uint8_t kGatewayUnit = 0;
constexpr uint8_t kTypeGatewayStatus = 16;  // payload (u32 each): radio frames queued, dropped for a full queue, dropped for a full USB buffer, frames from the Pi,
                                            // frames sent on over the radio, frames from the Pi dropped, milliseconds since the last frame from the Pi (0xFFFFFFFF: none yet)
constexpr uint8_t kStatusLength = 28;
constexpr uint32_t kNeverMs = 0xFFFFFFFFU;
constexpr uint32_t kStatusPeriodMs = 1000;
constexpr size_t kQueueDepth = 16;

struct RadioItem {
    uint8_t uncheckedSize;  // the gateway is a relay: it does not look inside, so these bytes stay unchecked until the Pi checks them
    std::array<uint8_t, kMaxRawSize> uncheckedBytes;
};

/* The radio task puts frames in, the main loop takes them out. Static storage: nothing is allocated while running. */
StaticQueue_t queueControl;
std::array<uint8_t, kQueueDepth * sizeof(RadioItem)> queueStorage;
QueueHandle_t queue = nullptr;

std::atomic<uint32_t> queued{0};
std::atomic<uint32_t> droppedQueueFull{0};
std::atomic<uint32_t> droppedUsbFull{0};
std::atomic<uint32_t> framesFromPi{0};
std::atomic<uint32_t> framesToRadio{0};
std::atomic<uint32_t> droppedFromPi{0};
uint32_t lastFromPiMs = 0;
bool haveFromPi = false;
sdv::esp32::UsbFrameAssembler usbAssembler;
uint32_t statusCounter = 0;
uint32_t lastStatusMs = 0;
uint32_t ledOffAtMs = 0;

void onRadio(const uint8_t* uncheckedData, size_t uncheckedSize)
{
    if (uncheckedSize == 0 || uncheckedSize > kMaxRawSize) {
        return;  // cannot be a frame of ours; the Pi would refuse it anyway
    }
    RadioItem item;
    item.uncheckedSize = static_cast<uint8_t>(uncheckedSize);
    std::memcpy(item.uncheckedBytes.data(), uncheckedData, uncheckedSize);
    if (xQueueSend(queue, &item, 0) == pdTRUE) {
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
sdv::sim::SimVehicle simVehicle;   // closed loop: it obeys the drive commands that come back from the Pi
uint32_t simCounterVehicle = 0;   // one counter per unit, shared by every type the unit sends
uint32_t simCounterRemote = 0;
uint32_t simLastMs = 0;
uint32_t simTick = 0;

void sendSimFrame(const Frame& frame)
{
    std::array<uint8_t, kMaxRawSize> raw{};
    const size_t n = encodeRaw(frame, raw.data(), raw.size());
    if (n != 0) {
        writeWire(raw.data(), n);
    }
}

/* Every 50 ms: the vehicle state and the remote demands; every second tick also the vehicle's drive state. */
void simulate(uint32_t nowMs)
{
    if (nowMs - simLastMs < 50) {
        return;
    }
    simLastMs = nowMs;
    Frame state = simVehicle.state(nowMs);
    state.counter = simCounterVehicle++;
    sendSimFrame(state);
    Frame demands = sdv::sim::remoteDemands(nowMs);
    demands.counter = simCounterRemote++;
    sendSimFrame(demands);
    if ((simTick++ % 2) == 0) {
        Frame drive = simVehicle.drive(nowMs);
        drive.counter = simCounterVehicle++;
        sendSimFrame(drive);
    }
}
#endif

/* Reads what the Pi wrote on the USB port and hands every complete frame on to the radio, unchanged. */
void pollPi(uint32_t nowMs)
{
    while (Serial.available() > 0) {
        const UsbFrameAssembler::Frame frame = usbAssembler.feed(static_cast<uint8_t>(Serial.read()));
        if (frame.uncheckedSize == 0) {
            continue;
        }
        framesFromPi.fetch_add(1);
        lastFromPiMs = nowMs;
        haveFromPi = true;
        if (radioSend(frame.uncheckedRaw, frame.uncheckedSize)) {
            framesToRadio.fetch_add(1);
        } else {
            droppedFromPi.fetch_add(1);
        }
#ifdef SDV_SIMULATE
        Frame decoded;   // the simulated vehicle checks what it receives, as the real one will
        sdv::sim::DriveCommand command;
        if (decodeRaw(frame.uncheckedRaw, frame.uncheckedSize, decoded) == DecodeStatus::Ok && sdv::sim::readDriveCommand(decoded, command)) {
            simVehicle.command(command, nowMs);
        }
#endif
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
    queue = xQueueCreateStatic(kQueueDepth, sizeof(RadioItem), queueStorage.data(), &queueControl);
    if (!radioStart(onRadio)) {
        failForever();
    }
    digitalWrite(kLedPin, HIGH);
    delay(1000);
    digitalWrite(kLedPin, LOW);
}

void loop()
{
    RadioItem item;
    while (xQueueReceive(queue, &item, 0) == pdTRUE) {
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
