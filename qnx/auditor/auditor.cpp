#include "auditor.hpp"

#include <cstdarg>
#include <cstdio>

namespace sdv::auditor {

namespace {

using sdv::core::Region;

std::string format(const char* pattern, ...)
{
    char text[256];
    va_list args;
    va_start(args, pattern);
    std::vsnprintf(text, sizeof(text), pattern, args);
    va_end(args);
    return std::string(text);
}

void add(std::vector<Event>& events, uint64_t nowMs, const char* kind, std::string detail)
{
    Event event;
    event.hostMs = nowMs;
    event.kind = kind;
    event.detail = std::move(detail);
    events.push_back(std::move(event));
}

uint64_t load(const std::atomic<uint64_t>& value) { return value.load(std::memory_order_relaxed); }

const char* modeName(uint32_t mode)
{
    switch (mode) {
        case 0U: return "normal";
        case 1U: return "remote stale";
        case 2U: return "vehicle stale";
        default: return "unknown";
    }
}

unsigned long long ull(uint64_t value) { return static_cast<unsigned long long>(value); }

}  // namespace

bool isFlaw(const std::string& kind)
{
    return (kind == "core_stalled") || (kind == "core_restarted") || (kind == "command_write_failed") || (kind == "counter_backwards") || (kind == "safe_state_missing") ||
           (kind == "safe_state_stuck");
}

template <typename T>
uint64_t Auditor::ageMs(const sdv::core::Slot<T>& slot, uint64_t nowMs, Source& source, const char* name, uint64_t limitMs, std::vector<Event>& events,
                        uint32_t counterOf(const T&))
{
    T value;
    uint64_t publishedAtMs = 0U;
    if (!sdv::core::readConsistent(slot, value, publishedAtMs)) {
        return UINT64_MAX;   // never published, or a write was in progress too long: not current
    }
    const uint64_t age = (nowMs >= publishedAtMs) ? (nowMs - publishedAtMs) : 0U;
    const uint32_t counter = counterOf(value);
    if (source.seen && (counter < source.lastCounter) && (load(last_.senderRestarts) == lastRestarts_)) {
        add(events, nowMs, "counter_backwards", format("source=%s counter %u after %u, no sender restart counted", name, counter, source.lastCounter));
    }
    source.lastCounter = counter;
    if (!source.seen) {
        source.seen = true;
        source.stale = false;
    }
    const bool nowStale = age > limitMs;
    if (nowStale && !source.stale) {
        add(events, nowMs, "source_stale", format("source=%s age %llu ms (limit %llu ms)", name, ull(age), ull(limitMs)));
    } else if (!nowStale && source.stale) {
        add(events, nowMs, "source_fresh", format("source=%s age %llu ms", name, ull(age)));
    }
    source.stale = nowStale;
    return age;
}

void Auditor::checkCounters(const Region& region, uint64_t nowMs, std::vector<Event>& events)
{
    const auto& c = region.counters;
    Snapshot now;
    now.accepted = load(c.accepted);
    now.framesMissing = load(c.framesMissing);
    now.senderRestarts = load(c.senderRestarts);
    now.commandsSent = load(c.commandsSent);
    now.commandFailures = load(c.commandWriteFailures);
    for (size_t i = 0U; i < sdv::core::kRejectCount; ++i) {
        now.rejected[i] = load(c.rejected[i]);
    }
    if ((now.accepted < last_.accepted) || (now.commandsSent < last_.commandsSent)) {
        // the core started again and made a fresh region: its counters start from zero, so what they show now happened since that start
        add(events, nowMs, "core_restarted", format("counters went down (accepted %llu -> %llu, commands %llu -> %llu)", ull(last_.accepted), ull(now.accepted), ull(last_.commandsSent),
                                                   ull(now.commandsSent)));
        last_ = Snapshot{};
        lastMode_ = 0U;
        commandTotalAtLastAdvance_ = 0U;
        // nor are the old region's source counters a baseline: the sender may have started again together with the core (a replugged gateway does), and the new core
        // then has no sender restart to count
        for (Source* source : {&vehicle_, &drive_, &remote_, &gateway_}) {
            source->lastCounter = 0U;
        }
    }
    for (size_t i = 0U; i < sdv::core::kRejectCount; ++i) {
        if (now.rejected[i] > last_.rejected[i]) {
            add(events, nowMs, "refused", format("reason=[%s] +%llu (total %llu)", sdv::core::rejectName(static_cast<sdv::core::Reject>(i)), ull(now.rejected[i] - last_.rejected[i]),
                                               ull(now.rejected[i])));
        }
    }
    if (now.framesMissing > last_.framesMissing) {
        add(events, nowMs, "frames_missing", format("+%llu (total %llu)", ull(now.framesMissing - last_.framesMissing), ull(now.framesMissing)));
    }
    if (now.senderRestarts > last_.senderRestarts) {
        add(events, nowMs, "sender_restart", format("+%llu (total %llu)", ull(now.senderRestarts - last_.senderRestarts), ull(now.senderRestarts)));
    }
    if (now.commandFailures > last_.commandFailures) {
        add(events, nowMs, "command_write_failed", format("+%llu (total %llu)", ull(now.commandFailures - last_.commandFailures), ull(now.commandFailures)));
    }
    lastRestarts_ = last_.senderRestarts;   // the value before this call: what counter_backwards compares against
    last_ = now;
}

void Auditor::checkSources(const Region& region, uint64_t nowMs, std::vector<Event>& events)
{
    auto counterOfVehicle = [](const sdv::core::VehicleState& v) { return v.counter; };
    auto counterOfDrive = [](const sdv::core::DriveState& v) { return v.counter; };
    auto counterOfRemote = [](const sdv::core::RemoteDemands& v) { return v.counter; };
    auto counterOfGateway = [](const sdv::core::GatewayStatus& v) { return v.counter; };
    vehicleAgeMs_ = ageMs<sdv::core::VehicleState>(region.vehicle, nowMs, vehicle_, "vehicle", kSourceStaleMs, events, counterOfVehicle);
    driveAgeMs_ = ageMs<sdv::core::DriveState>(region.drive, nowMs, drive_, "drive", kSourceStaleMs, events, counterOfDrive);
    remoteAgeMs_ = ageMs<sdv::core::RemoteDemands>(region.remote, nowMs, remote_, "remote", kSourceStaleMs, events, counterOfRemote);
    ageMs<sdv::core::GatewayStatus>(region.gateway, nowMs, gateway_, "gateway", kGatewayStaleMs, events, counterOfGateway);
    inputsAbsent_ = !(vehicle_.seen && drive_.seen && remote_.seen);
}

void Auditor::checkCore(const Region& region, uint64_t nowMs, std::vector<Event>& events)
{
    const uint32_t mode = region.counters.commandMode.load(std::memory_order_relaxed);
    if (mode != lastMode_) {
        add(events, nowMs, "command_mode", format("%s -> %s", modeName(lastMode_), modeName(mode)));
        lastMode_ = mode;
    }

    // the core's liveness: it writes a command every 30 ms (only when it has a device to write to; a core fed a test stream sends none and is not judged)
    const uint64_t sentOrFailed = last_.commandsSent + last_.commandFailures;
    if (!sawCommands_ && (sentOrFailed > 0U)) {
        sawCommands_ = true;
        commandTotalAtLastAdvance_ = sentOrFailed;
        lastAdvanceMs_ = nowMs;
    }
    if (sawCommands_) {
        if (sentOrFailed != commandTotalAtLastAdvance_) {
            commandTotalAtLastAdvance_ = sentOrFailed;
            lastAdvanceMs_ = nowMs;
            if (stalled_) {
                stalled_ = false;
                add(events, nowMs, "core_resumed", "commands are being written again");
            }
        } else if (!stalled_ && ((nowMs - lastAdvanceMs_) > kCoreStallMs)) {
            stalled_ = true;
            add(events, nowMs, "core_stalled", format("no command written for %llu ms (the core writes one every 30 ms)", ull(nowMs - lastAdvanceMs_)));
        }
    }

    // the auditor's own reading of the inputs against the core's decision
    const bool anyOld = inputsAbsent_ || (vehicleAgeMs_ > kJudgeMs) || (driveAgeMs_ > kJudgeMs) || (remoteAgeMs_ > kJudgeMs);
    const bool allFresh = !inputsAbsent_ && (vehicleAgeMs_ <= kSourceStaleMs) && (driveAgeMs_ <= kSourceStaleMs) && (remoteAgeMs_ <= kSourceStaleMs);
    if (sawCommands_ && anyOld && (mode == 0U)) {
        if (!badFlag_) {
            badFlag_ = true;
            badSinceMs_ = nowMs;
        }
        if (!missingReported_ && ((nowMs - badSinceMs_) > kReactMs)) {
            missingReported_ = true;
            add(events, nowMs, "safe_state_missing",
                format("an input is older than %llu ms (vehicle %llu, drive %llu, remote %llu ms) and the core's command mode is still normal", ull(kJudgeMs),
                       ull(vehicleAgeMs_ == UINT64_MAX ? 0U : vehicleAgeMs_), ull(driveAgeMs_ == UINT64_MAX ? 0U : driveAgeMs_), ull(remoteAgeMs_ == UINT64_MAX ? 0U : remoteAgeMs_)));
        }
    } else {
        badFlag_ = false;
        missingReported_ = false;
    }
    if (sawCommands_ && allFresh && (mode != 0U)) {
        if (goodModeSinceMs_ == 0U) {
            goodModeSinceMs_ = nowMs;
        }
        if (!stuckReported_ && ((nowMs - goodModeSinceMs_) > kStuckMs)) {
            stuckReported_ = true;
            add(events, nowMs, "safe_state_stuck", format("every input is current and the core's command mode has been '%s' for %llu ms", modeName(mode), ull(nowMs - goodModeSinceMs_)));
        }
    } else {
        goodModeSinceMs_ = 0U;
        stuckReported_ = false;
    }
}

void Auditor::checkTag(const Region& region, uint64_t nowMs, std::vector<Event>& events)
{
    sdv::core::LastFrame frame;
    uint64_t publishedAtMs = 0U;
    if (!sdv::core::readConsistent(region.lastFrame, frame, publishedAtMs)) {
        return;
    }
    if (frame.unit >= lastTags_.size()) {
        return;
    }
    // per unit: the slot holds whatever unit's frame came last, and a unit without a test says nothing about another unit's test
    uint16_t& lastTag = lastTags_[frame.unit];
    if (frame.testTag != lastTag) {
        add(events, nowMs, "test_tag", format("%u -> %u at unit %u type %u counter %u sender time %u ms (joins to the injection record)", lastTag, frame.testTag, frame.unit,
                                              frame.type, frame.counter, frame.timestampMs));
        lastTag = frame.testTag;
    }
}

uint16_t Auditor::activeTag() const noexcept
{
    for (const uint16_t tag : lastTags_) {
        if (tag != 0U) {
            return tag;
        }
    }
    return 0U;
}

void Auditor::observe(const Region& region, uint64_t nowMs, std::vector<Event>& events)
{
    if (!attached_) {
        attached_ = true;
        const auto& c = region.counters;
        last_.accepted = load(c.accepted);
        last_.framesMissing = load(c.framesMissing);
        last_.senderRestarts = load(c.senderRestarts);
        last_.commandsSent = load(c.commandsSent);
        last_.commandFailures = load(c.commandWriteFailures);
        for (size_t i = 0U; i < sdv::core::kRejectCount; ++i) {
            last_.rejected[i] = load(c.rejected[i]);
        }
        lastMode_ = c.commandMode.load(std::memory_order_relaxed);
        lastRestarts_ = last_.senderRestarts;
        add(events, nowMs, "attached", format("region version %u; accepted %llu, missing %llu, restarts %llu, commands %llu, mode %s", region.version, ull(last_.accepted),
                                              ull(last_.framesMissing), ull(last_.senderRestarts), ull(last_.commandsSent), modeName(lastMode_)));
        checkSources(region, nowMs, events);
        return;
    }
    checkTag(region, nowMs, events);   // first, so that in the record a test begins before what is seen of its effect in the same look
    checkCounters(region, nowMs, events);
    checkSources(region, nowMs, events);
    checkCore(region, nowMs, events);
}

std::string Auditor::summary(uint64_t nowMs) const
{
    return format("accepted %llu, missing %llu, restarts %llu, commands %llu (failed %llu), mode %s, ages ms: vehicle %lld, drive %lld, remote %lld, test tag %u", ull(last_.accepted),
                  ull(last_.framesMissing), ull(last_.senderRestarts), ull(last_.commandsSent), ull(last_.commandFailures), modeName(lastMode_),
                  vehicleAgeMs_ == UINT64_MAX ? -1LL : static_cast<long long>(vehicleAgeMs_), driveAgeMs_ == UINT64_MAX ? -1LL : static_cast<long long>(driveAgeMs_),
                  remoteAgeMs_ == UINT64_MAX ? -1LL : static_cast<long long>(remoteAgeMs_), activeTag()) +
           format(" (at %llu ms)", ull(nowMs));
}

std::string Auditor::trace() const
{
    return format("acc %llu miss %llu rst %llu cmd %llu fail %llu mode %s age v %lld d %lld r %lld tag %u", ull(last_.accepted), ull(last_.framesMissing), ull(last_.senderRestarts),
                  ull(last_.commandsSent), ull(last_.commandFailures), modeName(lastMode_), vehicleAgeMs_ == UINT64_MAX ? -1LL : static_cast<long long>(vehicleAgeMs_),
                  driveAgeMs_ == UINT64_MAX ? -1LL : static_cast<long long>(driveAgeMs_), remoteAgeMs_ == UINT64_MAX ? -1LL : static_cast<long long>(remoteAgeMs_), activeTag());
}

}  // namespace sdv::auditor
