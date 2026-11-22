/* The cluster's live data: the vehicle state the safety core publishes (qnx/safety_core/vehicle_state.hpp), turned into what the cluster scene draws
 * (C++17). A reader only: the region is mapped read-only and nothing is written. If the core stops updating the region, the data goes stale and the
 * cluster shows it (the link icon off and the message NO LINK) instead of drawing the last values as if they were current.
 *
 * Scale: the vehicle is a 1:10 model and the cluster is a full-size one (0 to 240 km/h), so the speed is multiplied by kModelScale. */
#ifndef SDV_HOST_LIVE_SOURCE_HPP
#define SDV_HOST_LIVE_SOURCE_HPP

#include <cstdint>
#include <string>

#include "../ui/cluster/cluster_scene.hpp"
#include "../../safety_core/vehicle_state.hpp"

namespace sdv::host {

constexpr double kModelScale = 10.0;       // a 1:10 model drawn on a full-size cluster
constexpr double kStaleAfterMs = 1000.0;   // a state older than this (host clock) is not current

/* The cluster state for the region contents at `nowMs` (the host's monotonic clock, the one `publishedAtMs` uses). `previous` carries what accumulates
 * (trip distance, frame count) and `dtS` is the time since the last call. Pure: no I/O, so it is tested on the laptop. */
sdv::cluster::ClusterState toClusterState(const sdv::core::Region& region, uint64_t nowMs, double dtS, const sdv::cluster::ClusterState& previous,
                                          std::string& messageStorage);

class LiveSource {
public:
    ~LiveSource();
    /* Maps the region read-only. False (with the reason on standard error) if it does not exist yet or is not one the core wrote. */
    bool open();
    /* Reads the region now. The message text of the returned state points into storage of this object. */
    sdv::cluster::ClusterState update(double dtS, double socTempC);

private:
    const sdv::core::Region* region_ = nullptr;
    sdv::cluster::ClusterState state_{};
    std::string message_{};
};

}  // namespace sdv::host
#endif
