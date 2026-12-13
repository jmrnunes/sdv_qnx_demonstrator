/* The vehicle's firmware (env vehicle; docs/hardware/vehicle_pinout.md, docs/architecture/link_frame.md). Built up one part at a time, each part measured on the
 * truck before the next (docs/studies/S17_trio_redo.md).
 *
 * Step A, the radio only: every kPeriodMs it sends its one frame (type 1; parts with no data yet are marked unusable), and it takes the drive command (type 4,
 * unit 3: the safety core's, or the gateway's failsafe when the core is out, told apart by the error code). No command for kAloneAfterMs and the vehicle is on
 * its own (its safe state); every entry into it is printed with the silence that caused it, and the reason of the last restart is printed at start, so that a
 * blink of the hazard lights can be explained afterwards. The traction motor's pins are held low from the first instruction (until step C drives it).
 *
 * Step B, the lights and the two steering servos on the PWM module (outputs.hpp, pca9685.hpp, bus 0): applied when a command arrives and again every period
 * (blinking, and the safe state: hazard lights, brake light, wheels straight).
 *
 * Step C, the traction motor (traction.hpp, the calibrated start duties and limits): driven in 'D' and 'R' while commands arrive and the brake is not pressed; off
 * (it coasts) when braking, in another gear, or on its own. Each change of duty is printed.
 *
 * Step D1, the speed (speed_sensor.hpp: the AS5600 on bus 1, read by its own task, every 2 ms until step E, every 800 us since), taken every kSpeedWindowMs and sent full-size in the state part of the
 * frame. The corner distances are not read yet, so they go as "nothing there" and the state's valid bit stays clear: nothing downstream may trust the part yet.
 *
 * Step D2, the battery (the INA219 on bus 0, read every kBatteryReadMs; battery_gauge.hpp, fed once a second): the gauge caps the throttle of a low pack and stops the
 * motor of an empty one (kept over a restart in the board's flash), and the drive part of the frame carries the engaged gear, the gauge and its warnings. The motor's
 * temperature and speed are not measured: sent as 0. The REPORT line gives the lowest and highest voltage of each window, to see a dip under load.
 *
 * Step D3, the four ultrasonic corners (corner_rangers.hpp: a task of their own, one corner every 25 ms, the echo timed by an interrupt, no busy wait): sent
 * full-size in the state part, "nothing there" for no echo; the state's valid bit is set while all four are current.
 *
 * Step D4, the motion sensor (motion_measure.hpp on bus 0, read every period): accelerations full-size with gravity removed, rates, roll and pitch, and the front
 * steering angle the vehicle has applied (from the calibrated table), in the motion part of the frame. A failed reading leaves the part out of that frame.
 *
 * Step D5, the small display (status_screen.hpp): the pack, the speed and gear, the steering, and who commands (the core, the gateway's failsafe, or nobody). The text
 * is set every kScreenTextPeriods; the display's own task, at the lowest priority, draws and sends it (status_screen.hpp), so the loop never runs the display.
 *
 * Step E, the brake (brake_control.hpp): with brake asked in D or R, the motor pushes against the gear in proportion to the brake while the truck still moves, with
 * the time limit, the anti-lock style cap and the last-resort short-brake pulse described there. The motor runs on a tick of its own (kMotorTickMs), as the brake's
 * ramps count ticks; the throttle still acts at once when a command arrives. The brake takes the speed sensor's latest sample (read every 800 us,
 * direction filtered, speed_sensor.hpp); the frame's speed stays over kSpeedWindowMs. In P and N, and on its own, the motor coasts as in step C.
 *
 * Step F, inertia on the throttle (traction.hpp, coastDown): let off, the duty falls at most kCoastDownPctPerS instead of at once, so the wheels slow gradually;
 * more throttle still acts at once. Brake, another gear, a change between D and R, or on its own: off at once, as before.
 *
 * Step G, the motor's rpm in the drive part, from the wheel speed through the gearbox (speed_sensor.hpp, motorRpm). The motor's temperature is not measured
 * and the lights are not fed back (the truck only obeys the commands): both stay 0.
 *
 * Step H (env vehicle_faults only, -DSDV_FAULT_TESTS; fault_tests.hpp): fault injection while driving. The Logs application's Run starts a run of the truck's
 * own tests and the Pi's, round and round until Stop; the running test's faults go into the frame the truck sends, never into what it acts on. The env vehicle
 * has none of it.
 *
 * Every kReportMs it prints one line of counters (esp32/common/link_stats.hpp) as key=value words for the measurement logger: frames heard from the remote and the
 * core, missing, restarts, the longest silence, the relay latency (remote frame heard -> the gateway's command made from it heard), the loop's longest gap. The
 * counts are since the start; the longest silence and the latency are for the last window and for the whole run. */
#include <Arduino.h>
#include <Preferences.h>
#include <Wire.h>
#include <esp_log.h>
#include <esp_system.h>

#include <array>

#include "frame.hpp"
#include "golden.hpp"
#include "link_stats.hpp"
#include "motion_measure.hpp"
#include "outputs.hpp"
#include "pca9685.hpp"
#include "pins.hpp"
#include "radio.hpp"
#include "radio_queue.hpp"
#include "sensors.hpp"
#include "battery_gauge.hpp"
#include "calibration_values.hpp"
#include "corner_rangers.hpp"
#include "sim_signals.hpp"
#include "speed_sensor.hpp"
#include "brake_control.hpp"
#include "status_screen.hpp"
#include "traction.hpp"
#ifdef SDV_FAULT_TESTS
#include "fault_tests.hpp"
#include "injected_values.hpp"
#endif

namespace frames = sdv::link;
namespace sim = sdv::sim;
using sdv::esp32::LinkStats;

namespace {

constexpr uint32_t kBaud = 115200;
constexpr uint32_t kPeriodMs = 30;         // the vehicle's frame, as every sender of the link
constexpr uint32_t kAloneAfterMs = 500;    // no command for this long: the vehicle is on its own
constexpr uint32_t kReportMs = 5000;
constexpr uint32_t kBus0Hz = 400000;
constexpr uint16_t kBus0TimeoutMs = 50;
constexpr uint32_t kSpeedWindowMs = 100;                                 // the speed in the frame and for the motion sensor
constexpr uint32_t kMotorTickMs = sdv::vehicle::BrakeControl::kTickMs;   // the motor and the brake
constexpr float kStandardGravity = 9.80665F;
constexpr uint32_t kScreenTextPeriods = 10;   // the text 3 times a second; a whole picture takes about 33 ms of the display's task
constexpr uint32_t kBatteryReadMs = 100;
constexpr uint32_t kGaugeMs = 1000;           // the gauge averages over 20 s: once a second is enough
constexpr const char* kStore = "vehicle";     // the flash keeps over a restart that the pack was found empty
constexpr const char* kStoreEmpty = "empty";

sdv::esp32::RadioQueue radioQueue;
uint32_t radioQueueFull = 0;   // written by the Wi-Fi task only

void onRadio(const uint8_t* uncheckedData, size_t uncheckedSize)
{
    if (!radioQueue.push(uncheckedData, uncheckedSize, static_cast<uint32_t>(micros()))) {
        ++radioQueueFull;
    }
}

/* ---- the link ---- */
uint32_t counter = 0;
uint32_t sent = 0;
uint32_t sendRefused = 0;
uint32_t refusedDecode = 0;
LinkStats window;
LinkStats run;

/* ---- the command ---- */
sim::DriveCommand command{};
uint32_t commandAtMs = 0;
bool haveCommand = false;
bool alone = true;
uint32_t aloneEntries = 0;
uint8_t lastErrorCode = 0xFF;
uint8_t engagedGear = 'P';   // the command may carry no gear (0): the vehicle keeps the one it has

/* ---- the outputs ---- */
sdv::vehicle::Pca9685 pca;
sdv::vehicle::Outputs outputs{pca};
bool pcaOk = false;
sdv::vehicle::Traction traction;
sdv::vehicle::BrakeControl brake;
uint32_t brakeTimeouts = 0;   // for the REPORT line
uint32_t brakePulses = 0;

/* ---- the sensors ---- */
sdv::vehicle::SpeedSensor speedSensor;
bool speedOk = false;
bool rangersOk = false;
float wheelSpeedMps = 0.0F;   // signed, at the truck's own size, over the last window
uint32_t speedAtMs = 1;       // when that window ended (never zero)
float forwardAccelMps2 = 0.0F;   // the motion sensor's last x (forward), gravity removed; for the brake's last-resort pulse
sdv::vehicle::MotionMeasure motionMeasure;
bool motionOk = false;
uint32_t motionReads = 0;
uint32_t motionFails = 0;
sdv::vehicle::BatteryGauge gauge;
#ifdef SDV_FAULT_TESTS
/* ---- fault injection while driving (fault_tests.hpp) ---- */
sdv::vehicle::FaultTests faultTests;
sdv::injection::Inputs faultInputs;   // of the test in hand, for this period's frame
bool faulty = false;                  // a test is in hand this period
uint32_t periods = 0;                 // for what a test makes wrong in single frames
sim::Motion healthyMotion;            // the last motion read outside a fault, for a frozen sensor
bool driverRally = false;             // the remote's rally switch, for the tests that start from it
#endif
Preferences store;
bool storedEmpty = false;
float batteryVolts = 0.0F;
float batteryMinV = 99.0F;    // over the report window
float batteryMaxV = 0.0F;
uint32_t batteryFails = 0;

/* The motor. Without brake (or on its own) the throttle drives it at once, whenever this is called. With brake the brake decides (brake_control.hpp), on its
 * own tick only (`tick`: the kMotorTickMs tick), since its ramps count ticks; between ticks the motor keeps the brake's last output. */
void driveMotor(bool aloneNow, bool tick, uint32_t nowMs)
{
    const int before = traction.dutyPct();
    const bool shortedBefore = traction.shorted();
    if (aloneNow || (command.brakePct == 0)) {
        brake.reset();
        traction.drive(static_cast<char>(engagedGear), gauge.allowedThrottle(command.throttlePct), !aloneNow, nowMs);
    } else if (tick) {
        const bool timedOutBefore = brake.timedOut();
        const bool pulseBefore = brake.pulseFired();
        sdv::vehicle::BrakeInput in;
        in.brakePct = command.brakePct;
        in.gear = static_cast<char>(engagedGear);
        in.speed = speedSensor.sampleSize();
        in.direction = speedSensor.sampleDirection();
        in.accelXG = forwardAccelMps2 / kStandardGravity;
        in.nowMs = nowMs;
        const sdv::vehicle::BrakeOutput out = brake.step(in);
        if (out.drive == sdv::vehicle::BrakeDrive::Thrust) {
            traction.push(out.forward, out.dutyPct);   // against the turning, as the brake measured it (brake_control.hpp)
        } else if (out.drive == sdv::vehicle::BrakeDrive::Short) {
            traction.shortBrake(out.dutyPct);
        } else {
            traction.off();
        }
        brakeTimeouts += (brake.timedOut() && !timedOutBefore) ? 1U : 0U;
        brakePulses += (brake.pulseFired() && !pulseBefore) ? 1U : 0U;
    }
    if ((traction.dutyPct() != before) || (traction.shorted() != shortedBefore)) {
        Serial.printf("%lu ms: motor duty %+d %%%s (gear %c, throttle %u %%, brake %u %%, speed %.1f, brake cap %.0f %%%s)\n", static_cast<unsigned long>(nowMs),
                      traction.dutyPct(), traction.shorted() ? " SHORTED" : "", static_cast<char>(engagedGear), static_cast<unsigned>(command.throttlePct),
                      static_cast<unsigned>(command.brakePct), static_cast<double>(speedSensor.sampleSize() * static_cast<float>(speedSensor.sampleDirection())), static_cast<double>(brake.authorityPct()),
                      brake.timedOut() ? ", TIMED OUT" : "");
    }
}

/* The outputs and the motor from the command as it stands; `alone`: on its own. */
void actuate(bool aloneNow, uint32_t nowMs)
{
    outputs.apply(command, aloneNow, static_cast<char>(engagedGear), nowMs);
    driveMotor(aloneNow, false, nowMs);
}

const char* resetReason()
{
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON: return "power on";
        case ESP_RST_EXT: return "external pin";
        case ESP_RST_SW: return "software";
        case ESP_RST_PANIC: return "panic";
        case ESP_RST_INT_WDT: return "interrupt watchdog";
        case ESP_RST_TASK_WDT: return "task watchdog";
        case ESP_RST_WDT: return "other watchdog";
        case ESP_RST_DEEPSLEEP: return "deep sleep";
        case ESP_RST_BROWNOUT: return "BROWNOUT";
        case ESP_RST_SDIO: return "sdio";
        default: return "unknown";
    }
}

void sendFrame(frames::Frame f)
{
    f.counter = counter++;   // the counter goes on when a test holds a frame back: the receiver then sees what is missing
#ifdef SDV_FAULT_TESTS
    sdv::injection::Packet packet;   // through the injector: the test tag, and the running test's damage, delay or silence
    ++sent;
    if (faultTests.apply(f, f.timestampMs, packet) && ((packet.size == 0) || !sdv::esp32::radioSend(packet.bytes.data(), packet.size))) {
        ++sendRefused;
    }
#else
    std::array<uint8_t, frames::kMaxRawSize> raw{};
    const size_t n = frames::encodeRaw(f, raw.data(), raw.size());
    ++sent;
    if ((n == 0) || !sdv::esp32::radioSend(raw.data(), n)) {
        ++sendRefused;
    }
#endif
}

sdv::vehicle::StatusScreen screen;
bool screenOk = false;

void updateScreen(uint32_t nowMs)
{
    static uint32_t periods = 0;
    if ((periods++ % kScreenTextPeriods) == 0) {
        sdv::vehicle::StatusScreen::Lines lines{};
        const sdv::vehicle::BatteryStage stage = gauge.stage();
        const char* mark = (stage == sdv::vehicle::BatteryStage::Empty) ? "OFF" : ((stage == sdv::vehicle::BatteryStage::Limited) ? "LIM" : ((stage == sdv::vehicle::BatteryStage::Low) ? "LOW" : ""));
        snprintf(lines[0].data(), lines[0].size(), "pack %4.2fV %3u%% %s", static_cast<double>(batteryVolts), static_cast<unsigned>(gauge.percent()), mark);
        snprintf(lines[1].data(), lines[1].size(), "speed %5.1f km/h %c", static_cast<double>(wheelSpeedMps * 3.6F), static_cast<char>(engagedGear));
        snprintf(lines[2].data(), lines[2].size(), "full size %4.0f km/h", static_cast<double>(wheelSpeedMps * 3.6F * sdv::calibration::kModelLengthScale));
        snprintf(lines[3].data(), lines[3].size(), "steering %+d %%", static_cast<int>(command.steeringPct));
#ifdef SDV_FAULT_TESTS
        if (faultTests.runOn()) {
            snprintf(lines[3].data(), lines[3].size(), (faultTests.running() != 0) ? "RUN: TEST %u" : "RUN: waiting", static_cast<unsigned>(faultTests.running()));
        }
#endif
        if (alone) {
            snprintf(lines[4].data(), lines[4].size(), "NO COMMAND");
        } else {
            snprintf(lines[4].data(), lines[4].size(), "%s T%u B%u", (command.errorCode == sim::kErrorCoreOut) ? "FAILSAFE" : "core", static_cast<unsigned>(command.throttlePct),
                     static_cast<unsigned>(command.brakePct));
        }
        screen.set(lines);   // the display's own task draws and sends it (status_screen.hpp)
    }
    (void)nowMs;
}

/* A corner's distance at the model's size in mm (0: no echo) as the vehicle sends it: full-size, "nothing there" for no echo. */
uint16_t fullSizeMm(uint32_t modelMm)
{
    if (modelMm == 0) {
        return sim::kNothingThereMm;
    }
    const float mm = static_cast<float>(modelMm) * sdv::calibration::kModelLengthScale;
    return (mm >= static_cast<float>(sim::kNothingThereMm - 1)) ? static_cast<uint16_t>(sim::kNothingThereMm - 1) : static_cast<uint16_t>(mm);
}

/* The state part: the four corners (front left, front right, rear left, rear right), the speed in full-size mm/s (the vehicle scales, docs/architecture/calibration.md)
 * and the flags (bit 0: valid, while all four corners are current). */
frames::Frame statePart(uint32_t nowMs)
{
    frames::Frame f = sim::vehicleState(nowMs);
    const sdv::vehicle::CornerRanges ranges = sdv::vehicle::cornerRanges(nowMs);
    for (size_t corner = 0; corner < 4; ++corner) {
        frames::putLe16(f.payload.data() + (2 * corner), rangersOk ? fullSizeMm(ranges.mm[corner]) : sim::kNothingThereMm);
    }
    const float fullSizeMmPerS = fabsf(wheelSpeedMps) * sdv::calibration::kModelLengthScale * 1000.0F;
    frames::putLe16(f.payload.data() + 8, (fullSizeMmPerS >= 65535.0F) ? static_cast<uint16_t>(65535) : static_cast<uint16_t>(fullSizeMmPerS));
    f.payload[10] = (rangersOk && ranges.current) ? 1 : 0;
    return f;
}

/* The drive part: the engaged gear, motor speed (from the wheel speed through the gearbox, speed_sensor.hpp), the gauge, motor temperature (not measured: 0),
 * lights (0: the remote and the core command them, the truck only obeys and gives no feedback), the battery's warnings. */
frames::Frame drivePart(uint32_t nowMs)
{
    frames::Frame f = sim::vehicleDrive(nowMs);
    f.payload[0] = engagedGear;
    frames::putLe16(f.payload.data() + 1, sdv::vehicle::motorRpm(wheelSpeedMps));
    f.payload[3] = gauge.percent();
    f.payload[4] = 0;
    f.payload[5] = 0;
    uint8_t warnings = 0;
    const sdv::vehicle::BatteryStage stage = gauge.stage();
    if (stage != sdv::vehicle::BatteryStage::Normal) {
        warnings = static_cast<uint8_t>(warnings | sim::kWarnBattery);
    }
    if (stage == sdv::vehicle::BatteryStage::Limited) {
        warnings = static_cast<uint8_t>(warnings | sim::kWarnPowerLimited);
    }
    if (stage == sdv::vehicle::BatteryStage::Empty) {
        warnings = static_cast<uint8_t>(warnings | sim::kWarnNoDrive);
    }
    f.payload[6] = warnings;
    return f;
}

/* The motion part, read now; false if the sensor did not answer. */
bool motionPart(uint32_t nowMs, frames::Frame& out)
{
    if (!motionOk) {
        return false;
    }
    sim::Motion measured;
    if (!motionMeasure.update(Wire, wheelSpeedMps, speedAtMs, measured)) {
        ++motionFails;
        return false;
    }
    ++motionReads;
    forwardAccelMps2 = measured.axMps2;
    measured.frontSteerRad = sim::frontRadians(alone ? static_cast<int8_t>(0) : command.steeringPct);   // the angle applied (straight when on its own)
#ifdef SDV_FAULT_TESTS
    if (faulty && (faultInputs.motion != sdv::injection::Motion::AsModelled)) {   // only what goes out; the brake above took the real reading
        sim::disturbMotion(faultInputs, healthyMotion, measured.frontSteerRad, periods, measured);
    } else {
        healthyMotion = measured;
    }
#endif
    out = sim::motionFrame(measured, nowMs);
    return true;
}

void sendVehicleFrame(uint32_t nowMs)
{
#ifdef SDV_FAULT_TESTS
    faulty = faultTests.inputs(nowMs, faultInputs);
    ++periods;
    frames::Frame state = statePart(nowMs);
    if (faulty) {
        sim::reportFaults(faultInputs, periods, true, state);   // the corners where the test puts nothing keep what the sensors read
    }
#else
    const frames::Frame state = statePart(nowMs);
#endif
    const frames::Frame drive = drivePart(nowMs);
    frames::Frame motion = sim::vehicleState(nowMs);   // stands for the part until read: not marked usable, it goes as zeros
    const bool haveMotion = motionPart(nowMs, motion);
    const uint8_t parts = static_cast<uint8_t>((speedOk ? sim::kPartState : 0) | (haveMotion ? sim::kPartMotion : 0) | ((gauge.present() || gauge.latched()) ? sim::kPartDrive : 0));
    frames::Frame f = sim::vehicleFrame(state, motion, drive, parts);
    f.timestampMs = nowMs;
    sendFrame(f);
}

void takeCommand(const sim::DriveCommand& received, uint32_t nowMs)
{
    if (received.errorCode != lastErrorCode) {
        Serial.printf("%lu ms: command error code now %u (%s)\n", static_cast<unsigned long>(nowMs), static_cast<unsigned>(received.errorCode),
                      (received.errorCode == sim::kErrorNone) ? "the safety core" : ((received.errorCode == sim::kErrorCoreOut) ? "core out: the gateway's failsafe" : "unknown"));
        lastErrorCode = received.errorCode;
    }
    command = received;
    commandAtMs = nowMs;
    haveCommand = true;
    if ((command.gear == 'P') || (command.gear == 'R') || (command.gear == 'N') || (command.gear == 'D')) {
        engagedGear = command.gear;
    }
    if (alone) {
        alone = false;
        Serial.printf("%lu ms: commands again, no longer on its own\n", static_cast<unsigned long>(nowMs));
    }
    actuate(false, nowMs);   // at once, not at the next period
}

void handle(const sdv::esp32::RadioItem& item)
{
    frames::Frame f;
    if (frames::decodeRaw(item.uncheckedBytes.data(), item.uncheckedSize, f) != frames::DecodeStatus::Ok) {
        ++refusedDecode;
        return;
    }
    window.heard(f.unit, f.counter, item.receivedAtUs);
    run.heard(f.unit, f.counter, item.receivedAtUs);
    if ((f.unit == sim::kUnitRemote) && (f.type == sim::kTypeRemoteDemands)) {
        window.remoteFrame(item.receivedAtUs);
        run.remoteFrame(item.receivedAtUs);
#ifdef SDV_FAULT_TESTS
        if (f.length == sim::kRemoteDemandsLength) {
            driverRally = (f.payload[4] & sim::kButtonRally) != 0;
        }
#endif
        return;
    }
#ifdef SDV_FAULT_TESTS
    if ((f.unit == sim::kUnitCore) && (f.type == sim::kTypeTestRequest)) {
        faultTests.request(f, millis());
        return;
    }
#endif
    sim::DriveCommand received;
    if ((f.unit == sim::kUnitCore) && sim::readDriveCommand(f, received)) {
        if (received.errorCode == sim::kErrorCoreOut) {   // only the failsafe's commands are made from a remote frame
            window.relayedCommand(item.receivedAtUs);
            run.relayedCommand(item.receivedAtUs);
        }
        takeCommand(received, millis());
    }
}

void checkAlone(uint32_t nowMs)
{
    if (!alone && (nowMs - commandAtMs) > kAloneAfterMs) {
        alone = true;
        ++aloneEntries;
        Serial.printf("%lu ms: ON ITS OWN: no command for %lu ms (entry %lu)\n", static_cast<unsigned long>(nowMs), static_cast<unsigned long>(nowMs - commandAtMs),
                      static_cast<unsigned long>(aloneEntries));
    }
}

void printUnit(const char* name, const LinkStats::Unit& total, const LinkStats::Unit& win)
{
    Serial.printf(" %s_heard=%lu %s_missing=%lu %s_restarts=%lu %s_silence_ms=%.1f %s_silence_run_ms=%.1f %s_over500=%lu", name, static_cast<unsigned long>(total.heard), name,
                  static_cast<unsigned long>(total.missing), name, static_cast<unsigned long>(total.restarts), name, static_cast<double>(win.longestSilenceUs) / 1000.0, name,
                  static_cast<double>(total.longestSilenceUs) / 1000.0, name, static_cast<unsigned long>(total.longSilences));
}

void report(uint32_t nowMs, uint32_t loopGapMs)
{
    const LinkStats::Latency w = window.latency();
    const LinkStats::Latency r = run.latency();
    Serial.printf("REPORT t_ms=%lu sent=%lu send_refused=%lu send_error=%s decode_refused=%lu queue_full=%lu", static_cast<unsigned long>(nowMs), static_cast<unsigned long>(sent),
                  static_cast<unsigned long>(sendRefused), sdv::esp32::radioLastSendError(), static_cast<unsigned long>(refusedDecode), static_cast<unsigned long>(radioQueueFull));
    printUnit("remote", run.unit(sim::kUnitRemote), window.unit(sim::kUnitRemote));
    printUnit("core", run.unit(sim::kUnitCore), window.unit(sim::kUnitCore));
    Serial.printf(" relay_n=%lu relay_unpaired=%lu relay_median_ms=%.2f relay_p99_ms=%.2f relay_max_ms=%.2f", static_cast<unsigned long>(w.count), static_cast<unsigned long>(w.unpaired),
                  static_cast<double>(w.medianUs) / 1000.0, static_cast<double>(w.p99Us) / 1000.0, static_cast<double>(w.maxUs) / 1000.0);
    Serial.printf(" relay_run_n=%lu relay_run_unpaired=%lu relay_run_median_ms=%.2f relay_run_p99_ms=%.2f relay_run_max_ms=%.2f", static_cast<unsigned long>(r.count),
                  static_cast<unsigned long>(r.unpaired), static_cast<double>(r.medianUs) / 1000.0, static_cast<double>(r.p99Us) / 1000.0, static_cast<double>(r.maxUs) / 1000.0);
    Serial.printf(" speed_reads=%lu speed_fails=%lu speed_mps=%.3f", static_cast<unsigned long>(speedSensor.reads()), static_cast<unsigned long>(speedSensor.fails()),
                  static_cast<double>(wheelSpeedMps));
    Serial.printf(" battery_v=%.2f battery_min_v=%.2f battery_max_v=%.2f battery_fails=%lu gauge_pct=%u gauge_stage=%d", static_cast<double>(batteryVolts),
                  static_cast<double>(batteryMinV), static_cast<double>(batteryMaxV), static_cast<unsigned long>(batteryFails), static_cast<unsigned>(gauge.percent()),
                  static_cast<int>(gauge.stage()));
    batteryMinV = 99.0F;
    batteryMaxV = 0.0F;
    const sdv::vehicle::CornerRanges ranges = sdv::vehicle::cornerRanges(nowMs);
    Serial.printf(" corners_mm=%lu,%lu,%lu,%lu corners_current=%d corner_timeouts=%lu", static_cast<unsigned long>(ranges.mm[0]), static_cast<unsigned long>(ranges.mm[1]),
                  static_cast<unsigned long>(ranges.mm[2]), static_cast<unsigned long>(ranges.mm[3]), ranges.current ? 1 : 0,
                  static_cast<unsigned long>(sdv::vehicle::cornerTimeouts()));
    Serial.printf(" motion_reads=%lu motion_fails=%lu", static_cast<unsigned long>(motionReads), static_cast<unsigned long>(motionFails));
    Serial.printf(" brake_timeouts=%lu brake_pulses=%lu pca=%d duty=%d loop_gap_ms=%lu alone=%d alone_entries=%lu error_code=%u\n", static_cast<unsigned long>(brakeTimeouts), static_cast<unsigned long>(brakePulses), pcaOk ? 1 : 0, traction.dutyPct(), static_cast<unsigned long>(loopGapMs), alone ? 1 : 0, static_cast<unsigned long>(aloneEntries),
                  static_cast<unsigned>(command.errorCode));
    window.newWindow();
}

[[noreturn]] void stop(const char* why)
{
    for (;;) {
        Serial.printf("vehicle: %s; stopped\n", why);
        delay(2000);
    }
}

}  // namespace

void setup()
{
    for (const uint8_t pin : {sdv::vehicle::kMotorEnablePin, sdv::vehicle::kMotorForwardPin, sdv::vehicle::kMotorReversePin}) {   // the traction motor stays off
        digitalWrite(pin, LOW);
        pinMode(pin, OUTPUT);
    }
    Serial.setTxBufferSize(2048);   // a REPORT line is about 600 characters: with the default buffer, printing it held the loop up to 44 ms (S17, step A)
    Serial.begin(kBaud);
    Serial.printf("\nvehicle: started, last reset: %s\n", resetReason());
    if (!frames::golden::check()) {
        stop("the frame code fails its golden check on this chip");
    }
    if (!radioQueue.begin() || !sdv::esp32::radioStart(onRadio)) {
        stop("the radio did not start");
    }
    esp_log_level_set("Wire", ESP_LOG_NONE);   // a device that does not answer must not flood the console
    Wire.begin(sdv::vehicle::kSdaBus0, sdv::vehicle::kSclBus0, kBus0Hz);
    Wire.setTimeOut(kBus0TimeoutMs);
    pcaOk = pca.begin(Wire);
    outputs.servos(true);
    traction.begin();
    speedOk = speedSensor.begin();
    if (store.begin(kStore)) {
        storedEmpty = store.getBool(kStoreEmpty, false);
        gauge = sdv::vehicle::BatteryGauge{storedEmpty};
    }
    rangersOk = sdv::vehicle::startCornerRangers();
    motionOk = sdv::vehicle::startMotion(Wire);
    screenOk = screen.begin(Wire) && screen.startTask();
    float volts = 0.0F;
    const bool batteryOk = sdv::vehicle::readBatteryVolts(Wire, volts);
    Serial.printf("vehicle: step G (radio, lights, steering servos, motor, speed, battery, corners, motion, display, brake, throttle inertia, rpm in the frame), radio on, PWM module %s, speed sensor %s, magnet %s, battery monitor %s (%.2f V), corner task %s, motion sensor %s, display %s%s\n",
                  pcaOk ? "ok" : "MISSING", speedOk ? "ok" : "MISSING", speedSensor.magnet() ? "seen" : "NOT seen", batteryOk ? "ok" : "MISSING", static_cast<double>(volts),
                  rangersOk ? "ok" : "FAILED", motionOk ? "ok" : "MISSING", screenOk ? "ok" : "MISSING", storedEmpty ? ", pack was found EMPTY before this restart" : "");
#ifdef SDV_FAULT_TESTS
    Serial.println("vehicle: step H, fault injection while driving: waiting for Run from the Logs application");
#endif
}

void loop()
{
    static uint32_t periodAt = 0;
    static uint32_t reportAt = 0;
    static uint32_t loopAt = 0;
    static uint32_t loopGapMs = 0;
    const uint32_t nowMs = millis();
    if (loopAt != 0) {
        loopGapMs = ((nowMs - loopAt) > loopGapMs) ? (nowMs - loopAt) : loopGapMs;
    }
    loopAt = nowMs;

    sdv::esp32::RadioItem item;
    while (radioQueue.pop(item)) {
        handle(item);
    }
    if (haveCommand) {
        checkAlone(millis());
    }
    static uint32_t speedAt = 0;
    if (speedOk && ((nowMs - speedAt) >= kSpeedWindowMs)) {
        speedAt = nowMs;
        speedSensor.speed(nowMs, wheelSpeedMps);
        speedAtMs = nowMs | 1U;
    }
    static uint32_t motorAt = 0;
    if ((nowMs - motorAt) >= kMotorTickMs) {
        motorAt = nowMs;
        driveMotor(alone, true, nowMs);
    }
    static uint32_t batteryAt = 0;
    if ((nowMs - batteryAt) >= kBatteryReadMs) {
        batteryAt = nowMs;
        float volts = 0.0F;
        if (sdv::vehicle::readBatteryVolts(Wire, volts)) {
            batteryVolts = volts;
            batteryMinV = (volts < batteryMinV) ? volts : batteryMinV;
            batteryMaxV = (volts > batteryMaxV) ? volts : batteryMaxV;
        } else {
            ++batteryFails;
        }
    }
    static uint32_t gaugeAt = 0;
    if (((nowMs - gaugeAt) >= kGaugeMs) && (batteryVolts > 0.0F)) {
        gaugeAt = nowMs;
        const sdv::vehicle::BatteryStage before = gauge.stage();
        gauge.reading(batteryVolts, nowMs);
        if (gauge.stage() != before) {
            Serial.printf("%lu ms: battery stage now %d (0 normal, 1 low, 2 limited, 3 empty), gauge %u %%\n", static_cast<unsigned long>(nowMs), static_cast<int>(gauge.stage()),
                          static_cast<unsigned>(gauge.percent()));
        }
        if (gauge.latched() != storedEmpty) {
            storedEmpty = gauge.latched();
            store.putBool(kStoreEmpty, storedEmpty);
        }
    }
    if ((nowMs - periodAt) >= kPeriodMs) {
        periodAt = nowMs;
        sendVehicleFrame(nowMs);
        actuate(alone, nowMs);
        updateScreen(nowMs);
#ifdef SDV_FAULT_TESTS
        const float fullSizeMmPerS = fabsf(wheelSpeedMps) * sdv::calibration::kModelLengthScale * 1000.0F;
        const sim::Situation now{!alone && ((command.flags & sim::kFlagSafeState) == 0), (fullSizeMmPerS >= 65535.0F) ? static_cast<uint16_t>(65535) : static_cast<uint16_t>(fullSizeMmPerS),
                                 static_cast<char>(engagedGear), command.steeringPct, driverRally};
        faultTests.step(now, nowMs);
#endif
    }
    if ((nowMs - reportAt) >= kReportMs) {
        reportAt = nowMs;
        report(nowMs, loopGapMs);
        loopGapMs = 0;
    }
    delay(1);
}
