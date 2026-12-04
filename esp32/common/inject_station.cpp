#include "inject_station.hpp"

#include "sim_signals.hpp"

namespace sdv::sim {

namespace {

bool changesDemands(const sdv::injection::Test& test) noexcept
{
    const auto differs = [&test](const sdv::injection::Demands& d) {
        const sdv::injection::Demands& b = test.before;
        return (d.throttlePct != b.throttlePct) || (d.brakePct != b.brakePct) || (d.steeringPct != b.steeringPct) || (d.gear != b.gear) || (d.hazard != b.hazard) || (d.rally != b.rally);
    };
    return differs(test.first) || differs(test.second) || (test.pumps != 0U);
}

}  // namespace

bool hasVehiclePart(const sdv::injection::Test& test) noexcept
{
    return ((test.fault != sdv::injection::Fault::None) && (test.target != sdv::injection::Target::Remote)) || (test.sensor != sdv::injection::Sensor::AsModelled) ||
           (test.motion != sdv::injection::Motion::AsModelled);
}

bool hasRemotePart(const sdv::injection::Test& test) noexcept
{
    return ((test.fault != sdv::injection::Fault::None) && (test.target == sdv::injection::Target::Remote)) || changesDemands(test);
}

bool InjectStation::call(uint16_t testId, uint32_t nowMs) noexcept
{
    if ((running_ != 0) || !injector_.start(testId, nowMs)) {
        return false;
    }
    running_ = testId;
    return true;
}

bool InjectStation::heard(uint16_t testTag, uint32_t nowMs) noexcept
{
    if (testTag == lastHeard_) {
        return false;
    }
    lastHeard_ = testTag;
    const sdv::injection::Test* const test = sdv::injection::findTest(testTag);
    if (test == nullptr) {
        return false;
    }
    const bool mine = (unit_ == kUnitVehicle) ? hasVehiclePart(*test) : hasRemotePart(*test);
    return mine && call(testTag, nowMs);
}

uint16_t InjectStation::finished(uint32_t nowMs) noexcept
{
    if ((running_ == 0) || (injector_.activeTest(nowMs) != 0)) {
        return 0;
    }
    const uint16_t over = running_;
    release();
    return over;
}

void InjectStation::release() noexcept
{
    injector_.release();
    running_ = 0;
}

bool InjectStation::inputs(uint32_t nowMs, sdv::injection::Inputs& out) const noexcept
{
    return (running_ != 0) && injector_.inputs(nowMs, out);
}

sdv::injection::Demands InjectStation::demandsFor(const sdv::injection::Demands& driver, uint32_t nowMs) const noexcept
{
    sdv::injection::Inputs asked;
    const sdv::injection::Test* const test = sdv::injection::findTest(running_);
    if ((test == nullptr) || !inputs(nowMs, asked)) {
        return driver;
    }
    const sdv::injection::Demands& before = test->before;
    const sdv::injection::Demands& first = test->first;
    const sdv::injection::Demands& second = test->second;
    sdv::injection::Demands out = driver;
    if ((first.throttlePct != before.throttlePct) || (second.throttlePct != before.throttlePct) || (test->pumps != 0U)) {
        out.throttlePct = asked.demands.throttlePct;
    }
    if ((first.brakePct != before.brakePct) || (second.brakePct != before.brakePct)) {
        out.brakePct = asked.demands.brakePct;
    }
    if ((first.steeringPct != before.steeringPct) || (second.steeringPct != before.steeringPct)) {
        out.steeringPct = asked.demands.steeringPct;
    }
    if ((first.gear != before.gear) || (second.gear != before.gear)) {
        out.gear = asked.demands.gear;
    }
    if ((first.hazard != before.hazard) || (second.hazard != before.hazard)) {
        out.hazard = asked.demands.hazard;
    }
    if ((first.rally != before.rally) || (second.rally != before.rally)) {
        out.rally = asked.demands.rally;
    }
    return out;
}

}  // namespace sdv::sim
