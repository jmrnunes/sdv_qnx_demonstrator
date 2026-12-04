/* The cluster's live data: the vehicle state the safety core publishes (qnx/safety_core/vehicle_state.hpp), turned into what the cluster scene draws
 * (C++17). A reader only: the region is mapped read-only and nothing is written. If the core stops updating the region, the data goes stale and the
 * cluster shows it (the link icon off and the message NO LINK) instead of drawing the last values as if they were current. The cluster may start before the core:
 * until the region exists it shows NO LINK and looks again every kAttachRetryMs.
 *
 * Scale: none. The vehicle sends full-size values, which is what the cluster shows (0 to 240 km/h). */
#ifndef SDV_HOST_LIVE_SOURCE_HPP
#define SDV_HOST_LIVE_SOURCE_HPP

#include <cstdint>
#include <string>

#include "../ui/cluster/cluster_scene.hpp"
#include "driver_warnings.hpp"
#include "../../guardian/guardian_state.hpp"
#include "../../safety_core/vehicle_state.hpp"

namespace sdv::host {

constexpr uint64_t kLampCheckMs = 3000U;   // the safety functions' telltales are lit this long after the cluster starts, as a check
constexpr uint64_t kAttachRetryMs = 500U;  // how often a missing region is looked for

/* The cluster state for the region contents at `nowMs` (the host's monotonic clock, the one `publishedAtMs` uses). `previous` carries what accumulates
 * (trip distance, frame count) and `dtS` is the time since the last call; `warnings` holds the rules for the safety functions' telltales and their history.
 * Pure: no I/O, so it is tested on the laptop. */
sdv::cluster::ClusterState toClusterState(const sdv::core::Region& region, uint64_t nowMs, double dtS, const sdv::cluster::ClusterState& previous,
                                          DriverWarnings& warnings, std::string& messageStorage, bool infotainmentOff = false);

class LiveSource {
public:
    ~LiveSource();
    /* Reads the region now, mapping it first if that has not succeeded yet. The message text of the returned state points into storage of this object. */
    sdv::cluster::ClusterState update(double dtS, double socTempC);

private:
    /* Maps the region read-only. False if it does not exist yet, is still being made, or is not one the core wrote. */
    bool attach();
    /* True if the partition guardian says it has switched the infotainment off. */
    bool infotainmentOff();

    const sdv::core::Region* region_ = nullptr;
    const sdv::guardian::State* guardian_ = nullptr;
    uint64_t nextAttachMs_ = 0U;
    bool waitingReported_ = false;
    sdv::cluster::ClusterState state_{};
    std::string message_{};
    DriverWarnings warnings_{};
    uint64_t startedMs_ = 0U;
};

}  // namespace sdv::host
#endif
