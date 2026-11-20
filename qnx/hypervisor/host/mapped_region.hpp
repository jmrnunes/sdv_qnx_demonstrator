/* A shared-memory region of the hypervisor's shmem vdev, seen from the QNX host as a POSIX shared-memory object (/dev/shmem/<name>)
 * (C++17, docs/studies/S04, S12). The guest creates the region; the host opens it by name and maps it. A guest that is killed and started
 * again makes a new object under the same name, so the identity of the object can be compared to notice that. The only place of the host's
 * code that turns the mapped bytes into a pointer to a structure (reinterpret_cast, MISRA C++:2023 rule 8.2.5): a recorded deviation. */
#ifndef SDV_HOST_MAPPED_REGION_HPP
#define SDV_HOST_MAPPED_REGION_HPP
#include <sys/types.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace sdv::host {

constexpr std::size_t kControlPageBytes = 0x1000U;   // every region starts with a control page (tests/shm_frame.h)

/* Which object a name led to: two objects with the same identity are the same region. */
struct RegionIdentity {
    dev_t device{0};
    ino_t inode{0};
    bool operator==(const RegionIdentity& o) const noexcept { return (device == o.device) && (inode == o.inode); }
    bool operator!=(const RegionIdentity& o) const noexcept { return !(*this == o); }
};

class MappedRegion {
public:
    MappedRegion() noexcept = default;
    ~MappedRegion();
    MappedRegion(const MappedRegion&) = delete;
    MappedRegion& operator=(const MappedRegion&) = delete;
    MappedRegion(MappedRegion&& other) noexcept;
    MappedRegion& operator=(MappedRegion&& other) noexcept;

    /* Maps the region `name` (as the guest named it, without a slash). `minBytes` is what the caller needs after the control page. With
     * `uncached` the mapping is not cached: the guest reads and writes the region through a device mapping, so cached lines on this
     * side may be stale. False if the region does not exist, is too small, or cannot be mapped. */
    bool map(const std::string& name, std::size_t minBytes, bool writable, bool uncached);

    /* The identity of the object `name` now, without mapping it; false if there is none or it is too small. */
    static bool peek(const std::string& name, std::size_t minBytes, RegionIdentity& identity);

    /* The structure of type T at `offset` bytes from the very start of the mapping (before the control page, for programs that look for the header). */
    template <typename T>
    T* atStart(std::size_t offset) const noexcept
    {
        return reinterpret_cast<T*>(base_ + offset);   // deviation from rule 8.2.5, see above
    }

    bool valid() const noexcept { return base_ != nullptr; }
    const RegionIdentity& identity() const noexcept { return identity_; }
    std::size_t bytes() const noexcept { return bytes_; }

    /* The structure of type T at `offset` bytes after the control page. */
    template <typename T>
    T* at(std::size_t offset) const noexcept
    {
        return reinterpret_cast<T*>(base_ + kControlPageBytes + offset);   // deviation from rule 8.2.5, see above
    }

private:
    void release() noexcept;

    std::uint8_t* base_{nullptr};
    std::size_t bytes_{0U};
    RegionIdentity identity_{};
};

}  // namespace sdv::host
#endif
