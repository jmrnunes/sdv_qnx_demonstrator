/* The gateway's failsafe (esp32/common/failsafe_relay.hpp): the remote's demands become the drive command the core would send with nothing to correct. */
#include "failsafe_relay.hpp"

#include <cstdio>

namespace {

namespace sim = sdv::sim;

int failures = 0;

void check(bool good, const char* what)
{
    std::printf("%s  %s\n", good ? "PASS" : "FAIL", what);
    failures += good ? 0 : 1;
}

sdv::link::Frame remote(uint8_t throttle, uint8_t brake, int8_t steering, uint8_t gear, uint8_t buttons, int8_t trim)
{
    sdv::link::Frame f;
    f.unit = sim::kUnitRemote;
    f.type = sim::kTypeRemoteDemands;
    f.length = sim::kRemoteDemandsLength;
    f.payload[0] = throttle;
    f.payload[1] = brake;
    f.payload[2] = static_cast<uint8_t>(steering);
    f.payload[3] = gear;
    f.payload[4] = buttons;
    f.payload[5] = static_cast<uint8_t>(trim);
    return f;
}

}  // namespace

int main()
{
    sdv::esp32::FailsafeRelay relay;
    sim::DriveCommand c;

    check(relay.relay(remote(60, 0, 25, 'D', 0, 0), c) && (c.throttlePct == 60) && (c.brakePct == 0) && (c.steeringPct == 25) && (c.gear == 'D') && (c.flags == 0) &&
              (c.errorCode == sim::kErrorCoreOut) && (c.assistState == 0),
          "throttle, steering and gear pass as asked; the error code says the core is out");
    check(relay.relay(remote(60, 30, 0, 'D', 0, 0), c) && (c.throttlePct == 0) && (c.brakePct == 30), "no throttle while braking, as the core");
    check(relay.relay(remote(0, 0, 0, 'R', 0, 100), c) && (c.steeringPct == 10), "a full trim moves the steering by the core's 10 %");
    check(relay.relay(remote(0, 0, 95, 'R', 0, 100), c) && (c.steeringPct == 100), "steering plus trim stays within 100 %");
    check(relay.relay(remote(0, 0, 0, 'N', sim::kButtonHazard, 0), c) && (c.flags == sim::kFlagHazard), "the hazard button sets the hazard flag");

    relay.relay(remote(0, 0, 100, 'D', 0, 50), c);
    const int16_t rearRight = c.rearAngleDeciDeg;
    relay.relay(remote(0, 0, -100, 'D', 0, 0), c);
    check((rearRight > 210) && (rearRight < 222) && (c.rearAngleDeciDeg < -210) && (c.rearAngleDeciDeg > -222),
          "full steering asks the rear for the front's full angle (21.7 deg), mirrored: right steering turns the rear left (positive), the trim not included");
    relay.relay(remote(0, 0, 0, 'D', 0, 0), c);
    check(c.rearAngleDeciDeg == 0, "straight ahead: the rear is straight");

    sdv::link::Frame wrong = remote(50, 0, 0, 'D', 0, 0);
    wrong.unit = sim::kUnitVehicle;
    c.throttlePct = 7;
    check(!relay.relay(wrong, c) && (c.throttlePct == 7), "a frame that is not the remote's demands is refused and changes nothing");
    wrong = remote(50, 0, 0, 'D', 0, 0);
    wrong.length = 5;
    check(!relay.relay(wrong, c), "a demands frame of the wrong length is refused");

    sdv::esp32::FailsafeRelay body;
    body.relay(remote(0, 0, 0, 'P', sim::kButtonJoyUp, 0), c);
    check(c.body == 0, "a joystick held when the remote is first heard counts as no push");
    body.relay(remote(0, 0, 0, 'P', 0, 0), c);
    body.relay(remote(0, 0, 0, 'P', sim::kButtonJoyUp, 0), c);
    check(c.body == sim::kBodyLeftIndicator, "a push up switches the left indicator on");
    body.relay(remote(0, 0, 0, 'P', sim::kButtonJoyUp, 0), c);
    check(c.body == sim::kBodyLeftIndicator, "holding it does not switch it again");
    body.relay(remote(0, 0, 0, 'P', sim::kButtonJoyDown, 0), c);
    check(c.body == sim::kBodyRightIndicator, "a push down: right on, left off");
    body.relay(remote(0, 0, 0, 'P', 0, 0), c);
    body.relay(remote(0, 0, 0, 'P', sim::kButtonJoyDown, 0), c);
    check(c.body == 0, "a second push down switches it off");
    body.relay(remote(0, 0, 0, 'P', sim::kButtonJoyBack, 0), c);
    check(c.body == sim::kBodyHighBeam, "low beam off: the high beam lights while the stick is held back (flash)");
    body.relay(remote(0, 0, 0, 'P', 0, 0), c);
    check(c.body == 0, "and goes out when it is let go");
    body.relay(remote(0, 0, 0, 'P', sim::kButtonJoyForward, 0), c);
    body.relay(remote(0, 0, 0, 'P', 0, 0), c);
    body.relay(remote(0, 0, 0, 'P', sim::kButtonJoyBack, 0), c);
    body.relay(remote(0, 0, 0, 'P', 0, 0), c);
    check(c.body == (sim::kBodyLowBeam | sim::kBodyHighBeam), "low beam on: a pull back latches the high beam");
    body.relay(remote(0, 0, 0, 'P', sim::kButtonJoyForward, 0), c);
    check(c.body == 0, "switching the low beam off puts the latched high beam out");
    body.relay(remote(0, 0, 0, 'P', sim::kButtonHorn, 0), c);
    check(c.body == sim::kBodyHorn, "the horn sounds while pressed");
    body.relay(remote(0, 0, 0, 'P', 0, 0), c);
    check(c.body == 0, "and stops when let go");
    body.forgetButtons();
    body.relay(remote(0, 0, 0, 'P', sim::kButtonJoyUp, 0), c);
    check(c.body == 0, "after a silence a held joystick is again no push");

    const sdv::link::Frame sent = sim::driveCommandFrame(c);
    sim::DriveCommand back;
    check((sent.length == 10) && sim::readDriveCommand(sent, back) && (back.errorCode == sim::kErrorCoreOut), "the command goes out as type 4 of 10 bytes with the error code");

    std::printf("%s\n", (failures == 0) ? "all checks passed" : "CHECKS FAILED");
    return (failures == 0) ? 0 : 1;
}
