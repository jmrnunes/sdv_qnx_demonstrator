/* See pcm_player.hpp. */
#include "pcm_player.hpp"

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <string>
#include <vector>

extern char** environ;

namespace sdv::host {

bool PcmPlayer::start(std::uint32_t rate, std::uint32_t channels, const Setup& setup)
{
    stop();
    std::array<int, 2> fds{{-1, -1}};
    if (::pipe(fds.data()) != 0) {
        return false;
    }
    static_cast<void>(::fcntl(fds[1], F_SETFD, FD_CLOEXEC));   // no other child may hold the pipe open
    posix_spawn_file_actions_t actions;
    static_cast<void>(::posix_spawn_file_actions_init(&actions));
    static_cast<void>(::posix_spawn_file_actions_adddup2(&actions, fds[0], STDIN_FILENO));
    static_cast<void>(::posix_spawn_file_actions_addclose(&actions, fds[0]));
    static_cast<void>(::posix_spawn_file_actions_addclose(&actions, fds[1]));
    if (setup.dropMessages) {
        static_cast<void>(::posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0));
    }
    const std::string rateText = std::to_string(rate);
    const std::string channelText = std::to_string(channels);
    const std::string bufferText = "--buffer-time=" + std::to_string(setup.bufferUs);
    const std::string periodText = "--period-time=" + std::to_string(setup.periodUs);
    std::vector<const char*> args{"aplay", "-q", "-t", "raw", "-f", "S16_LE", "-r", rateText.c_str(), "-c", channelText.c_str(),
                                  bufferText.c_str(), periodText.c_str(), "-", nullptr};
    pid_t pid = 0;
    const int rc = ::posix_spawnp(&pid, "aplay", &actions, nullptr, const_cast<char* const*>(args.data()), environ);   // argv is not const in the C interface
    static_cast<void>(::posix_spawn_file_actions_destroy(&actions));
    static_cast<void>(::close(fds[0]));
    if (rc != 0) {
        static_cast<void>(::close(fds[1]));
        return false;
    }
    if (setup.nonBlocking) {
        static_cast<void>(::fcntl(fds[1], F_SETFL, ::fcntl(fds[1], F_GETFL, 0) | O_NONBLOCK));
    }
    pid_ = pid;
    fd_ = fds[1];
    return true;
}

bool PcmPlayer::write(const void* data, std::size_t bytes) noexcept
{
    const char* p = static_cast<const char*>(data);
    std::size_t left = bytes;
    while (left > 0U) {
        const long n = writeSome(p, left);
        if (n < 0) {
            return false;
        }
        p += n;
        left -= static_cast<std::size_t>(n);
    }
    return true;
}

long PcmPlayer::writeSome(const void* data, std::size_t bytes) noexcept
{
    const ssize_t n = ::write(fd_, data, bytes);
    if (n >= 0) {
        return static_cast<long>(n);
    }
    return ((errno == EINTR) || (errno == EAGAIN)) ? 0 : -1;
}

void PcmPlayer::stop() noexcept
{
    if (fd_ >= 0) {
        static_cast<void>(::close(fd_));
        fd_ = -1;
    }
    if (pid_ > 0) {
        int status = 0;
        static_cast<void>(::waitpid(pid_, &status, 0));
        pid_ = 0;
    }
}

}  // namespace sdv::host
