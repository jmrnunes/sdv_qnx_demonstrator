/* Bring-up of the vehicle board, one device at a time, from the serial console (115200 baud; `help`). The traction motor is held off: its three pins are driven
 * low and nothing here changes them. Nothing is sent or received by radio. */
#include <Arduino.h>
#include <Wire.h>

#include <array>
#include <cstring>

#include "display.hpp"
#include "pca9685.hpp"
#include "pins.hpp"
#include "selfcheck.hpp"
#include "sensors.hpp"

using namespace sdv::vehicle;

namespace {

constexpr uint32_t kBaud = 115200;
constexpr uint32_t kBusHz = 400000;
constexpr uint16_t kBusTimeoutMs = 50;
constexpr uint32_t kBlinkHalfMs = 500;
constexpr uint32_t kWatchPeriodMs = 500;
constexpr uint8_t kBeeperLedc = 0;
constexpr uint16_t kServoMinUs = 1000;
constexpr uint16_t kServoMaxUs = 2000;

struct Light {
    const char* name;
    uint8_t channel;
};
constexpr std::array<Light, 12> kLights{{{"right", 0}, {"left", 1}, {"brake", 2}, {"low", 3}, {"high", 4}, {"fog", 5}, {"reverse", 6},
                                         {"red", 7}, {"green", 8}, {"blue", 9}, {"spare1", 10}, {"spare2", 11}}};
struct Servo {
    const char* name;
    uint8_t channel;
};
constexpr std::array<Servo, 3> kServos{{{"rear", 13}, {"park", 14}, {"front", 15}}};

enum class Glow : uint8_t { Off, On, Dim, Blink };

Pca9685 pca;
bool pcaReady = false;
std::array<Glow, kLights.size()> glows{};
std::array<uint16_t, kLights.size()> written{};
bool watching = false;
uint32_t watchedAtMs = 0;

void holdMotorOff()
{
    for (const uint8_t pin : {kMotorEnablePin, kMotorForwardPin, kMotorReversePin}) {
        digitalWrite(pin, LOW);
        pinMode(pin, OUTPUT);
    }
}

const char* deviceName(uint8_t address, bool bus1)
{
    if (bus1) {
        return (address == kSpeedAddress) ? "speed sensor (AS5600)" : "unexpected";
    }
    switch (address) {
        case kPcaAddress:
            return "PWM driver (PCA9685)";
        case kImuAddress:
            return "motion sensor";
        case kBatteryAddress:
            return "battery monitor (INA219)";
        case kDisplayAddress:
            return "display";
        case 0x70:
            return "the PWM driver's all-call address";
        default:
            return "unexpected";
    }
}

void scanBus(TwoWire& bus, bool bus1)
{
    const uint8_t sda = bus1 ? kSdaBus1 : kSdaBus0;
    const uint8_t scl = bus1 ? kSclBus1 : kSclBus0;
    Serial.printf("bus %d (SDA %u, SCL %u):%s%s\n", bus1 ? 1 : 0, sda, scl, (digitalRead(sda) == LOW) ? "  SDA held low" : "", (digitalRead(scl) == LOW) ? "  SCL held low" : "");
    int found = 0;
    for (uint8_t address = 0x08; address < 0x78; ++address) {
        bus.beginTransmission(address);
        if (bus.endTransmission() == 0) {
            Serial.printf("  0x%02X  %s\n", address, deviceName(address, bus1));
            ++found;
        }
    }
    if (found == 0) {
        Serial.println("  nothing answers");
    }
}

void showSensors()
{
    Motion motion;
    if (readMotion(Wire, motion)) {
        Serial.printf("motion   id 0x%02X  accel %+.2f %+.2f %+.2f g  rates %+6.1f %+6.1f %+6.1f deg/s  %.1f C\n", motion.identity, motion.accelG[0], motion.accelG[1], motion.accelG[2],
                      motion.rateDegPerS[0], motion.rateDegPerS[1], motion.rateDegPerS[2], motion.temperatureC);
    } else {
        Serial.println("motion   no answer");
    }
    ShaftAngle angle;
    if (readShaftAngle(Wire1, angle)) {
        Serial.printf("speed    angle %4u of 4096  magnet %s%s%s\n", angle.counts, angle.magnet ? "seen" : "NOT seen", angle.weak ? ", too weak" : "", angle.strong ? ", too strong" : "");
    } else {
        Serial.println("speed    no answer");
    }
    float volts = 0.0F;
    if (readBatteryVolts(Wire, volts)) {
        Serial.printf("battery  %.2f V\n", volts);
    } else {
        Serial.println("battery  no answer");
    }
    Serial.print("ranges  ");
    for (uint8_t corner = 0; corner < kCorners; ++corner) {
        const uint32_t mm = readRangeMm(corner);
        if (mm == 0) {
            Serial.printf("  %s: no echo", kCornerNames[corner]);
        } else {
            Serial.printf("  %s: %u mm", kCornerNames[corner], static_cast<unsigned>(mm));
        }
        delay(10);   // let the echoes die before the next corner listens
    }
    Serial.println();
}

uint16_t countsFor(Glow glow, uint32_t nowMs)
{
    switch (glow) {
        case Glow::On:
            return kPcaFull;
        case Glow::Dim:
            return kPcaFull / 5;
        case Glow::Blink:
            return (((nowMs / kBlinkHalfMs) % 2) == 0) ? kPcaFull : 0;
        case Glow::Off:
            break;
    }
    return 0;
}

void updateLights(uint32_t nowMs)
{
    for (size_t i = 0; i < kLights.size(); ++i) {
        const uint16_t counts = countsFor(glows[i], nowMs);
        if (pcaReady && (counts != written[i]) && pca.set(kLights[i].channel, counts)) {
            written[i] = counts;
        }
    }
}

void lightCommand(const char* name, const char* what)
{
    Glow glow = Glow::Off;
    if (strcmp(what, "on") == 0) {
        glow = Glow::On;
    } else if (strcmp(what, "dim") == 0) {
        glow = Glow::Dim;
    } else if (strcmp(what, "blink") == 0) {
        glow = Glow::Blink;
    } else if (strcmp(what, "off") != 0) {
        Serial.println("light <name>|all on|dim|blink|off");
        return;
    }
    bool any = false;
    for (size_t i = 0; i < kLights.size(); ++i) {
        if ((strcmp(name, "all") == 0) || (strcmp(name, kLights[i].name) == 0)) {
            glows[i] = glow;
            any = true;
        }
    }
    if (!any) {
        Serial.print("lights:");
        for (const Light& light : kLights) {
            Serial.printf(" %s", light.name);
        }
        Serial.println(" all");
    } else if (!pcaReady) {
        Serial.println("the PWM driver did not answer at start (`restart`)");
    }
}

void servoCommand(const char* name, const char* what)
{
    for (const Servo& servo : kServos) {
        if (strcmp(name, servo.name) != 0) {
            continue;
        }
        const long micros = atol(what);
        if (strcmp(what, "off") == 0) {
            pca.set(servo.channel, 0);
            Serial.printf("%s servo: no pulses\n", servo.name);
        } else if ((micros >= kServoMinUs) && (micros <= kServoMaxUs)) {
            pca.pulse(servo.channel, static_cast<uint16_t>(micros));
            Serial.printf("%s servo (channel %u): %ld us\n", servo.name, servo.channel, micros);
        } else {
            Serial.printf("servo %s <%u..%u>|off   (1500 is the middle)\n", servo.name, kServoMinUs, kServoMaxUs);
        }
        return;
    }
    Serial.println("servo front|rear|park <microseconds>|off");
}

void beep(uint32_t hz, uint32_t ms)
{
    ledcWriteTone(kBeeperLedc, hz);
    delay(ms);
    ledcWriteTone(kBeeperLedc, 0);
}

void startDevices()
{
    pcaReady = pca.begin(Wire);
    written.fill(0);
    const bool motion = startMotion(Wire);
    Serial.printf("PWM driver %s, motion sensor %s\n", pcaReady ? "ready, all outputs off" : "does NOT answer", motion ? "awake" : "does NOT answer");
}

void help()
{
    Serial.println("scan                          who answers on the two I2C buses");
    Serial.println("sensors                       read every sensor once");
    Serial.println("watch                         read them twice a second until Enter");
    Serial.println("light <name>|all on|dim|blink|off");
    Serial.println("servo front|rear|park <1000..2000 us>|off");
    Serial.println("check                         the devices that can be judged without a person");
    Serial.println("display on|off                every pixel of the display lit, or dark");
    Serial.println("beep                          the buzzer");
    Serial.println("restart                       start the devices again (after plugging something in)");
    Serial.println("off                           all lights off, no servo pulses");
}

void handle(char* line)
{
    const char* word = strtok(line, " ");
    const char* first = strtok(nullptr, " ");
    const char* second = strtok(nullptr, " ");
    if (word == nullptr) {
        return;
    }
    if (strcmp(word, "scan") == 0) {
        scanBus(Wire, false);
        scanBus(Wire1, true);
    } else if (strcmp(word, "sensors") == 0) {
        showSensors();
    } else if (strcmp(word, "watch") == 0) {
        watching = true;
        Serial.println("watching; Enter stops");
    } else if ((strcmp(word, "light") == 0) && (first != nullptr) && (second != nullptr)) {
        lightCommand(first, second);
    } else if ((strcmp(word, "servo") == 0) && (first != nullptr) && (second != nullptr)) {
        servoCommand(first, second);
    } else if (strcmp(word, "check") == 0) {
        selfCheck(Wire, pca);
        written.fill(0);
    } else if ((strcmp(word, "display") == 0) && (first != nullptr)) {
        Serial.println(lightDisplay(Wire, strcmp(first, "on") == 0) ? "display told" : "display does not answer");
    } else if (strcmp(word, "beep") == 0) {
        beep(2000, 150);
        delay(80);
        beep(2500, 150);
    } else if (strcmp(word, "restart") == 0) {
        glows.fill(Glow::Off);
        startDevices();
    } else if (strcmp(word, "off") == 0) {
        glows.fill(Glow::Off);
        written.fill(0);
        pca.allOff();
    } else {
        help();
    }
}

}  // namespace

void setup()
{
    holdMotorOff();   // before anything else
    Serial.begin(kBaud);
    Wire.begin(kSdaBus0, kSclBus0, kBusHz);
    Wire1.begin(kSdaBus1, kSclBus1, kBusHz);
    Wire.setTimeOut(kBusTimeoutMs);
    Wire1.setTimeOut(kBusTimeoutMs);
    ledcSetup(kBeeperLedc, 2000, 10);
    ledcAttachPin(kBeeperPin, kBeeperLedc);
    startRangers();
    delay(300);
    Serial.println("\nvehicle board bring-up; the traction motor is held off. `help` lists the commands.");
    startDevices();
}

void loop()
{
    static std::array<char, 64> line{};
    static size_t used = 0;
    while (Serial.available() > 0) {
        const char c = static_cast<char>(Serial.read());
        if ((c == '\r') || (c == '\n')) {
            line[used] = '\0';
            if (watching) {
                watching = false;
                Serial.println("stopped");
            } else if (used > 0) {
                handle(line.data());
            }
            used = 0;
        } else if (used < (line.size() - 1)) {
            line[used++] = c;
        }
    }
    const uint32_t nowMs = millis();
    updateLights(nowMs);
    if (watching && ((nowMs - watchedAtMs) >= kWatchPeriodMs)) {
        watchedAtMs = nowMs;
        showSensors();
    }
}
