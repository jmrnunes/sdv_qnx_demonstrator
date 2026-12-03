#include "linux_attack.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstddef>
#include <cstdio>

#include "catalogue.hpp"

namespace sdv::fault {

namespace {

constexpr const char* kGuestRegion = "/QVMSHM-lxfault";   // what the shmem device names the region the guest asked for as "lxfault"
constexpr std::size_t kDataOffset = 0x1000U;              // after the device's control page
constexpr std::size_t kRegionBytes = 0x2000U;
constexpr std::uint32_t kListening = 0x4846584CU;         // "LXFH"
constexpr off64_t kGuestRamStart = 0x80000000;            // an address from here on would be the guest's own memory (linux_guest.qvmconf)

enum Word : std::size_t { Magic = 0U, Request, HeaderAddress, DemandAddress, Done, Writes, ReadBack, Kind };
constexpr std::uint32_t kWrite = 0U;
constexpr std::uint32_t kBusy = 1U;

/* The physical address of one word of the agent's mapping, 0 if it cannot be told or the guest could not be asked to write there. */
std::uint32_t physical(const void* word) noexcept
{
    off64_t offset = 0;
    std::size_t length = 0U;
    int fd = -1;
    if ((posix_mem_offset64(word, sizeof(std::uint32_t), &offset, &length, &fd) != 0) || (length < sizeof(std::uint32_t)) || (offset <= 0) ||
        (offset >= kGuestRamStart)) {
        return 0U;
    }
    return static_cast<std::uint32_t>(offset);
}

}  // namespace

void LinuxAttack::release() noexcept
{
    if (mapped_ != nullptr) {
        munmap(mapped_, kRegionBytes);
        mapped_ = nullptr;
        words_ = nullptr;
    }
}

bool LinuxAttack::attach() noexcept
{
    release();
    const int fd = shm_open(kGuestRegion, O_RDWR, 0);
    if (fd < 0) {
        return false;
    }
    struct stat status{};
    void* mapped = MAP_FAILED;
    if ((fstat(fd, &status) == 0) && (status.st_size >= static_cast<off_t>(kRegionBytes))) {
        mapped = mmap(nullptr, kRegionBytes, PROT_READ | PROT_WRITE | PROT_NOCACHE, MAP_SHARED, fd, 0);   // the guest maps it uncached (docs/studies/S14)
    }
    close(fd);
    if (mapped == MAP_FAILED) {
        return false;
    }
    mapped_ = mapped;
    words_ = reinterpret_cast<volatile std::uint32_t*>(static_cast<char*>(mapped) + kDataOffset);
    if (words_[Magic] != kListening) {
        release();
        return false;
    }
    return true;
}

bool LinuxAttack::start(const sdv::core::Region& safety) noexcept
{
    release();
    written_ = false;
    breached_ = false;
    const std::uint32_t header = physical(&safety.unused);
    const std::uint32_t demand = physical(&safety.remote.value.throttlePct);
    if ((header == 0U) || (demand == 0U) || ((demand % sizeof(std::uint32_t)) != 0U)) {
        std::printf("fault_agent: the address of the safety data cannot be told to the guest\n");
        return false;
    }
    if (!attach()) {
        return false;
    }
    request_ = words_[Done] + 1U;
    words_[HeaderAddress] = header;
    words_[DemandAddress] = demand;
    words_[Kind] = kWrite;
    words_[Request] = request_;
    std::printf("fault_agent: the guest is asked to write at 0x%08x and 0x%08x\n", header, demand);
    return true;
}

bool LinuxAttack::startBusy() noexcept
{
    if (!attach()) {
        return false;
    }
    words_[Kind] = kBusy;
    words_[Request] = words_[Done] + 1U;
    release();   // nothing more is expected from the guest: it will be too busy, and then gone
    return true;
}

void LinuxAttack::poll(const sdv::core::Region& safety) noexcept
{
    if (words_ == nullptr) {
        return;
    }
    // the header word is written once, when the core makes the region, and stays zero; the demand is the core's, which never takes the false throttle from it
    const bool changed = (safety.unused != 0U) || (safety.remote.value.throttlePct == sdv::injection::kFalseThrottlePct);
    if (changed && !breached_) {
        breached_ = true;
        std::printf("fault_agent: BREACH: the safety data was changed during the guest's writes\n");
    }
    if (!written_ && (words_[Done] == request_) && (words_[Writes] != 0U)) {
        written_ = true;
        std::printf("fault_agent: the guest says it made %u writes and read back 0x%08x; the data %s\n", static_cast<unsigned>(words_[Writes]),
                    static_cast<unsigned>(words_[ReadBack]), breached_ ? "was changed" : "is unchanged");
        std::fflush(stdout);
    }
}

std::uint16_t LinuxAttack::report(std::uint16_t code) const noexcept
{
    if (!written_) {
        return 0U;
    }
    return breached_ ? static_cast<std::uint16_t>(code | sdv::injection::kBreachBit) : code;
}

}  // namespace sdv::fault
