/* The vehicle on the table (development only): on the radio as the vehicle (unit 1), in the message types in use today (docs/architecture/link_frame.md), obeying
 * the safety core's drive commands. What the table has is real: the two front distances, the battery voltage when a pack is on the monitor, and on request the
 * motion sensor. What it has not is made up: the speed (and with it the gear box and motor speed) comes from the model the fault injector uses
 * (esp32/common/sim_signals.hpp), driven by the core's commands; the rear corners report nothing there, and the model's own obstacle and fault warnings are not
 * sent. Distances are sent at full size (the model's scale).
 * With a pack on the monitor the level sent is the fuel gauge's (battery_gauge.hpp): a low pack is reported, caps the throttle and at last takes the motor's
 * drive away; steering, brakes and lights go on.
 * Faults of the test catalogue (injection/catalogue.hpp) can be put into what it reads and sends, with the injector board's own code (esp32/common/
 * inject_station.hpp): called here (inject <number>) or on the remote, or all in turn while driving (run, esp32/common/driving_run.hpp).
 * With none called the vehicle simply drives. Their verdict is not judged here.
 * The traction motor is held off. Not for the vehicle: its own firmware is another build, which does not exist yet.
 *
 * The injector board must be off: both would speak as the vehicle. Console (115200 baud): help. */
#include <Arduino.h>
#include <Preferences.h>
#include <Wire.h>

#include <array>
#include <cmath>
#include <cstring>

#include "battery_gauge.hpp"
#include "calibration_values.hpp"
#include "driving_run.hpp"
#include "frame.hpp"
#include "golden.hpp"
#include "inject_station.hpp"
#include "injected_values.hpp"
#include "outputs.hpp"
#include "pca9685.hpp"
#include "pins.hpp"
#include "radio.hpp"
#include "radio_queue.hpp"
#include "ranger_task.hpp"
#include "sensors.hpp"
#include "sim_signals.hpp"
#include "status_screen.hpp"

using namespace sdv::vehicle;
namespace frames = sdv::link;
namespace sim = sdv::sim;
namespace inject = sdv::injection;

namespace {

constexpr uint32_t kBaud = 115200;
constexpr uint32_t kBusHz = 400000;
constexpr uint16_t kBusTimeoutMs = 50;
constexpr uint32_t kPeriodMs = 30;                 // as the simulated vehicle sends (sim_node.hpp)
constexpr uint32_t kBatteryPeriodMs = 1000;
constexpr uint32_t kShowEveryPeriods = 10;           // the display's text is renewed this often; it is sent a strip a period
constexpr uint32_t kReportPeriodMs = 1000;
constexpr const char* kStore = "vehicle";           // what is kept over a restart
constexpr const char* kStoreEmpty = "empty";       // the pack was found empty
constexpr float kGravityMps2 = 9.81F;
constexpr float kRadPerDegree = 0.01745329F;
constexpr float kGravityShare = 0.06F;             // of a new reading in the estimate of where gravity points, every period: about half a second

Pca9685 pca;
Outputs outputs(pca);
sdv::esp32::RadioQueue radioQueue;
StatusScreen screen;
sim::InjectStation station{sim::kUnitVehicle};   // faults put into what this board reads and sends (test equipment: always there)
sim::DrivingRun run;                // all the injecting tests one after the other while driving
int8_t driverSteering = 0;          // the driver's, as last heard from the remote
bool driverRally = false;
int requestNumber = -1;             // of the last request obeyed
sim::Motion healthyMotion;          // the last motion reading outside a fault, for a sensor that freezes
sim::SimVehicle model;
sim::DriveCommand command;
uint32_t commandAtMs = 0;
uint32_t commandCounter = 0;
uint32_t commands = 0;
uint32_t sendCounter = 0;
uint32_t refused = 0;
float packVolts = 0.0F;     // as last read, or as pretended on the console
float pretendVolts = -1.0F; // set on the console in place of the monitor's reading; below zero: none
BatteryGauge gauge;
Preferences store;
bool storedEmpty = false;
bool realMotion = false;
std::array<float, 3> gravity{};   // in g, as the sensor's axes see it
bool haveGravity = false;
bool watching = false;
std::array<uint32_t, 2> sentFrontMm{};

void onRadio(const uint8_t* uncheckedData, size_t uncheckedSize) { radioQueue.push(uncheckedData, uncheckedSize); }

/* Says when a test starts and ends on this board. */
void announce(uint16_t id, const char* how)
{
    const inject::Test* test = inject::findTest(id);
    if (test != nullptr) {
        Serial.printf("inject: test %u %s: %s (%s), %u ms\n", id, how, test->name, test->detail, static_cast<unsigned>(test->durationMs));
    }
}

/* A run started or stopped: by a button of the infotainment (through the Pi) or on this console. */
void obey(sim::TestRequest request, uint32_t nowMs)
{
    if (request == sim::TestRequest::Stop) {
        run.stop();
        station.release();
        Serial.println("run: stopped");
    } else if (request == sim::TestRequest::Run) {
        run.begin(nowMs);
        Serial.println("run: every injecting test in turn, as the driving allows (`release` stops)");
    } else if (request == sim::TestRequest::Stress) {
        run.begin(nowMs, sim::RunKind::Stress, nowMs);
        Serial.printf("run: stress, seed %lu: single tests, then close together, then two at once\n", static_cast<unsigned long>(nowMs));
    }
}

void takeCommands(uint32_t nowMs)
{
    sdv::esp32::RadioItem item;
    while (radioQueue.pop(item)) {
        frames::Frame frame;
        sim::DriveCommand received;
        if (frames::decodeRaw(item.uncheckedBytes.data(), item.uncheckedSize, frame) != frames::DecodeStatus::Ok) {
            continue;
        }
        if (frame.unit == sim::kUnitRemote) {
            if ((frame.type == sim::kTypeRemoteDemands) && (frame.length == sim::kRemoteDemandsLength)) {
                driverSteering = static_cast<int8_t>(frame.payload[2]);
                driverRally = (frame.payload[4] & sim::kButtonRally) != 0;
            }
            if (station.heard(frame.testTag, nowMs)) {
                announce(frame.testTag, "called on the remote");
            }
        }
        if ((frame.unit == sim::kUnitCore) && (frame.type == sim::kTypeTestRequest) && (frame.length == sim::kTestRequestLength) && (frame.payload[1] != requestNumber)) {
            requestNumber = frame.payload[1];
            obey(static_cast<sim::TestRequest>(frame.payload[0]), nowMs);
        }
        if ((frame.unit != sim::kUnitCore) || !sim::readDriveCommand(frame, received)) {
            continue;   // not a command of the core
        }
        if ((commands > 0) && (frame.counter == commandCounter)) {
            continue;   // the same command again is no sign of life
        }
        commandCounter = frame.counter;
        command = received;
        commandAtMs = nowMs;
        ++commands;
        sim::DriveCommand applied = command;
        applied.throttlePct = gauge.allowedThrottle(command.throttlePct);
        model.command(applied, nowMs);
    }
}

const char* stageName(BatteryStage stage)
{
    switch (stage) {
        case BatteryStage::Low:
            return "low";
        case BatteryStage::Limited:
            return "power limited";
        case BatteryStage::Empty:
            return "empty, no motor drive";
        case BatteryStage::Normal:
            break;
    }
    return "normal";
}

/* Reads the pack and moves the gauge on; an empty pack is kept over a restart. */
void readPack(uint32_t nowMs)
{
    float volts = pretendVolts;
    if ((volts < 0.0F) && !readBatteryVolts(Wire, volts)) {
        packVolts = 0.0F;
        return;   // a failed reading says nothing about the pack
    }
    packVolts = volts;
    const BatteryStage before = gauge.stage();
    gauge.reading(volts, nowMs);
    if (gauge.stage() != before) {
        Serial.printf("battery: %s, gauge %u %%\n", stageName(gauge.stage()), gauge.percent());
    }
    if (gauge.latched() != storedEmpty) {
        storedEmpty = gauge.latched();
        store.putBool(kStoreEmpty, storedEmpty);
    }
}

bool alone(uint32_t nowMs) { return (commands == 0) || ((nowMs - commandAtMs) > sim::SimVehicle::kCommandTimeoutMs); }

/* The simulated vehicle raises an obstacle and a fault warning at times of its own, so that a screen showing it looks like a vehicle. This one has real distances
 * and no fault to report, so neither is sent: what the cluster warns of is then the core's or the pack's. */
void withoutModelWarnings(frames::Frame& drive) { drive.payload[6] = static_cast<uint8_t>(drive.payload[6] & ~(sim::kWarnObstacle | sim::kWarnFault)); }

/* The pack's level and its stage in the drive frame, in place of the model's; without a pack, and not found empty before, the model's stay. */
void reportPack(frames::Frame& drive)
{
    if (!gauge.present() && !gauge.latched()) {
        return;
    }
    drive.payload[3] = gauge.percent();
    uint8_t warnings = static_cast<uint8_t>(drive.payload[6] & ~(sim::kWarnBattery | sim::kWarnPowerLimited | sim::kWarnNoDrive));
    const BatteryStage stage = gauge.stage();
    if (stage != BatteryStage::Normal) {
        warnings |= sim::kWarnBattery;
    }
    if (stage == BatteryStage::Limited) {
        warnings |= sim::kWarnPowerLimited;
    }
    if (stage == BatteryStage::Empty) {
        warnings |= sim::kWarnNoDrive;
    }
    drive.payload[6] = warnings;
}

uint16_t fullSizeMm(uint32_t modelMm)
{
    if (modelMm == 0) {
        return sim::kNothingThereMm;
    }
    const float mm = static_cast<float>(modelMm) * sdv::calibration::kModelLengthScale;
    return (mm >= static_cast<float>(sim::kNothingThereMm - 1)) ? static_cast<uint16_t>(sim::kNothingThereMm - 1) : static_cast<uint16_t>(mm);
}

/* Every frame passes through the injector just before the radio: it sets the test tag and, while a test runs, damages, delays or holds back. */
void send(frames::Frame frame, uint32_t nowMs)
{
    frame.counter = sendCounter++;   // the counter goes on when a frame is held back: the receiver then sees what is missing
    inject::Packet packet;
    if (station.apply(frame, nowMs, packet) && ((packet.size == 0) || !sdv::esp32::radioSend(packet.bytes.data(), packet.size))) {
        ++refused;
    }
}

/* The test in hand, if any: its inputs, and the end of it once it is over. */
bool injection(uint32_t nowMs, inject::Inputs& inputs)
{
    const uint16_t over = station.finished(nowMs);
    if (over != 0) {
        Serial.printf("inject: test %u over, %u frames of this board changed, delayed or held back\n", over, static_cast<unsigned>(station.framesAffected()));
    }
    return station.inputs(nowMs, inputs);
}

/* The motion sensor's readings in place of the model's: gravity, taken as what stays, removed; sensor x taken as forward, y as left, z as up, which on the
 * table is only an assumption. Accelerations are sent at full size, as distances are. */
bool measured(sim::Motion& motion)
{
    Motion reading;
    if (!readMotion(Wire, reading)) {
        return false;
    }
    for (size_t axis = 0; axis < 3; ++axis) {
        gravity[axis] = haveGravity ? (gravity[axis] + (kGravityShare * (reading.accelG[axis] - gravity[axis]))) : reading.accelG[axis];
    }
    haveGravity = true;
    const float scale = kGravityMps2 * sdv::calibration::kModelLengthScale;
    motion.axMps2 = (reading.accelG[0] - gravity[0]) * scale;
    motion.ayMps2 = (reading.accelG[1] - gravity[1]) * scale;
    motion.azMps2 = (reading.accelG[2] - gravity[2]) * scale;
    motion.rollRateRadps = reading.rateDegPerS[0] * kRadPerDegree;
    motion.pitchRateRadps = reading.rateDegPerS[1] * kRadPerDegree;
    motion.yawRateRadps = reading.rateDegPerS[2] * kRadPerDegree;
    motion.rollRad = std::atan2(gravity[1], gravity[2]);                                                       // right side down positive, as drawn today
    motion.pitchRad = std::atan2(gravity[0], std::sqrt((gravity[1] * gravity[1]) + (gravity[2] * gravity[2])));   // nose up positive, as drawn today
    return true;
}

/* Moves a driving run on: calls its next test once the driving is what the test starts from. */
void drive(uint32_t nowMs)
{
    const sim::Situation now{!alone(nowMs) && ((command.flags & sim::kFlagSafeState) == 0), model.speedMmPerS(), model.gear(), driverSteering, driverRally};
    const sim::RunEvent event = run.step(now, station.running() != 0, nowMs);
    switch (event.step) {
        case sim::RunStep::Waiting:
            Serial.printf("run: next is test %u %s: starts from %s%s gear %c%s%s\n", event.test->id, event.test->name, event.test->needsMotion || (event.test->minSpeedMmPerS != 0) ? "moving, " : "",
                          event.test->minSpeedMmPerS != 0 ? "fast enough," : "", static_cast<char>(event.test->before.gear),
                          event.test->before.steeringPct < 0 ? ", turning right" : (event.test->before.steeringPct > 0 ? ", turning left" : ""), event.test->before.rally ? ", rally on" : "");
            break;
        case sim::RunStep::Call:
            if (station.call(event.test->id, nowMs)) {
                announce(event.test->id, "called by the run");
            }
            break;
        case sim::RunStep::Skipped:
            Serial.printf("run: test %u skipped, its situation did not come\n", event.test->id);
            break;
        case sim::RunStep::Done:
            Serial.println("run: done");
            break;
        case sim::RunStep::Nothing:
            break;
    }
}

void sendState(uint32_t nowMs, uint32_t period)
{
    /* The radio loses the vehicle's frames above about 60 a second (measured on 2026-12-08: 83 a second lost them every few seconds, 58 did not in four minutes).
       Motion goes in every period, the state (distances and speed, which the ultrasonic task renews every 40 ms) every second period and the drive state every fourth:
       58 frames a second. */
    const bool withState = (period % 2) == 0;
    const bool withDrive = (period % 4) == 1;
    inject::Inputs inputs;
    const bool faulty = injection(nowMs, inputs);
    if (withState) {
        const FrontRanges front = frontRanges(nowMs);
        frames::Frame state = model.state(nowMs);
        sentFrontMm = {fullSizeMm(front.leftMm), fullSizeMm(front.rightMm)};
        frames::putLe16(state.payload.data(), static_cast<uint16_t>(sentFrontMm[0]));
        frames::putLe16(state.payload.data() + 2, static_cast<uint16_t>(sentFrontMm[1]));
        frames::putLe16(state.payload.data() + 4, sim::kNothingThereMm);
        frames::putLe16(state.payload.data() + 6, sim::kNothingThereMm);
        if (!front.current) {
            state.payload[10] = 0;   // the distances are old: say so
        }
        if (faulty) {
            sim::reportFaults(inputs, period, true, state);
        }
        send(state, nowMs);
    }

    sim::Motion motion = model.motion(nowMs);
    if (realMotion && !measured(motion)) {
        motion.validity = 0;
    }
    if (faulty && (inputs.motion != inject::Motion::AsModelled)) {
        sim::disturbMotion(inputs, healthyMotion, model.frontRad(), period, motion);
    } else {
        healthyMotion = motion;
    }
    send(sim::motionFrame(motion, nowMs), nowMs);

    if (withDrive) {
        frames::Frame drive = model.drive(nowMs);
        withoutModelWarnings(drive);
        reportPack(drive);
        send(drive, nowMs);
    }
}

void report(uint32_t nowMs)
{
    const FrontRanges front = frontRanges(nowMs);
    Serial.printf("front L %u R %u mm here, sent %u %u | speed %.1f km/h gear %c | ", static_cast<unsigned>(front.leftMm), static_cast<unsigned>(front.rightMm), static_cast<unsigned>(sentFrontMm[0]),
                  static_cast<unsigned>(sentFrontMm[1]), static_cast<double>(model.speedMmPerS()) * 0.0036, model.gear());
    if (alone(nowMs)) {
        Serial.print("NO COMMAND");
    } else {
        Serial.printf("command T%u B%u S%+d gear %c flags %02X rear %+.1f", command.throttlePct, command.brakePct, command.steeringPct, command.gear ? command.gear : '-', command.flags,
                      static_cast<double>(command.rearAngleDeciDeg) / 10.0);
    }
    Serial.printf(" | pack %.2f V%s, gauge %u %% %s, motion %s, %u commands, %u frames refused\n", static_cast<double>(packVolts), (pretendVolts < 0.0F) ? "" : " (pretended)", gauge.percent(),
                  stageName(gauge.stage()), realMotion ? "sensor" : "model", static_cast<unsigned>(commands), static_cast<unsigned>(refused));
}

/* What the display shows: the front distances as the sensors see them (at the model's size), the pack's voltage, and what the vehicle is doing. */
void show(uint32_t nowMs)
{
    const FrontRanges front = frontRanges(nowMs);
    StatusScreen::Lines lines{};
    const auto distance = [](char* out, size_t size, const char* name, uint32_t mm) {
        if (mm == 0) {
            snprintf(out, size, "%s  no echo", name);
        } else {
            snprintf(out, size, "%s %5u mm", name, static_cast<unsigned>(mm));
        }
    };
    distance(lines[0].data(), lines[0].size(), "front L", front.leftMm);
    distance(lines[1].data(), lines[1].size(), "front R", front.rightMm);
    const BatteryStage stage = gauge.stage();
    const char* mark = (stage == BatteryStage::Empty) ? "OFF" : ((stage == BatteryStage::Limited) ? "LIM" : ((stage == BatteryStage::Low) ? "LOW" : ""));
    snprintf(lines[2].data(), lines[2].size(), "pack %4.2fV %3u%% %s", static_cast<double>(packVolts), gauge.percent(), mark);
    snprintf(lines[3].data(), lines[3].size(), "speed %5.1f km/h %c", static_cast<double>(model.speedMmPerS()) * 0.0036, model.gear());
    if (alone(nowMs)) {
        snprintf(lines[4].data(), lines[4].size(), "NO COMMAND");
    } else {
        snprintf(lines[4].data(), lines[4].size(), "core T%u B%u%s", command.throttlePct, command.brakePct, ((command.flags & sim::kFlagEmergencyBraking) != 0) ? " AEB" : "");
    }
    screen.set(lines);
}

void handle(const char* line)
{
    if (strncmp(line, "inject ", 7) == 0) {
        const auto id = static_cast<uint16_t>(atoi(line + 7));
        if (station.call(id, millis())) {
            announce(id, "called here");
        } else {
            Serial.println("inject: no such test, or one is running");
        }
    } else if (strcmp(line, "run") == 0) {
        obey(sim::TestRequest::Run, millis());
    } else if (strcmp(line, "stress") == 0) {
        obey(sim::TestRequest::Stress, millis());
    } else if (strcmp(line, "release") == 0) {
        obey(sim::TestRequest::Stop, millis());
    } else if (strcmp(line, "status") == 0) {
        report(millis());
    } else if (strcmp(line, "watch") == 0) {
        watching = true;
    } else if (strcmp(line, "servos on") == 0) {
        outputs.servos(true);
        Serial.println("steering servos follow the core's command");
    } else if (strcmp(line, "servos off") == 0) {
        outputs.servos(false);
        Serial.println("steering servos without pulses");
    } else if (strcmp(line, "battery real") == 0) {
        pretendVolts = -1.0F;
        Serial.println("battery: from the monitor");
    } else if (strncmp(line, "battery ", 8) == 0) {
        pretendVolts = static_cast<float>(atof(line + 8));
        Serial.printf("battery: pretending %.2f V\n", static_cast<double>(pretendVolts));
    } else if (strcmp(line, "motion sensor") == 0) {
        haveGravity = false;
        realMotion = true;
        Serial.println("motion: from the sensor");
    } else if (strcmp(line, "motion model") == 0) {
        realMotion = false;
        Serial.println("motion: from the model");
    } else {
        Serial.println("status | watch (Enter stops) | servos on|off | motion model|sensor | battery <volts>|real | inject <test number> | run | stress | release");
    }
}

void readConsole()
{
    static std::array<char, 32> line{};
    static size_t used = 0;
    while (Serial.available() > 0) {
        const char c = static_cast<char>(Serial.read());
        if ((c == '\r') || (c == '\n')) {
            line[used] = '\0';
            if (watching) {
                watching = false;
            } else if (used > 0) {
                handle(line.data());
            }
            used = 0;
        } else if (used < (line.size() - 1)) {
            line[used++] = c;
        }
    }
}

}  // namespace

void setup()
{
    for (const uint8_t pin : {kMotorEnablePin, kMotorForwardPin, kMotorReversePin}) {   // the traction motor stays off
        digitalWrite(pin, LOW);
        pinMode(pin, OUTPUT);
    }
    Serial.begin(kBaud);
    Wire.begin(kSdaBus0, kSclBus0, kBusHz);
    Wire.setTimeOut(kBusTimeoutMs);
    if (store.begin(kStore)) {
        storedEmpty = store.getBool(kStoreEmpty, false);
        gauge = BatteryGauge{storedEmpty};
        if (storedEmpty) {
            Serial.println("battery: found empty before this restart; a pack of 7.2 V or more ends that");
        }
    } else {
        Serial.println("store MISSING: an empty pack is not kept over a restart");
    }
    startRangers();
    delay(300);
    Serial.println("\nvehicle, bench build: speed from a model, traction motor held off. `help` lists the commands.");
    const bool lights = pca.begin(Wire);
    const bool motion = startMotion(Wire);
    const bool frame = frames::golden::check();
    const bool radio = frame && radioQueue.begin() && sdv::esp32::radioStart(onRadio);
    const bool rangers = startRangerTask();
    if (!screen.begin(Wire)) {
        Serial.println("display MISSING");
    }
    Serial.printf("PWM module %s, motion sensor %s, frame check %s, radio %s, rangers %s\n", lights ? "ok" : "MISSING", motion ? "ok" : "MISSING", frame ? "ok" : "FAILED", radio ? "ok" : "FAILED",
                  rangers ? "ok" : "FAILED");
    if (!radio) {
        for (;;) {
            delay(1000);
        }
    }
}

void loop()
{
    static uint32_t periodAtMs = 0;
    static uint32_t periods = 0;
    static uint32_t batteryAtMs = 0;
    static uint32_t reportAtMs = 0;
    readConsole();
    const uint32_t nowMs = millis();
    takeCommands(nowMs);
    if ((nowMs - batteryAtMs) >= kBatteryPeriodMs) {
        batteryAtMs = nowMs;
        readPack(nowMs);
    }
    if ((nowMs - periodAtMs) >= kPeriodMs) {
        periodAtMs = nowMs;
        drive(nowMs);
        sendState(nowMs, periods);
        if ((periods % kShowEveryPeriods) == 0) {
            show(nowMs);
        }
        screen.step();
        ++periods;
        outputs.apply(command, alone(nowMs), model.gear(), nowMs);
    }
    if (watching && ((nowMs - reportAtMs) >= kReportPeriodMs)) {
        reportAtMs = nowMs;
        report(nowMs);
    }
    delay(1);
}
