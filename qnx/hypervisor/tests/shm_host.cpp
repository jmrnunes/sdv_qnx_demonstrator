/* Host side of the shared-memory frame test (docs/studies/S04, step 3; C++17, S12). Runs on the QNX host.
 *   shm_host <name> <seconds>          (name without a slash)
 * Opens the region the hypervisor shows to the host under <name>, waits for the guest's frame header, then reads frames (copying each into a
 * local buffer, as a display process would) and reports frames seen, torn frames, and the copy time. Written for this project. */
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <iomanip>
#include <string_view>
#include <thread>
#include <vector>
#include <atomic>

#include "../host/mapped_region.hpp"
#include "../ui/common/parse.hpp"
#include "shm_frame.h"

namespace {

double now()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace

int main(int argc, char** argv)
{
    double seconds = 0.0;
    if ((argc != 3) || !sdv::ui::parseDouble(argv[2], seconds)) {
        std::cerr << "usage: " << argv[0] << " name seconds\n";
        return 2;
    }
    sdv::host::MappedRegion region;
    bool mapped = false;
    for (int i = 0; (i < 600) && !mapped; ++i) {
        mapped = region.map(argv[1], 0U, true, false);
        if (!mapped) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
    if (!mapped) {
        std::cerr << "no region " << argv[1] << '\n';
        return 1;
    }
    std::cout << "region /" << argv[1] << ": " << region.bytes() << " bytes" << std::endl;

    /* The control page prefixes the region in the guest's view; find out where the header is in the host's view. */
    shm_frame_hdr* header = nullptr;
    for (int i = 0; (i < 600) && (header == nullptr); ++i) {
        for (std::size_t offset = 0U; offset <= sdv::host::kControlPageBytes; offset += sdv::host::kControlPageBytes) {
            shm_frame_hdr* const candidate = region.atStart<shm_frame_hdr>(offset);
            if (candidate->magic == SHM_FRAME_MAGIC) {
                header = candidate;
                std::cout << "header found at offset 0x" << std::hex << offset << std::dec << std::endl;
                break;
            }
        }
        if (header == nullptr) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
    if (header == nullptr) {
        std::cout << "no frame header seen" << std::endl;
        return 1;
    }
    const std::size_t pixels = static_cast<std::size_t>(header->width) * static_cast<std::size_t>(header->height);
    const std::uint32_t* const slots[2] = {reinterpret_cast<const std::uint32_t*>(header + 1), reinterpret_cast<const std::uint32_t*>(header + 1) + pixels};   // deviation from rule 8.2.5: the pixels follow the header
    std::vector<std::uint32_t> copy(pixels);
    std::cout << "frame " << header->width << 'x' << header->height << ", two slots" << std::endl;

    std::uint64_t last = 0U;
    std::uint64_t seen = 0U;
    std::uint64_t torn = 0U;
    std::uint64_t skipped = 0U;
    const double t0 = now();
    double copySum = 0.0;
    double copyMax = 0.0;
    while ((now() - t0) < seconds) {
        const std::uint64_t n = header->latest;
        if ((n == 0U) || (n == last)) {
            continue;   // no new frame
        }
        std::atomic_thread_fence(std::memory_order_seq_cst);
        const double c0 = now();
        std::memcpy(copy.data(), slots[n & 1U], pixels * 4U);
        const double c = now() - c0;
        copySum += c;
        copyMax = (c > copyMax) ? c : copyMax;
        std::atomic_thread_fence(std::memory_order_seq_cst);
        const std::uint64_t n2 = header->latest;
        const std::uint32_t expect = static_cast<std::uint32_t>(n) * 0x01010101U;
        /* whole and unchanged: the writer has not come back to this slot (latest <= n+1) and the pixels are frame n */
        if ((n2 > (n + 1U)) || (copy[0] != expect) || (copy[pixels / 2U] != expect) || (copy[pixels - 1U] != expect)) {
            ++torn;
        }
        if ((last != 0U) && (n > (last + 1U))) {
            skipped += n - last - 1U;
        }
        last = n;
        ++seen;
    }
    const double dt = now() - t0;
    std::cout << "host: " << seen << " frames read in " << std::fixed << std::setprecision(1) << dt << " s = " << (static_cast<double>(seen) / dt) << " fps, torn " << torn
              << ", frames the guest wrote that were never read " << skipped << ", mean copy " << std::setprecision(2) << ((seen != 0U) ? (1000.0 * copySum / static_cast<double>(seen)) : 0.0)
              << " ms, longest " << (1000.0 * copyMax) << " ms" << std::endl;
    return 0;
}
