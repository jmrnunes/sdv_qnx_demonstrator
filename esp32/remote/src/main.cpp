/* The remote control: sends the driver's demands over the radio as the remote (unit 2), every 30 ms, in the message type in use today
 * (docs/architecture/link_frame.md, type 3). The safety core on the Pi is what checks and uses them. In this bench build the demands come from the USB console
 * (console_controls.hpp). The board's own LED is on while it sends. The injector board must be off: both would speak as the remote.
 *
 * Faults of the test catalogue can be put into its frames (esp32/common/inject_station.hpp), called here (inject <number>) or on the vehicle. With none running
 * the driver's demands go as they are; while one runs, only the controls that are part of that test are replaced. */
#include <Arduino.h>

#include <array>

#include "console_controls.hpp"
#ifdef SDV_REMOTE_CONTROLS
#include "driver_controls.hpp"
#endif
#include "driving_run.hpp"
#include "frame.hpp"
#include "golden.hpp"
#include "inject_station.hpp"
#include "link_watch.hpp"
#include "radio.hpp"
#include "radio_queue.hpp"
#include "sim_signals.hpp"
#include "status_led.hpp"

namespace frames = sdv::link;
namespace sim = sdv::sim;

namespace {

constexpr uint32_t kBaud = 115200;
constexpr uint32_t kPeriodMs = 30;
constexpr uint8_t kLedPin = 2;
constexpr uint32_t kPushMs = 150;   // a push of the joystick lasts this long: several frames, so that a lost one does not lose it

sdv::remote::Demands demands;
#ifdef SDV_REMOTE_CONTROLS
sdv::remote::DriverControls driverControls;
bool controlsOk = false;
#endif
uint32_t counter = 0;
sim::InjectStation station{sim::kUnitRemote};
sim::DrivingRun partner;               // the remote's side of a stress run
int requestNumber = -1;                // of the last request obeyed
sdv::esp32::RadioQueue radioQueue;
sdv::remote::StatusLed statusLed;
sdv::remote::LinkWatch linkWatch;

void onRadio(const uint8_t* uncheckedData, size_t uncheckedSize) { radioQueue.push(uncheckedData, uncheckedSize); }

void announce(uint16_t id, const char* how)
{
    const sdv::injection::Test* test = sdv::injection::findTest(id);
    if (test != nullptr) {
        Serial.printf("inject: test %u %s: %s (%s), %u ms\n", id, how, test->name, test->detail, static_cast<unsigned>(test->durationMs));
    }
}

/* The vehicle's frames are heard for their test tag (a test called there starts here too, if it has a part here); the core's for requests of the infotainment. */
void listen(uint32_t nowMs)
{
    sdv::esp32::RadioItem item;
    while (radioQueue.pop(item)) {
        frames::Frame frame;
        if (frames::decodeRaw(item.uncheckedBytes.data(), item.uncheckedSize, frame) != frames::DecodeStatus::Ok) {
            continue;
        }
        if (frame.unit == sim::kUnitVehicle) {
            linkWatch.heardVehicle(nowMs);
        } else if (frame.unit == sim::kUnitCore) {
            linkWatch.heardCore(nowMs);
        }
        if ((frame.unit == sim::kUnitVehicle) && station.heard(frame.testTag, nowMs)) {
            announce(frame.testTag, "called on the vehicle");
        }
        if ((frame.unit == sim::kUnitCore) && (frame.type == sim::kTypeTestRequest) && (frame.length == sim::kTestRequestLength) && (frame.payload[1] != requestNumber)) {
            requestNumber = frame.payload[1];
            const auto request = static_cast<sim::TestRequest>(frame.payload[0]);
            if (request == sim::TestRequest::Stress) {
                partner.begin(nowMs, sim::RunKind::StressPartner, nowMs);
                Serial.println("run: stress: tests of this board's own in the last phase");
            } else {
                partner.stop();
                if (request == sim::TestRequest::Stop) {
                    station.release();
                    Serial.println("run: stopped");
                }
            }
        }
    }
}

void serve(const sdv::remote::Requests& requests, uint32_t nowMs)
{
    if (requests.release) {
        station.release();
        Serial.println("inject: released");
    }
    if (requests.inject != 0) {
        if (station.call(requests.inject, nowMs)) {
            announce(requests.inject, "called here");
        } else {
            Serial.println("inject: no such test, or one is running");
        }
    }
}

void sendDemands(uint32_t nowMs)
{
    const uint16_t over = station.finished(nowMs);
    if (over != 0) {
        Serial.printf("inject: test %u over, %u frames of this board changed, delayed or held back\n", over, static_cast<unsigned>(station.framesAffected()));
    }
    frames::Frame frame = sim::remoteDemands(nowMs);   // the unit, type, length and timestamp; every byte of the payload is set below
    frame.counter = counter++;
    const sdv::injection::Demands driver{demands.throttlePct, demands.brakePct, demands.steeringPct, static_cast<uint8_t>(demands.gear), demands.hazard, demands.rally};
    const sdv::injection::Demands asked = station.demandsFor(driver, nowMs);   // the driver's, but for what is part of a running test
    frame.payload[0] = asked.throttlePct;
    frame.payload[1] = asked.brakePct;
    frame.payload[2] = static_cast<uint8_t>(asked.steeringPct);
    frame.payload[3] = asked.gear;
    const uint8_t joystick = static_cast<uint8_t>((((nowMs - demands.joystickAtMs) < kPushMs) ? demands.joystick : static_cast<uint8_t>(0)) | demands.joystickHeld);   // a push lasts a while; a held back also as long as the stick is
    frame.payload[5] = static_cast<uint8_t>(demands.trimPct);   // the trim is not part of any test: it goes as the driver has it
    frame.payload[4] = static_cast<uint8_t>((asked.hazard ? sim::kButtonHazard : 0) | (demands.horn ? sim::kButtonHorn : 0) | (asked.rally ? sim::kButtonRally : 0) | joystick);

    sdv::injection::Packet packet;
    bool sent = true;
    if (station.apply(frame, nowMs, packet)) {   // sets the test tag, and damages, delays or holds back while a test runs
        sent = (packet.size != 0) && sdv::esp32::radioSend(packet.bytes.data(), packet.size);
    }
    digitalWrite(kLedPin, sent ? HIGH : LOW);
}

}  // namespace

void setup()
{
    pinMode(kLedPin, OUTPUT);
    statusLed.begin();
    statusLed.show(sdv::remote::LinkState::None);
    Serial.begin(kBaud);
    delay(300);
    const bool radio = frames::golden::check() && radioQueue.begin() && sdv::esp32::radioStart(onRadio);
    Serial.printf("\nremote, bench build: demands typed here (? shows them). radio %s\n", radio ? "ok" : "FAILED");
#ifdef SDV_REMOTE_CONTROLS
    controlsOk = driverControls.begin();
    Serial.printf("controls build: steering, pedal and gear lever read from the ADS1115 (typed demands are overwritten); ADS1115 %s\n", controlsOk ? "ok" : "DOES NOT ANSWER");
#endif
    if (!radio) {
        for (;;) {
            delay(1000);
        }
    }
}

void loop()
{
    static uint32_t sentAtMs = 0;
    sdv::remote::Requests requests;
    sdv::remote::readControls(demands, requests);
    const uint32_t nowMs = millis();
#ifdef SDV_REMOTE_CONTROLS
    if (controlsOk) {
        driverControls.step(nowMs, demands);
    }
    if (requests.status) {
        driverControls.print(nowMs);
    }
#endif
    serve(requests, nowMs);
    listen(nowMs);
    const sdv::remote::LinkState link = linkWatch.state(nowMs);
    statusLed.show(link);
    if (requests.status) {
        Serial.printf("link: %s; vehicle %s, safety core %s (heard within %u ms)\n", (link == sdv::remote::LinkState::Full) ? "full" : ((link == sdv::remote::LinkState::Direct) ? "direct" : "none"),
                      linkWatch.vehicleHeard(nowMs) ? "heard" : "not heard", linkWatch.coreHeard(nowMs) ? "heard" : "not heard", static_cast<unsigned>(sdv::remote::LinkWatch::kHeardMs));
    }
    const sim::RunEvent event = partner.step(sim::Situation{true, 0, 'P', demands.steeringPct, demands.rally}, station.running() != 0, nowMs);
    if ((event.step == sim::RunStep::Call) && station.call(event.test->id, nowMs)) {
        announce(event.test->id, "called by the stress run");
    }
    if ((nowMs - sentAtMs) >= kPeriodMs) {
        sentAtMs = nowMs;
        sendDemands(nowMs);
    }
    delay(1);
}
