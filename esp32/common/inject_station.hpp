/* Fault injection on a board of the real vehicle set, the vehicle or the remote (docs/architecture/fault_injection.md; C++17, no operating system, no heap;
 * development builds only). A test of the catalogue is called on either board. That board's frames then carry the test's number (its test tag); the other board,
 * hearing the number, starts the same test, so that each carries out the part that falls on its own frames and values (the injector only ever touches the frames
 * of the unit the test names). A fault inside the Pi is carried out there, by the same number. The verdict is not judged on the boards. */
#pragma once

#include <cstdint>

#include "frame.hpp"
#include "injector.hpp"

namespace sdv::sim {

/* Whether a test has something to do on the vehicle (damage to its frames, or wrong sensor or motion values), or on the remote (damage to its frames, or a
 * control its entry changes or pumps). A fault inside the Pi is on neither. */
bool hasVehiclePart(const sdv::injection::Test& test) noexcept;
bool hasRemotePart(const sdv::injection::Test& test) noexcept;

class InjectStation {
public:
    /* `unit` is the board's: kUnitVehicle or kUnitRemote (sim_signals.hpp). */
    explicit InjectStation(uint8_t unit) noexcept : unit_(unit) {}

    /* A test called on this board. False if there is no such test or one is running. */
    bool call(uint16_t testId, uint32_t nowMs) noexcept;

    /* The test tag of a frame heard from the other board. True if a test has just been started because of it: when the other's tag changes to the number of a
     * test that has a part here, while none runs here. A tag that stays, also over a silence, starts nothing again. A test with nothing to do here leaves this
     * board free for one of its own, so that two can run at once. */
    bool heard(uint16_t testTag, uint32_t nowMs) noexcept;

    /* Once per test, its number when it is over; 0 otherwise. */
    uint16_t finished(uint32_t nowMs) noexcept;

    /* Ends the test now. */
    void release() noexcept;

    uint16_t running() const noexcept { return running_; }

    /* What the catalogue says is to be reported and asked while the test runs; false when none runs. */
    bool inputs(uint32_t nowMs, sdv::injection::Inputs& out) const noexcept;

    /* Every frame this board sends goes through here (injection/injector.hpp, apply). */
    bool apply(const sdv::link::Frame& frame, uint32_t nowMs, sdv::injection::Packet& out) noexcept { return injector_.apply(frame, nowMs, out); }

    uint32_t framesAffected() const noexcept { return injector_.framesAffected(); }

    /* What the remote is to send while the driver asks for `driver`: the driver's own demands, except for the controls that are part of the running test, those
     * its catalogue entry changes during its run or pumps. What an entry only sets as its starting situation is left to the driver. */
    sdv::injection::Demands demandsFor(const sdv::injection::Demands& driver, uint32_t nowMs) const noexcept;

private:
    sdv::injection::Injector injector_;
    uint8_t unit_;
    uint16_t running_ = 0;
    uint16_t lastHeard_ = 0;
};

}  // namespace sdv::sim
