/* Access to the shared-memory regions of the hypervisor's shmem vdev from the Linux guest (C++17, docs/studies/S05, S12). The guest asks the
 * vdev's factory page (MMIO at a physical address, reached through /dev/mem) to create a region by name, and maps the region the same way.
 * The kernel maps /dev/mem as device memory, so accesses to a region must keep their alignment (S06, S09). This file and shared_memory.cpp
 * are the only place of the guest's code that turns an address into a pointer to a structure (reinterpret_cast, MISRA C++:2023 rule 8.2.5):
 * a recorded deviation. */
#ifndef SDV_GUEST_SHARED_MEMORY_HPP
#define SDV_GUEST_SHARED_MEMORY_HPP
#include <cstddef>
#include <cstdint>

namespace sdv::guest {

constexpr std::size_t kControlPageBytes = 0x1000U;   // every region starts with a control page (tests/shm_frame.h)

/* A mapped region: the bytes after its control page. */
class Region {
public:
    Region() noexcept = default;
    Region(std::uint8_t* base, std::size_t bytes) noexcept : base_(base), bytes_(bytes) {}

    bool valid() const noexcept { return base_ != nullptr; }
    std::size_t bytes() const noexcept { return bytes_; }
    std::uint8_t* data() const noexcept { return base_; }

    /* The region's contents as a structure of type T at `offset` bytes from its start (after the control page). */
    template <typename T>
    T* at(std::size_t offset) const noexcept
    {
        return reinterpret_cast<T*>(base_ + offset);   // deviation from rule 8.2.5, see above
    }

private:
    std::uint8_t* base_{nullptr};
    std::size_t bytes_{0U};
};

/* /dev/mem, kept open for the lifetime of the object. */
class PhysicalMemory {
public:
    PhysicalMemory() noexcept;
    ~PhysicalMemory();
    PhysicalMemory(const PhysicalMemory&) = delete;
    PhysicalMemory& operator=(const PhysicalMemory&) = delete;
    PhysicalMemory(PhysicalMemory&&) = delete;
    PhysicalMemory& operator=(PhysicalMemory&&) = delete;

    bool ok() const noexcept { return fd_ >= 0; }
    /* Maps `bytes` bytes at the physical address; nullptr if that failed. The mapping lasts until the program ends. */
    std::uint8_t* map(std::uint64_t physical, std::size_t bytes) const noexcept;

private:
    int fd_;
};

/* The shmem vdev's factory page. */
class FactoryPage {
public:
    FactoryPage(const PhysicalMemory& memory, std::uint64_t physical) noexcept;

    /* False if there is no vdev behind the page (wrong signature). */
    bool valid() const noexcept;
    /* Create a region of `bytes` bytes after its control page and map it; an invalid Region if that failed. */
    Region create(const char* name, std::size_t bytes) const noexcept;

private:
    const PhysicalMemory& memory_;
    std::uint8_t* page_;
};

}  // namespace sdv::guest
#endif
