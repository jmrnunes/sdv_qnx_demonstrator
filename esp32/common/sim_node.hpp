/* The simulated vehicle and remote as one sender (C++17, no operating system, no heap): when each frame of sim_signals.hpp is due, the counters, and what the
 * simulated vehicle does with the safety core's commands. Two firmwares use it and differ only in how the frames travel: the fault injector board sends them
 * over the radio (esp32/fault_injector), the gateway's simulation build writes them straight to the USB port (esp32/gateway). The laptop test uses it too.
 * Every frame goes through the fault injector (injection/injector.hpp), which leaves it alone unless a test is running. While a test is in hand the
 * injector also says what the remote asks for and what the vehicle reports, in place of the made-up signals.
 *
 * One board stands in for two units, the vehicle (unit 1) and the remote (unit 2), each with its own counter. */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "frame.hpp"
#include "injector.hpp"
#include "judge.hpp"
#include "sim_signals.hpp"

namespace sdv::sim {

class SimNode {
public:
    static constexpr uint32_t kPeriodMs = 30;         // the vehicle state, its motion and the remote demands; the vehicle's drive state goes every second period
    static constexpr size_t kMaxDueCount = 4;

    /* The raw frames to send now, in the order to send them: the first `packetCount` of `packets`. */
    struct Due {
        std::array<sdv::injection::Packet, kMaxDueCount> packets{};
        size_t packetCount = 0;
    };

    /* Call often, with the sender's milliseconds since it started; returns packets once every kPeriodMs and nothing in between. */
    Due poll(uint32_t nowMs);

    /* A packet that arrived, as it came: if it is a valid frame carrying a drive command, the simulated vehicle obeys it and this returns true. Anything else
     * is left alone. */
    bool accept(const uint8_t* uncheckedRaw, size_t uncheckedSize, uint32_t nowMs);

    /* The command taken last. */
    const DriveCommand& lastCommand() const { return lastCommand_; }
    const SimVehicle& vehicle() const { return vehicle_; }
    /* The command taken last, with the model's speed: what a test is judged by. */
    sdv::injection::Observation observation() const;
    /* For starting tests (injection/runner.hpp). */
    sdv::injection::Injector& injector() { return injector_; }

private:
    /* Passes a frame through the injector and adds what is to be sent to `due`. */
    void add(const sdv::link::Frame& frame, uint32_t nowMs, Due& due);

    sdv::injection::Injector injector_;
    DriveCommand lastCommand_{};
    uint16_t lastTag_ = 0;   // the test tag of that command
    SimVehicle vehicle_;   // closed loop: it obeys the drive commands that come back from the safety core
    Motion healthy_{};     // the last motion reading outside a fault, for a sensor that freezes
    uint32_t vehicleCounter_ = 0;   // one counter per unit, shared by every type the unit sends
    uint32_t remoteCounter_ = 0;
    uint32_t lastPeriodMs_ = 0;
    uint32_t periodCount_ = 0;
};

}  // namespace sdv::sim
