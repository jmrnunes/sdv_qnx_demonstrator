/* The status resource manager, a process on the QNX host (README.md; C++17, QNX): it shows the system as files that any program, or a person with `cat`,
 * can read, through the QNX resource manager framework (dispatch, iofunc):
 *   /dev/sdv/vehicle    the safety core's vehicle state region, in the lines state_dump prints (qnx/safety_core/state_text.hpp)
 *   /dev/sdv/guardian   what the partition guardian has done (qnx/guardian/guardian_state.hpp)
 * A reader only: each read maps the region read-only, makes the text and unmaps it, so a restarted safety core or guardian is seen without a restart here.
 * The text is made anew on every read; a reader that takes a file in several reads can see two moments joined, which `cat` (one read of 4 KiB or more) does not.
 * It writes nothing, and refuses to open a file for writing, root included (the mode alone does not stop root). Usage: status_resmgr (run as root, which attaching a path needs). */
#include <errno.h>
#include <fcntl.h>
#include <sys/dispatch.h>
#include <sys/iofunc.h>
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../guardian/guardian_state.hpp"
#include "../safety_core/state_text.hpp"
#include "../safety_core/vehicle_state.hpp"

namespace {

enum class Kind { Vehicle, Guardian };

/* One file: the framework's attribute first, so that the attribute a request carries leads back to the file. */
struct File {
    iofunc_attr_t attr;
    Kind kind;
    const char* path;
};

File files[] = {{{}, Kind::Vehicle, "/dev/sdv/vehicle"}, {{}, Kind::Guardian, "/dev/sdv/guardian"}};

uint64_t monotonicMs() noexcept
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (static_cast<uint64_t>(now.tv_sec) * 1000U) + (static_cast<uint64_t>(now.tv_nsec) / 1000000U);
}

/* Maps a shared region read-only, if it exists and is at least `size` bytes; nullptr otherwise. */
const void* mapReadOnly(const char* name, std::size_t size) noexcept
{
    const int fd = shm_open(name, O_RDONLY, 0);
    if (fd < 0) {
        return nullptr;
    }
    struct stat info{};
    void* mapped = MAP_FAILED;
    if ((fstat(fd, &info) == 0) && (info.st_size >= static_cast<off_t>(size))) {
        mapped = mmap(nullptr, size, PROT_READ, MAP_SHARED, fd, 0);
    }
    close(fd);
    return (mapped == MAP_FAILED) ? nullptr : mapped;
}

std::size_t vehicleText(char* out, std::size_t size) noexcept
{
    const void* const mapped = mapReadOnly(sdv::core::kRegionName, sizeof(sdv::core::Region));
    if (mapped == nullptr) {
        return static_cast<std::size_t>(std::snprintf(out, size, "no vehicle state: the safety core has not made its region\n"));
    }
    const sdv::core::Region& region = *static_cast<const sdv::core::Region*>(mapped);
    std::size_t used = 0U;
    if (sdv::core::looksValid(region)) {
        used = sdv::core::formatState(region, monotonicMs(), out, size);
    } else {
        used = static_cast<std::size_t>(std::snprintf(out, size, "the vehicle state region is not one the safety core wrote (magic, version or size differ)\n"));
    }
    munmap(const_cast<void*>(mapped), sizeof(sdv::core::Region));
    return used;
}

std::size_t guardianText(char* out, std::size_t size) noexcept
{
    const void* const mapped = mapReadOnly(sdv::guardian::kStateName, sizeof(sdv::guardian::State));
    if (mapped == nullptr) {
        return static_cast<std::size_t>(std::snprintf(out, size, "no guardian: its region does not exist\n"));
    }
    const sdv::guardian::State& state = *static_cast<const sdv::guardian::State*>(mapped);
    int wrote = 0;
    if (state.magic.load(std::memory_order_acquire) == sdv::guardian::kStateMagic) {
        wrote = std::snprintf(out, size, "guardian  restarts %u  last reason %u (1 no first frame, 2 the frames stopped, 3 over its processor budget)  guest %s\n",
                              state.restarts.load(std::memory_order_acquire), state.lastReason.load(std::memory_order_relaxed),
                              (state.off.load(std::memory_order_relaxed) != 0U) ? "switched off" : "on");
    } else {
        wrote = std::snprintf(out, size, "guardian  its region is not ready\n");
    }
    munmap(const_cast<void*>(mapped), sizeof(sdv::guardian::State));
    return (wrote > 0) ? static_cast<std::size_t>(wrote) : 0U;
}

/* An open: refused for writing, whoever asks; otherwise the framework's own. */
int ioOpen(resmgr_context_t* ctp, io_open_t* msg, RESMGR_HANDLE_T* handle, void* extra)
{
    if ((msg->connect.ioflag & _IO_FLAG_WR) != 0U) {
        return EROFS;
    }
    return iofunc_open_default(ctp, msg, static_cast<iofunc_attr_t*>(handle), extra);
}

/* A read: the file's text from the reader's offset on, as much as it asked for. */
int ioRead(resmgr_context_t* ctp, io_read_t* msg, void* handle)
{
    iofunc_ocb_t* const ocb = static_cast<iofunc_ocb_t*>(handle);   // the framework's default open control block (iofunc_func_init)
    const int status = iofunc_read_verify(ctp, msg, ocb, nullptr);
    if (status != EOK) {
        return status;
    }
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) {
        return ENOSYS;
    }
    static char text[sdv::core::kStateTextSize];   // one request at a time: the dispatch loop is single-threaded
    const File* const file = reinterpret_cast<const File*>(ocb->attr);
    std::size_t length = (file->kind == Kind::Vehicle) ? vehicleText(text, sizeof(text)) : guardianText(text, sizeof(text));
    if (length >= sizeof(text)) {
        length = sizeof(text) - 1U;
    }
    const std::size_t offset = (ocb->offset < 0) ? 0U : static_cast<std::size_t>(ocb->offset);
    std::size_t count = (offset >= length) ? 0U : (length - offset);
    if (count > msg->i.nbytes) {
        count = msg->i.nbytes;
    }
    ocb->offset += static_cast<off_t>(count);
    ocb->attr->flags |= IOFUNC_ATTR_ATIME;
    _IO_SET_READ_NBYTES(ctp, static_cast<int64_t>(count));
    MsgReply(ctp->rcvid, static_cast<long>(count), text + offset, count);   // replied here, from the buffer, not through the framework after it is gone
    return _RESMGR_NOREPLY;
}

}  // namespace

int main(int argc, char** /*argv*/)
{
    if (argc > 1) {
        std::fprintf(stderr, "usage: status_resmgr\n");
        return 2;
    }
    dispatch_t* const dispatch = dispatch_create();
    if (dispatch == nullptr) {
        std::fprintf(stderr, "status_resmgr: cannot create the dispatch (%s)\n", std::strerror(errno));
        return 1;
    }
    static resmgr_connect_funcs_t connectFunctions;
    static resmgr_io_funcs_t ioFunctions;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connectFunctions, _RESMGR_IO_NFUNCS, &ioFunctions);
    connectFunctions.open = ioOpen;
    ioFunctions.read = ioRead;
    resmgr_attr_t attributes{};
    attributes.nparts_max = 1;
    attributes.msg_max_size = 2048;
    for (File& file : files) {
        iofunc_attr_init(&file.attr, S_IFREG | 0444, nullptr, nullptr);
        if (resmgr_attach(dispatch, &attributes, file.path, _FTYPE_ANY, 0, &connectFunctions, &ioFunctions, &file.attr) == -1) {
            std::fprintf(stderr, "status_resmgr: cannot attach %s (%s)\n", file.path, std::strerror(errno));
            return 1;
        }
    }
    dispatch_context_t* context = dispatch_context_alloc(dispatch);
    if (context == nullptr) {
        std::fprintf(stderr, "status_resmgr: cannot allocate the dispatch context (%s)\n", std::strerror(errno));
        return 1;
    }
    std::printf("status_resmgr: serving /dev/sdv/vehicle and /dev/sdv/guardian\n");
    std::fflush(stdout);
    for (;;) {
        context = dispatch_block(context);
        if (context == nullptr) {
            std::fprintf(stderr, "status_resmgr: dispatch_block failed (%s)\n", std::strerror(errno));
            return 1;
        }
        dispatch_handler(context);
    }
}
