/* Shows the Linux guest the auditor's record (C++17, QNX; development builds only): follows the record's file and writes it, as the lines of log_board.hpp, into the
 * region the guest made for it (tests/shm_log.h). Read back from the guest are the fact that its region is ready and its request to run the fault injection,
 * which is checked and written, as one of three words, where the safety core of a development build reads it (qnx/safety_core/test_request.hpp).
 *   log_view <auditor-record> <guest-region-name>     e.g. /tmp/auditor.log QVMSHM-lxlog */
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <memory>
#include <string>

#include "../../safety_core/test_request.hpp"
#include "log_board.hpp"
#include "test_requests.hpp"
#include "mapped_region.hpp"

namespace {

constexpr long kPeriodNs = 50000000L;
constexpr uint64_t kLookMs = 500U;           // how often a region that is missing, or may have been made anew, is looked for
constexpr std::size_t kMostPerTurn = 65536U;   // of the record read at a time, so that the screen is served while a long record is caught up

uint64_t monotonicMs() noexcept
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (static_cast<uint64_t>(now.tv_sec) * 1000U) + (static_cast<uint64_t>(now.tv_nsec) / 1000000U);
}

sdv::core::TestRequestWord* openRequest() noexcept
{
    const int fd = shm_open(sdv::core::kTestRequestName, O_RDWR | O_CREAT, 0644);
    if (fd < 0) {
        return nullptr;
    }
    void* mapped = MAP_FAILED;
    if (ftruncate(fd, static_cast<off_t>(sizeof(sdv::core::TestRequestWord))) == 0) {
        mapped = mmap(nullptr, sizeof(sdv::core::TestRequestWord), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    }
    close(fd);
    return (mapped == MAP_FAILED) ? nullptr : static_cast<sdv::core::TestRequestWord*>(mapped);   // a new object is zero: no request
}

/* Follows a text file that grows: hands every complete new line to the board. A file that is shorter than what was read, or another file under the same name, is
 * taken as a new record. */
class Follower {
public:
    explicit Follower(const char* path) noexcept : path_(path) {}
    ~Follower() { closeFile(); }
    Follower(const Follower&) = delete;
    Follower& operator=(const Follower&) = delete;

    void read(sdv::host::LogBoard& board)
    {
        struct stat named{};
        if (stat(path_, &named) != 0) {
            return;
        }
        if ((fd_ >= 0) && ((named.st_ino != inode_) || (named.st_size < offset_))) {
            closeFile();
            board.clear();
        }
        if (fd_ < 0) {
            fd_ = open(path_, O_RDONLY);
            if (fd_ < 0) {
                return;
            }
            inode_ = named.st_ino;
            offset_ = 0;
            partial_.clear();
        }
        std::array<char, 4096> chunk{};
        std::size_t taken = 0U;
        while (taken < kMostPerTurn) {
            const ssize_t got = ::read(fd_, chunk.data(), chunk.size());
            if (got <= 0) {
                break;
            }
            offset_ += got;
            taken += static_cast<std::size_t>(got);
            for (std::size_t i = 0U; i < static_cast<std::size_t>(got); ++i) {
                if (chunk[i] == '\n') {
                    board.feed(partial_);
                    partial_.clear();
                } else if (partial_.size() < 1024U) {
                    partial_.push_back(chunk[i]);
                } else {
                    // longer than any line of the record: the rest is dropped
                }
            }
        }
    }

private:
    void closeFile() noexcept
    {
        if (fd_ >= 0) {
            close(fd_);
            fd_ = -1;
        }
    }

    const char* path_;
    int fd_ = -1;
    ino_t inode_ = 0;
    off_t offset_ = 0;
    std::string partial_;
};

}  // namespace

int main(int argc, char** argv)
{
    if (argc != 3) {
        std::fprintf(stderr, "usage: log_view <auditor-record> <guest-region-name>\n");
        return 2;
    }
    const auto board = std::make_unique<sdv::host::LogBoard>();
    const auto writer = std::make_unique<sdv::host::LogWriter>();
    Follower record(argv[1]);
    sdv::host::MappedRegion guest;
    uint64_t nextLookMs = 0U;
    sdv::core::TestRequestWord* const requested = openRequest();
    if (requested == nullptr) {
        std::printf("log_view: no object for the requests: the buttons do nothing\n");
    }
    sdv::host::TestRequests requests{static_cast<uint32_t>(monotonicMs())};
    for (;;) {
        const uint64_t nowMs = monotonicMs();
        record.read(*board);
        if (nowMs >= nextLookMs) {
            nextLookMs = nowMs + kLookMs;
            sdv::host::RegionIdentity now{};
            // a restarted guest makes a new object under the same name, and gets the whole of what is kept again; the guest reads through a device mapping,
            // so the region is mapped uncached
            if (sdv::host::MappedRegion::peek(argv[2], sizeof(shm_log), now) && (!guest.valid() || (now != guest.identity()))) {
                sdv::host::MappedRegion fresh;
                if (fresh.map(argv[2], sizeof(shm_log), true, true)) {
                    guest = static_cast<sdv::host::MappedRegion&&>(fresh);
                    writer->reset(static_cast<uint32_t>(nowMs) | 1U);
                    requests.newGuest();
                    std::printf("log_view: writing into the guest's region %s\n", argv[2]);
                    std::fflush(stdout);
                }
            }
        }
        if (guest.valid()) {
            shm_log* const region = guest.at<shm_log>(0U);
            if (region->magic == SHM_LOG_MAGIC) {
                writer->write(*board, *region);
                uint32_t word = 0U;
                if ((requested != nullptr) && requests.take(region->request, nowMs, word)) {
                    requested->word.store(word, std::memory_order_release);
                    std::printf("log_view: the guest asks for %u: passed on\n", static_cast<unsigned>(word & 0xFFU));
                    std::fflush(stdout);
                }
            }
        }
        const timespec pause{0, kPeriodNs};
        nanosleep(&pause, nullptr);
    }
}
