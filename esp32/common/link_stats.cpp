#include "link_stats.hpp"

namespace sdv::esp32 {

void LinkStats::heard(uint8_t unit, uint32_t counter, uint32_t atUs)
{
    if (unit >= kUnits) {
        return;
    }
    Unit& u = units_[unit];
    if (u.heard != 0) {
        const uint32_t silence = atUs - u.lastAtUs;
        u.longestSilenceUs = (silence > u.longestSilenceUs) ? silence : u.longestSilenceUs;
        u.longSilences += (silence > kLongSilenceUs) ? 1U : 0U;
        if (counter > u.lastCounter) {
            u.missing += counter - u.lastCounter - 1U;
        } else {
            ++u.restarts;   // the same or an earlier counter: the sender started again (or a repeat, which the link does not make)
        }
    }
    u.lastCounter = counter;
    u.lastAtUs = atUs;
    ++u.heard;
}

void LinkStats::remoteFrame(uint32_t atUs)
{
    unpaired_ += pending_ ? 1U : 0U;
    pendingRemoteUs_ = atUs;
    pending_ = true;
}

void LinkStats::relayedCommand(uint32_t atUs)
{
    if (!pending_) {
        return;   // the remote frame it was made from was not heard here
    }
    pending_ = false;
    const uint32_t us = atUs - pendingRemoteUs_;
    const uint32_t bin = us / kBinUs;
    ++bins_[(bin < kLatencyBins) ? bin : (kLatencyBins - 1U)];
    ++latencyCount_;
    latencyMaxUs_ = (us > latencyMaxUs_) ? us : latencyMaxUs_;
}

LinkStats::Latency LinkStats::latency() const
{
    Latency l;
    l.count = latencyCount_;
    l.unpaired = unpaired_;
    l.maxUs = latencyMaxUs_;
    if (latencyCount_ == 0) {
        return l;
    }
    const uint32_t medianRank = (latencyCount_ + 1U) / 2U;
    const uint32_t p99Rank = latencyCount_ - (latencyCount_ / 100U);
    uint32_t seen = 0;
    bool medianSet = false;
    for (size_t k = 0; k < kLatencyBins; ++k) {
        seen += bins_[k];
        const uint32_t upper = static_cast<uint32_t>(k + 1U) * kBinUs;
        if (!medianSet && (seen >= medianRank)) {
            l.medianUs = upper;
            medianSet = true;
        }
        if (seen >= p99Rank) {
            l.p99Us = upper;
            break;
        }
    }
    return l;
}

void LinkStats::newWindow()
{
    for (Unit& u : units_) {
        u.longestSilenceUs = 0;
    }
    bins_.fill(0);
    latencyCount_ = 0;
    latencyMaxUs_ = 0;
    unpaired_ = 0;
}

}  // namespace sdv::esp32
