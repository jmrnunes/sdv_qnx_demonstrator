/* Where the guest's audio player gets its sound from (docs/studies/S11, S12; C++17): a track file that is read, decoded if need be, and
 * handed out as 16-bit little-endian PCM, looping at its end. Two kinds: a WAV file (16-bit PCM, held in memory) and an MP3 file (held in
 * memory and decoded as it is read, so that a whole track costs the size of the file and not of the decoded sound). The kind is chosen from
 * the file name's extension, ".wav" or ".mp3" in any case. */
#ifndef SDV_GUEST_PCM_SOURCE_HPP
#define SDV_GUEST_PCM_SOURCE_HPP
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace sdv::guest {

class PcmSource {
public:
    PcmSource() = default;
    virtual ~PcmSource() = default;
    PcmSource(const PcmSource&) = delete;
    PcmSource& operator=(const PcmSource&) = delete;
    PcmSource(PcmSource&&) = delete;
    PcmSource& operator=(PcmSource&&) = delete;

    /* Sample rate in Hz and channel count (1 or 2) of what read() returns. */
    virtual std::uint32_t rate() const noexcept = 0;
    virtual std::uint32_t channels() const noexcept = 0;
    /* Writes exactly `bytes` bytes (a whole number of frames) to `out`, starting again from the beginning when the track ends. */
    virtual void read(std::uint8_t* out, std::size_t bytes) = 0;
    /* Back to the start of the track. */
    virtual void rewind() = 0;
    /* The length of one pass in seconds, and the kind of file ("MP3" or "WAV"). */
    virtual double seconds() const noexcept = 0;
    virtual const char* kind() const noexcept = 0;

    /* What the music application shows: the text in `<track without extension>.title` (first line) if that file exists, else the file name
     * without its folder and extension with "-" and "_" turned into spaces and a capital first letter. (The files carry no title tags.) */
    const std::string& title() const noexcept { return title_; }
    void setTitle(std::string title) { title_ = std::move(title); }

private:
    std::string title_;
};

/* Opens the track; null (with a message on stderr) if the file is missing, is not a supported kind or cannot be decoded. */
std::unique_ptr<PcmSource> openPcmSource(const std::string& path);

}  // namespace sdv::guest
#endif
