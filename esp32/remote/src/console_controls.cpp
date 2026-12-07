#include "console_controls.hpp"

#include <Arduino.h>

#include <array>
#include <cstdlib>
#include <cstring>

#include "sim_signals.hpp"

namespace sdv::remote {

namespace {

bool number(const char* word, long low, long high, long& out)
{
    if (word == nullptr) {
        return false;
    }
    char* end = nullptr;
    out = strtol(word, &end, 10);
    return (end != word) && (*end == '\0') && (out >= low) && (out <= high);
}

void show(const Demands& d)
{
    Serial.printf("clock %lu ms  throttle %u  brake %u  steer %+d  trim %+d  gear %c  hazard %s  horn %s  rally %s\n", static_cast<unsigned long>(millis()), d.throttlePct, d.brakePct, d.steeringPct, d.trimPct, d.gear, d.hazard ? "on" : "off", d.horn ? "on" : "off",
                  d.rally ? "on" : "off");
}

/* One push of the joystick; 0 if the word names none. */
uint8_t push(const char* word)
{
    if (word == nullptr) {
        return 0;
    }
    if (strcmp(word, "up") == 0) {
        return sdv::sim::kButtonJoyUp;
    }
    if (strcmp(word, "down") == 0) {
        return sdv::sim::kButtonJoyDown;
    }
    if (strcmp(word, "fwd") == 0) {
        return sdv::sim::kButtonJoyForward;
    }
    return (strcmp(word, "back") == 0) ? sdv::sim::kButtonJoyBack : 0;
}

bool handle(char* line, Demands& demands, Requests& requests)
{
    const char* word = strtok(line, " ");
    const char* value = strtok(nullptr, " ");
    long n = 0;
    if (word == nullptr) {
        return false;
    }
    if (strcmp(word, "t") == 0 && number(value, 0, 100, n)) {
        demands.throttlePct = static_cast<uint8_t>(n);
    } else if (strcmp(word, "b") == 0 && number(value, 0, 100, n)) {
        demands.brakePct = static_cast<uint8_t>(n);
    } else if (strcmp(word, "s") == 0 && number(value, -100, 100, n)) {
        demands.steeringPct = static_cast<int8_t>(n);
    } else if (strcmp(word, "trim") == 0 && number(value, -100, 100, n)) {
        demands.trimPct = static_cast<int8_t>(n);
    } else if (strcmp(word, "g") == 0 && value != nullptr && strlen(value) == 1 && strchr("prnd", value[0]) != nullptr) {
        demands.gear = static_cast<char>(value[0] - 'a' + 'A');
    } else if (strcmp(word, "hazard") == 0 && value != nullptr) {
        demands.hazard = strcmp(value, "on") == 0;
    } else if (strcmp(word, "horn") == 0 && value != nullptr) {
        demands.horn = strcmp(value, "on") == 0;
    } else if (strcmp(word, "rally") == 0 && value != nullptr) {
        demands.rally = strcmp(value, "on") == 0;
    } else if (strcmp(word, "joy") == 0 && push(value) != 0) {
        demands.joystick = push(value);
        demands.joystickAtMs = millis();
    } else if (strcmp(word, "inject") == 0 && number(value, 1, 65535, n)) {
        requests.inject = static_cast<uint16_t>(n);
    } else if (strcmp(word, "release") == 0) {
        requests.release = true;
    } else if (strcmp(word, "stop") == 0) {
        demands.throttlePct = 0;
        demands.brakePct = 100;
    } else if (strcmp(word, "?") == 0) {
        requests.status = true;
    } else {
        return false;
    }
    return true;
}

}  // namespace

void readControls(Demands& demands, Requests& requests)
{
    static std::array<char, 32> line{};
    static size_t used = 0;
    while (Serial.available() > 0) {
        const char c = static_cast<char>(Serial.read());
        if ((c == '\r') || (c == '\n')) {
            line[used] = '\0';
            if (used > 0) {
                if (handle(line.data(), demands, requests)) {
                    show(demands);
                } else {
                    Serial.println("t <0..100> | b <0..100> | s <-100..100> | trim <-100..100> | g p|r|n|d | hazard on|off | horn on|off | rally on|off | joy up|down|fwd|back | stop | inject <test> | release | ?");
                }
            }
            used = 0;
        } else if (used < (line.size() - 1)) {
            line[used++] = c;
        }
    }
}

}  // namespace sdv::remote
