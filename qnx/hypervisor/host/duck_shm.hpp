/* The duck channel's shared object (duck_channel.hpp; C++17, POSIX). */
#ifndef SDV_HOST_DUCK_SHM_HPP
#define SDV_HOST_DUCK_SHM_HPP
#include "duck_channel.hpp"

namespace sdv::host {

/* The channel, made first if it is not there yet; null if it cannot be. It stays mapped for the life of the process. */
DuckChannel* openDuckChannel() noexcept;

}  // namespace sdv::host
#endif
