/* Prints the number of the newest frame in a shared frame region (tests/shm_frame.h), for the host supervisor's watchdog (C++17, S12).
 *   shm_latest <region-name>        e.g. QVMSHM-lxfb
 * Exit status 0 and the number on stdout; 1 if the region does not exist or has no frame header yet. Written for this project. */
#include <iostream>
#include <string>

#include "../tests/shm_frame.h"
#include "mapped_region.hpp"

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::cerr << "usage: " << argv[0] << " region-name\n";
        return 2;
    }
    sdv::host::MappedRegion region;
    if (!region.map(argv[1], sizeof(shm_frame_hdr), false, true)) {   // uncached: the guest writes through a device mapping
        return 1;
    }
    const shm_frame_hdr* const header = region.at<shm_frame_hdr>(0U);
    if (header->magic != SHM_FRAME_MAGIC) {
        return 1;
    }
    std::cout << header->latest << '\n';
    return 0;
}
