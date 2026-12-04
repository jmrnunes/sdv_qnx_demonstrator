/* The duck channel's shared object (duck_channel.hpp; C++17, POSIX). Whichever of the two programs comes first makes it; a new object is all zero. */
#include "duck_shm.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace sdv::host {

DuckChannel* openDuckChannel() noexcept
{
    const int fd = shm_open(kDuckChannelName, O_RDWR | O_CREAT, 0600);
    if (fd < 0) {
        return nullptr;
    }
    struct stat info{};
    void* mapped = MAP_FAILED;
    if ((fstat(fd, &info) == 0) && ((info.st_size >= static_cast<off_t>(sizeof(DuckChannel))) || (ftruncate(fd, static_cast<off_t>(sizeof(DuckChannel))) == 0))) {
        mapped = mmap(nullptr, sizeof(DuckChannel), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    }
    close(fd);
    return (mapped == MAP_FAILED) ? nullptr : static_cast<DuckChannel*>(mapped);   // the zeroed bytes are the channel's initial state
}

}  // namespace sdv::host
