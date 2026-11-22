/* Gateway board (docs/architecture/link_frame.md, vehicle_architecture.md section 4).
 *
 * It is a relay and nothing more: every frame that arrives by radio is wrapped for the wire (COBS and a zero delimiter) and written to the USB
 * port, unchanged and unchecked, because the safety core on the Pi checks every frame itself. The one frame it builds is its own status, once a
 * second, so the Pi can tell a silent vehicle from a dead gateway and the whole path to the Pi can be tested with no vehicle at all.
 *
 * The USB port carries frames and nothing else: this program never prints text on it. Result of the start-up self-check (the golden frame
 * of sdv_common_components/link/golden.hpp, run on this chip): the LED stays on for 1 s if it passed, and blinks fast for ever if it did not.
 *
 * Simulation build (env gateway_sim, -DSDV_SIMULATE; development only, the production build contains none of this code): it also sends the frames of a
 * simulated vehicle (units 1) and remote (unit 2) on the USB port, from esp32/common/sim_signals.hpp, so that the Pi side and the cluster can be developed
 * without a vehicle or a remote. They are written straight to the port: the radio path is not exercised. */
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <array>
#include <atomic>
#include <cstring>

#include "frame.hpp"
#include "golden.hpp"
#include "radio.hpp"
#ifdef SDV_SIMULATE
#include "sim_signals.hpp"
#endif

using namespace sdv::link;
using namespace sdv::esp32;

namespace {

constexpr uint32_t kBaud = 115200;
constexpr uint8_t kLedPin = 2;
constexpr uint8_t kGatewayUnit = 0;
constexpr uint8_t kTypeGatewayStatus = 16;  // payload: radio frames queued, dropped for a full queue, dropped for a full USB buffer (u32 each)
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
    Frame state = sdv::sim::vehicleState(nowMs);
    state.counter = simCounterVehicle++;
    sendSimFrame(state);
    Frame demands = sdv::sim::remoteDemands(nowMs);
    demands.counter = simCounterRemote++;
    sendSimFrame(demands);
    if ((simTick++ % 2) == 0) {
        Frame drive = sdv::sim::vehicleDrive(nowMs);
        drive.counter = simCounterVehicle++;
        sendSimFrame(drive);
    }
}
#endif

void sendStatus()
{
    Frame f;
    f.unit = kGatewayUnit;
    f.type = kTypeGatewayStatus;
    f.counter = statusCounter++;
    f.timestampMs = millis();
    f.length = 12;
    putLe32(f.payload.data(), queued.load());
    putLe32(f.payload.data() + 4, droppedQueueFull.load());
    putLe32(f.payload.data() + 8, droppedUsbFull.load());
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
