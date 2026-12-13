/* See fault_tests.hpp. */
#include "fault_tests.hpp"

#include <Arduino.h>

#include "catalogue.hpp"

namespace sdv::vehicle {

namespace inject = sdv::injection;
namespace sim = sdv::sim;

namespace {

void announce(const inject::Test& test, const char* how)
{
    Serial.printf("inject: test %u %s: %s (%s), %u ms\n", test.id, how, test.name, test.detail, static_cast<unsigned>(test.durationMs));
}

}  // namespace

void FaultTests::request(const sdv::link::Frame& frame, uint32_t nowMs) noexcept
{
    if ((frame.type != sim::kTypeTestRequest) || (frame.length != sim::kTestRequestLength) || (frame.payload[1] == requestNumber_)) {
        return;
    }
    requestNumber_ = frame.payload[1];
    const auto what = static_cast<sim::TestRequest>(frame.payload[0]);
    if (what == sim::TestRequest::Stop) {
        run_.stop();
        station_.release();
        Serial.printf("%lu ms: run: stopped\n", static_cast<unsigned long>(nowMs));
    } else if (what == sim::TestRequest::Run) {
        run_.begin(nowMs, sim::RunKind::VehicleAlone);
        Serial.printf("%lu ms: run: the truck's own tests and the Pi's, round and round until Stop\n", static_cast<unsigned long>(nowMs));
    } else {
        Serial.printf("%lu ms: run: stress is not done on the truck; ignored\n", static_cast<unsigned long>(nowMs));
    }
}

void FaultTests::step(const sim::Situation& now, uint32_t nowMs) noexcept
{
    const sim::RunEvent event = run_.step(now, station_.running() != 0, nowMs);
    switch (event.step) {
        case sim::RunStep::Waiting:
            Serial.printf("%lu ms: run: next is test %u %s: starts from %s%sgear %c%s\n", static_cast<unsigned long>(nowMs), event.test->id, event.test->name,
                          (event.test->needsMotion || (event.test->minSpeedMmPerS != 0)) ? "moving, " : "", (event.test->minSpeedMmPerS != 0) ? "fast enough, " : "",
                          static_cast<char>(event.test->before.gear),
                          (event.test->before.steeringPct < 0) ? ", turning right" : ((event.test->before.steeringPct > 0) ? ", turning left" : ""));
            break;
        case sim::RunStep::Call:
            if (station_.call(event.test->id, nowMs)) {
                announce(*event.test, "called by the run");
            }
            break;
        case sim::RunStep::Skipped:
            Serial.printf("%lu ms: run: test %u skipped, its situation did not come\n", static_cast<unsigned long>(nowMs), event.test->id);
            break;
        case sim::RunStep::Done:
            Serial.printf("%lu ms: run: no test to run\n", static_cast<unsigned long>(nowMs));
            break;
        case sim::RunStep::Nothing:
            break;
    }
}

bool FaultTests::inputs(uint32_t nowMs, inject::Inputs& out) noexcept
{
    const uint16_t over = station_.finished(nowMs);
    if (over != 0) {
        Serial.printf("%lu ms: inject: test %u over, %u frames of the truck changed, delayed or held back\n", static_cast<unsigned long>(nowMs), over,
                      static_cast<unsigned>(station_.framesAffected()));
    }
    return station_.inputs(nowMs, out);
}

}  // namespace sdv::vehicle
