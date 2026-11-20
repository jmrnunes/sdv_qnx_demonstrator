/* Guest side of the shared-memory frame test (docs/studies/S04, step 3; C++17, S12). Runs in the QNX guest.
 *   shm_guest <factory-paddr-hex> <intr> <name> <width> <height> <seconds> <fps (0 = as fast as possible)> [mode]
 * Finds or creates the region <name> through the shmem vdev's factory page (MMIO variant: `loc` and `intr` in the guest's qvm configuration),
 * then writes frames (double buffered, see shm_frame.h) at <fps> for <seconds> and reports the rate.
 * mode 0 (default): every frame is one colour derived from the frame number, so a reader can check frames.
 * mode 1: a picture (colour bars and a moving white box) for looking at on a screen.
 * Register use follows <qvm/guest_shm.h> and QNX's sample program ghstest.c in the hypervisor guest BSP (shmem-guest); the frame logic is
 * this project's own. */
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <qvm/guest_shm.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <string_view>
#include <thread>
#include <vector>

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
    std::uint64_t factoryPhysical = 0U;
    std::uint32_t w = 0U;
    std::uint32_t h = 0U;
    double seconds = 0.0;
    double fps = 0.0;
    int mode = 0;
    if (((argc < 8) || (argc > 9)) || !sdv::ui::parseInteger(std::string_view(argv[1]), factoryPhysical, 16) || !sdv::ui::parseInteger(std::string_view(argv[4]), w)
        || !sdv::ui::parseInteger(std::string_view(argv[5]), h) || !sdv::ui::parseDouble(argv[6], seconds) || !sdv::ui::parseDouble(argv[7], fps)
        || ((argc == 9) && !sdv::ui::parseInteger(std::string_view(argv[8]), mode)) || (w < 200U) || (h < 100U)) {
        std::cerr << "usage: " << argv[0] << " paddr intr name width height seconds fps [mode]\n";
        return 2;
    }
    const char* const name = argv[3];
    const std::size_t pixBytes = static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4U;
    const std::size_t region = SHM_CTRL_BYTES + sizeof(shm_frame_hdr) + (2U * pixBytes);
    const std::size_t pages = (region + 4095U) / 4096U;

    if (ThreadCtl(_NTO_TCTL_IO, nullptr) == -1) {
        std::cerr << "ThreadCtl failed (run as root)\n";
        return 1;
    }
    void* const factoryMap = mmap(nullptr, 0x1000, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_PHYS, NOFD, static_cast<off_t>(factoryPhysical));
    if (factoryMap == MAP_FAILED) {
        std::cerr << "cannot map the factory page\n";
        return 1;
    }
    volatile guest_shm_factory* const f = static_cast<volatile guest_shm_factory*>(factoryMap);   // MMIO registers
    if (f->signature != GUEST_SHM_SIGNATURE) {
        std::cout << "bad signature " << std::hex << f->signature << std::dec << std::endl;
        return 1;
    }
    for (std::size_t i = 0U; (i < (GUEST_SHM_MAX_NAME - 1U)) && (name[i] != '\0'); ++i) {
        f->name[i] = name[i];
    }
    guest_shm_create(f, static_cast<unsigned>(pages));   // size is in 4 KB pages (guest_shm.h); creates the region if absent
    std::cout << "factory status " << f->status << ", control page at 0x" << std::hex << f->shmem << std::dec << ", " << pages << " pages requested (" << region << " bytes)" << std::endl;
    if (f->status != GSS_OK) {
        return 1;
    }

    void* const baseMap = mmap(nullptr, region, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_PHYS, NOFD, static_cast<off_t>(f->shmem));
    if (baseMap == MAP_FAILED) {
        std::cerr << "cannot map the region\n";
        return 1;
    }
    std::uint8_t* const base = static_cast<std::uint8_t*>(baseMap);
    shm_frame_hdr* const hdr = reinterpret_cast<shm_frame_hdr*>(base + SHM_CTRL_BYTES);   // deviation from rule 8.2.5: a structure in the shared region
    const std::size_t pixels = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    std::uint32_t* const slot0 = reinterpret_cast<std::uint32_t*>(hdr + 1);               // deviation from rule 8.2.5: the pixels follow the header
    const std::array<std::uint32_t*, 2> slots{{slot0, slot0 + pixels}};
    hdr->latest = 0U;
    hdr->magic = SHM_FRAME_MAGIC;
    hdr->width = w;
    hdr->height = h;

    std::vector<std::uint32_t> bars;   // mode 1: the bars, drawn once
    if (mode == 1) {
        static constexpr std::array<std::uint32_t, 8> colours{{0xff0000ffU, 0xff00ff00U, 0xffff0000U, 0xff00ffffU, 0xffff00ffU, 0xffffff00U, 0xff808080U, 0xff202020U}};   // R,G,B order of the Screen format is checked on the panel
        bars.resize(pixels);
        for (std::uint32_t y = 0U; y < h; ++y) {
            for (std::uint32_t x = 0U; x < w; ++x) {
                bars[(static_cast<std::size_t>(y) * w) + x] = colours[(x * 8U) / w];
            }
        }
    }
    const double t0 = now();
    double tLast = t0;
    double next = t0;
    std::uint64_t n = 0U;
    std::uint64_t nLast = 0U;
    while ((now() - t0) < seconds) {
        ++n;
        std::uint32_t* const pix = slots[n & 1U];
        if (mode == 1) {
            std::memcpy(pix, bars.data(), pixBytes);
            const std::uint32_t bx = static_cast<std::uint32_t>((n * 8U) % (w - 100U));
            const std::uint32_t by = (h / 2U) - 50U;
            for (std::uint32_t y = by; y < (by + 100U); ++y) {
                for (std::uint32_t x = bx; x < (bx + 100U); ++x) {
                    pix[(static_cast<std::size_t>(y) * w) + x] = 0xffffffffU;
                }
            }
        } else {
            const std::uint32_t v = static_cast<std::uint32_t>(n) * 0x01010101U;   // the whole frame is one value derived from n: a bad frame is visible
            std::fill(pix, pix + pixels, v);
        }
        std::atomic_thread_fence(std::memory_order_seq_cst);   // pixels before the publish
        hdr->latest = n;
        double t = now();
        if (fps > 0.0) {   // pace: sleep until the next frame time
            next += 1.0 / fps;
            if (next > t) {
                std::this_thread::sleep_for(std::chrono::duration<double>(next - t));
            } else {
                next = t;   // running late: do not try to catch up
            }
        }
        t = now();
        if ((t - tLast) >= 2.0) {
            std::cout << "guest wrote " << n << " frames, " << std::fixed << std::setprecision(1) << (static_cast<double>(n - nLast) / (t - tLast)) << " fps" << std::endl;
            tLast = t;
            nLast = n;
        }
    }
    std::cout << "guest done: " << n << " frames in " << std::fixed << std::setprecision(1) << (now() - t0) << " s = " << (static_cast<double>(n) / (now() - t0)) << " fps (" << w << 'x' << h << ")" << std::endl;
    return 0;
}
