/* Gives the Linux guest the vehicle's motion, cruise control, what the rear steering needs and the lights the core commands (C++17, QNX): reads the safety
 * core's region, read-only, and writes a copy of the few values the screens need into the region the guest made for it (tests/shm_vehicle.h), every 5 ms. Read
 * back from the guest are the fact that its region is ready, what it proposes about cruise control, the rear-steering angle it asks for and its hazard button;
 * each is checked (cruise_proposals.hpp, rear_proposals.hpp, hazard_proposals.hpp) and written where the safety core reads it (safety_core/cruise_request.hpp,
 * rear_request.hpp, hazard_request.hpp).
 *   vehicle_view <guest-region-name>     e.g. QVMSHM-lxvehicle */
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <ctime>

#include "../../safety_core/cruise_request.hpp"
#include "../../safety_core/hazard_request.hpp"
#include "../../safety_core/rear_request.hpp"
#include "cruise_proposals.hpp"
#include "hazard_proposals.hpp"
#include "rear_proposals.hpp"
#include "guest_view.hpp"
#include "mapped_region.hpp"

namespace {

constexpr long kPeriodNs = 5000000L;   // 5 ms: a new front angle, and the rear angle the guest answers it with, wait at most this long here (was 33 ms)
constexpr uint64_t kLookMs = 500U;   // how often a region that is missing, or may have been made anew, is looked for

uint64_t monotonicMs() noexcept
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (static_cast<uint64_t>(now.tv_sec) * 1000U) + (static_cast<uint64_t>(now.tv_nsec) / 1000000U);
}

const sdv::core::Region* mapCore() noexcept
{
    const int fd = shm_open(sdv::core::kRegionName, O_RDONLY, 0);
    if (fd < 0) {
        return nullptr;
    }
    struct stat info{};
    void* mapped = MAP_FAILED;
    if ((fstat(fd, &info) == 0) && (info.st_size >= static_cast<off_t>(sizeof(sdv::core::Region)))) {
        mapped = mmap(nullptr, sizeof(sdv::core::Region), PROT_READ, MAP_SHARED, fd, 0);
    }
    close(fd);
    return (mapped == MAP_FAILED) ? nullptr : static_cast<const sdv::core::Region*>(mapped);
}

/* The object the safety core reads the proposals from: made here, or taken over from a program before. */
sdv::core::CruiseRequestWord* openRequest() noexcept
{
    const int fd = shm_open(sdv::core::kCruiseRequestName, O_RDWR | O_CREAT, 0644);
    if (fd < 0) {
        return nullptr;
    }
    void* mapped = MAP_FAILED;
    if (ftruncate(fd, static_cast<off_t>(sizeof(sdv::core::CruiseRequestWord))) == 0) {
        mapped = mmap(nullptr, sizeof(sdv::core::CruiseRequestWord), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    }
    close(fd);
    return (mapped == MAP_FAILED) ? nullptr : static_cast<sdv::core::CruiseRequestWord*>(mapped);   // a new object is zero: nothing proposed
}

/* The object the safety core reads the hazard button's requests from, as above. */
sdv::core::HazardRequestWord* openHazardRequest() noexcept
{
    const int fd = shm_open(sdv::core::kHazardRequestName, O_RDWR | O_CREAT, 0644);
    if (fd < 0) {
        return nullptr;
    }
    void* mapped = MAP_FAILED;
    if (ftruncate(fd, static_cast<off_t>(sizeof(sdv::core::HazardRequestWord))) == 0) {
        mapped = mmap(nullptr, sizeof(sdv::core::HazardRequestWord), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    }
    close(fd);
    return (mapped == MAP_FAILED) ? nullptr : static_cast<sdv::core::HazardRequestWord*>(mapped);   // a new object is zero: nothing asked
}

/* The object the safety core reads the rear-steering requests from, as above. */
sdv::core::RearRequestWord* openRearRequest() noexcept
{
    const int fd = shm_open(sdv::core::kRearRequestName, O_RDWR | O_CREAT, 0644);
    if (fd < 0) {
        return nullptr;
    }
    void* mapped = MAP_FAILED;
    if (ftruncate(fd, static_cast<off_t>(sizeof(sdv::core::RearRequestWord))) == 0) {
        mapped = mmap(nullptr, sizeof(sdv::core::RearRequestWord), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    }
    close(fd);
    return (mapped == MAP_FAILED) ? nullptr : static_cast<sdv::core::RearRequestWord*>(mapped);   // a new object is zero: nothing asked
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::fprintf(stderr, "usage: vehicle_view <guest-region-name>\n");
        return 2;
    }
    const sdv::core::Region* core = nullptr;
    sdv::host::MappedRegion guest;
    sdv::core::CruiseRequestWord* const request = openRequest();
    if (request == nullptr) {
        std::fprintf(stderr, "vehicle_view: no object for the proposals about cruise control\n");
    }
    sdv::host::CruiseProposalFilter proposals((request != nullptr) ? (request->word.load() >> 16U) : 0U);
    sdv::core::RearRequestWord* const rearRequest = openRearRequest();
    if (rearRequest == nullptr) {
        std::fprintf(stderr, "vehicle_view: no object for the rear-steering requests\n");
    }
    sdv::host::RearRequestFilter rearRequests((rearRequest != nullptr) ? sdv::core::rearNumber(rearRequest->word.load()) : 0U);
    sdv::core::HazardRequestWord* const hazardRequest = openHazardRequest();
    if (hazardRequest == nullptr) {
        std::fprintf(stderr, "vehicle_view: no object for the hazard button's requests\n");
    }
    sdv::host::HazardRequestFilter hazardRequests((hazardRequest != nullptr) ? (hazardRequest->word.load() >> 16U) : 0U);
    uint64_t nextLookMs = 0U;
    for (;;) {
        const uint64_t nowMs = monotonicMs();
        if (nowMs >= nextLookMs) {
            nextLookMs = nowMs + kLookMs;
            if (core == nullptr) {
                core = mapCore();
            }
            sdv::host::RegionIdentity now{};
            // a restarted guest makes a new object under the same name; the guest reads and writes it through a device mapping, so it is mapped uncached
            if (sdv::host::MappedRegion::peek(argv[1], sizeof(shm_vehicle), now) && (!guest.valid() || (now != guest.identity()))) {
                sdv::host::MappedRegion fresh;
                if (fresh.map(argv[1], sizeof(shm_vehicle), true, true)) {
                    guest = static_cast<sdv::host::MappedRegion&&>(fresh);
                    proposals.newGuest();
                    rearRequests.newGuest();
                    hazardRequests.newGuest();
                    std::printf("vehicle_view: writing into the guest's region %s\n", argv[1]);
                    std::fflush(stdout);
                }
            }
        }
        if (guest.valid()) {
            shm_vehicle* const view = guest.at<shm_vehicle>(0U);
            if (view->magic == SHM_VEHICLE_MAGIC) {
                sdv::host::updateGuestView(((core != nullptr) && sdv::core::looksValid(*core)) ? core : nullptr, nowMs, *view);
                std::uint32_t word = 0U;
                if ((request != nullptr) && proposals.take(view->cruise_request, nowMs, word)) {
                    request->word.store(word, std::memory_order_release);
                }
                std::uint64_t rearWord = 0U;
                if ((rearRequest != nullptr) && rearRequests.take(view->rear_request, nowMs, rearWord)) {
                    rearRequest->word.store(rearWord, std::memory_order_release);
                }
                std::uint32_t hazardWord = 0U;
                if ((hazardRequest != nullptr) && hazardRequests.take(view->hazard_request, nowMs, hazardWord)) {
                    hazardRequest->word.store(hazardWord, std::memory_order_release);
                }
            }
        }
        const timespec pause{0, kPeriodNs};
        nanosleep(&pause, nullptr);
    }
}
