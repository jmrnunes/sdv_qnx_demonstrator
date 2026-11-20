/* See shared_memory.hpp. */
#include "shared_memory.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <array>
#include <cstring>
#include <iostream>

namespace sdv::guest {

namespace {

constexpr std::uint64_t kSignature = 0x4d534732474d5651ULL;   // "QVMG2GSM", as in <qvm/guest_shm.h>
constexpr std::size_t kPageBytes = 4096U;

/* Factory page registers (offsets as in <qvm/guest_shm.h>; confirmed on the Pi with devmem, docs/studies/S05). */
struct FactoryRegisters {
    volatile std::uint64_t signature;
    volatile std::uint64_t shmem;
    volatile std::uint32_t vector;
    volatile std::uint32_t status;
    volatile std::uint32_t size;
    volatile std::uint32_t name[8];
    volatile std::uint32_t find;
    volatile std::uint32_t flags;
};

FactoryRegisters* registers(std::uint8_t* page) noexcept
{
    return reinterpret_cast<FactoryRegisters*>(page);   // deviation from rule 8.2.5: MMIO registers
}

}  // namespace

PhysicalMemory::PhysicalMemory() noexcept : fd_(::open("/dev/mem", O_RDWR | O_SYNC)) {}

PhysicalMemory::~PhysicalMemory()
{
    if (fd_ >= 0) {
        static_cast<void>(::close(fd_));
    }
}

std::uint8_t* PhysicalMemory::map(std::uint64_t physical, std::size_t bytes) const noexcept
{
    void* const p = ::mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, static_cast<off_t>(physical));
    return (p == MAP_FAILED) ? nullptr : static_cast<std::uint8_t*>(p);
}

FactoryPage::FactoryPage(const PhysicalMemory& memory, std::uint64_t physical) noexcept
    : memory_(memory), page_(memory.map(physical, kPageBytes))
{
}

bool FactoryPage::valid() const noexcept
{
    return (page_ != nullptr) && (registers(page_)->signature == kSignature);
}

Region FactoryPage::create(const char* name, std::size_t bytes) const noexcept
{
    FactoryRegisters* const f = registers(page_);
    std::array<char, 32> tmp{};
    std::strncpy(tmp.data(), name, tmp.size() - 1U);
    for (std::size_t i = 0; i < 8U; ++i) {
        std::uint32_t w = 0U;
        std::memcpy(&w, &tmp[4U * i], sizeof w);
        f->name[i] = w;                                           // 32-bit stores: device memory
    }
    const std::size_t pages = (kControlPageBytes + bytes + (kPageBytes - 1U)) / kPageBytes;
    f->size = static_cast<std::uint32_t>(pages);                  // writing the size creates the region
    if (f->status != 0U) {
        std::cerr << "region " << name << ": status " << f->status << '\n';
        return Region{};
    }
    const std::uint64_t physical = f->shmem;
    std::uint8_t* const p = memory_.map(physical, pages * kPageBytes);
    if (p == nullptr) {
        std::cerr << "mmap of region " << name << " failed\n";
        return Region{};
    }
    std::cout << "lx_ui: region " << name << " at 0x" << std::hex << physical << std::dec << ", " << pages << " pages" << std::endl;
    return Region{p + kControlPageBytes, bytes};
}

}  // namespace sdv::guest
