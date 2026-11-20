/* See mapped_region.hpp. */
#include "mapped_region.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <utility>

namespace sdv::host {

MappedRegion::~MappedRegion() { release(); }

MappedRegion::MappedRegion(MappedRegion&& other) noexcept : base_(other.base_), bytes_(other.bytes_), identity_(other.identity_)
{
    other.base_ = nullptr;
    other.bytes_ = 0U;
}

MappedRegion& MappedRegion::operator=(MappedRegion&& other) noexcept
{
    if (this != &other) {
        release();
        base_ = other.base_;
        bytes_ = other.bytes_;
        identity_ = other.identity_;
        other.base_ = nullptr;
        other.bytes_ = 0U;
    }
    return *this;
}

void MappedRegion::release() noexcept
{
    if (base_ != nullptr) {
        static_cast<void>(::munmap(base_, bytes_));
        base_ = nullptr;
        bytes_ = 0U;
    }
}

bool MappedRegion::map(const std::string& name, std::size_t minBytes, bool writable, bool uncached)
{
    release();
    const std::string path = "/" + name;   // shm_open wants the leading slash
    const int fd = ::shm_open(path.c_str(), writable ? O_RDWR : O_RDONLY, 0);
    if (fd < 0) {
        return false;
    }
    struct stat st{};
    if ((::fstat(fd, &st) != 0) || (static_cast<std::size_t>(st.st_size) < (kControlPageBytes + minBytes))) {
        static_cast<void>(::close(fd));
        return false;
    }
    int protection = PROT_READ;
    if (writable) {
        protection |= PROT_WRITE;
    }
    if (uncached) {
        protection |= PROT_NOCACHE;
    }
    void* const p = ::mmap(nullptr, static_cast<std::size_t>(st.st_size), protection, MAP_SHARED, fd, 0);
    static_cast<void>(::close(fd));
    if (p == MAP_FAILED) {
        return false;
    }
    base_ = static_cast<std::uint8_t*>(p);
    bytes_ = static_cast<std::size_t>(st.st_size);
    identity_ = RegionIdentity{st.st_dev, st.st_ino};
    return true;
}

bool MappedRegion::peek(const std::string& name, std::size_t minBytes, RegionIdentity& identity)
{
    const std::string path = "/" + name;
    const int fd = ::shm_open(path.c_str(), O_RDONLY, 0);
    if (fd < 0) {
        return false;
    }
    struct stat st{};
    const bool ok = (::fstat(fd, &st) == 0) && (static_cast<std::size_t>(st.st_size) >= (kControlPageBytes + minBytes));
    static_cast<void>(::close(fd));
    if (ok) {
        identity = RegionIdentity{st.st_dev, st.st_ino};
    }
    return ok;
}

}  // namespace sdv::host
