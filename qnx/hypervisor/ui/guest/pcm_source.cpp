/* See pcm_source.hpp. */
#include "pcm_source.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>

#define DR_MP3_NO_STDIO               // as in mp3_impl.c: no C file functions are declared here
#include "../third_party/dr_mp3.h"   // declarations only; the implementation is in mp3_impl.c

namespace sdv::guest {

namespace {

constexpr std::uint32_t kMaxChannels = 2U;
constexpr std::size_t kMaxTitle = 60U;   // longer titles are cut

/* The whole file in memory; empty if it cannot be read. */
std::vector<std::uint8_t> readFile(const std::string& path)
{
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        return {};
    }
    const std::streamsize size = in.tellg();
    if (size <= 0) {
        return {};
    }
    std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
    in.seekg(0);
    in.read(reinterpret_cast<char*>(data.data()), size);   // deviation from rule 8.2.5: the file's bytes are read into a byte buffer
    if (in.gcount() != size) {
        return {};
    }
    return data;
}

std::uint32_t le16(const std::uint8_t* p) noexcept
{
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8U);
}

std::uint32_t le32(const std::uint8_t* p) noexcept
{
    return le16(p) | (le16(p + 2) << 16U);
}

bool hasExtension(const std::string& path, const std::string& ext)
{
    if (path.size() < ext.size()) {
        return false;
    }
    const std::size_t at = path.size() - ext.size();
    for (std::size_t i = 0U; i < ext.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(path[at + i])) != static_cast<unsigned char>(ext[i])) {
            return false;
        }
    }
    return true;
}

/* A RIFF/WAVE file with 16-bit PCM, in memory. */
class WavSource final : public PcmSource {
public:
    bool load(const std::string& path)
    {
        const std::vector<std::uint8_t> file = readFile(path);
        if ((file.size() < 12U) || (std::memcmp(file.data(), "RIFF", 4U) != 0) || (std::memcmp(&file[8], "WAVE", 4U) != 0)) {
            return false;
        }
        bool formatOk = false;
        std::size_t at = 12U;
        while ((at + 8U) <= file.size()) {   // walk the chunks until "data"
            const std::size_t length = le32(&file[at + 4U]);
            const std::size_t body = at + 8U;
            if ((std::memcmp(&file[at], "fmt ", 4U) == 0) && (length >= 16U) && ((body + 16U) <= file.size())) {
                channels_ = le16(&file[body + 2U]);
                rate_ = le32(&file[body + 4U]);
                formatOk = (le16(&file[body]) == 1U) && (le16(&file[body + 14U]) == 16U) && (channels_ >= 1U) && (channels_ <= kMaxChannels);
            } else if (std::memcmp(&file[at], "data", 4U) == 0) {
                if (!formatOk) {
                    return false;
                }
                const std::size_t available = std::min(length, file.size() - body);
                const std::size_t usable = available - (available % (2U * channels_));
                pcm_.assign(file.begin() + static_cast<std::ptrdiff_t>(body), file.begin() + static_cast<std::ptrdiff_t>(body + usable));
                return !pcm_.empty();
            }
            at = body + length + (length & 1U);
        }
        return false;
    }

    std::uint32_t rate() const noexcept override { return rate_; }
    std::uint32_t channels() const noexcept override { return channels_; }

    void read(std::uint8_t* out, std::size_t bytes) override
    {
        for (std::size_t i = 0U; i < bytes;) {
            const std::size_t n = std::min(pcm_.size() - position_, bytes - i);
            std::memcpy(&out[i], &pcm_[position_], n);
            i += n;
            position_ += n;
            if (position_ >= pcm_.size()) {
                position_ = 0U;
            }
        }
    }

    void rewind() override { position_ = 0U; }
    double seconds() const noexcept override { return static_cast<double>(pcm_.size() / (2U * channels_)) / static_cast<double>(rate_); }
    const char* kind() const noexcept override { return "WAV"; }

private:
    std::vector<std::uint8_t> pcm_;
    std::size_t position_{0U};
    std::uint32_t rate_{0U};
    std::uint32_t channels_{0U};
};

/* An MP3 file, in memory, decoded by dr_mp3 as it is read. */
class Mp3Source final : public PcmSource {
public:
    ~Mp3Source() override
    {
        if (open_) {
            drmp3_uninit(&decoder_);
        }
    }

    bool load(const std::string& path)
    {
        file_ = readFile(path);
        if (file_.empty() || (drmp3_init_memory(&decoder_, file_.data(), file_.size(), nullptr) == 0U)) {
            return false;
        }
        open_ = true;
        if ((decoder_.channels < 1U) || (decoder_.channels > kMaxChannels) || (decoder_.sampleRate == 0U)) {
            return false;
        }
        frames_ = drmp3_get_pcm_frame_count(&decoder_);   // reads the frame headers of the whole file once; the position is at the start again after it
        rewind();
        return frames_ > 0U;
    }

    std::uint32_t rate() const noexcept override { return decoder_.sampleRate; }
    std::uint32_t channels() const noexcept override { return decoder_.channels; }

    void read(std::uint8_t* out, std::size_t bytes) override
    {
        const std::size_t frameBytes = 2U * decoder_.channels;
        const std::size_t frames = bytes / frameBytes;
        scratch_.resize(frames * decoder_.channels);
        std::size_t done = 0U;      // frames decoded so far
        bool restarted = false;     // the track was rewound without getting any sound: a broken file must not loop for ever
        while (done < frames) {
            const drmp3_uint64 got = drmp3_read_pcm_frames_s16(&decoder_, frames - done, &scratch_[done * decoder_.channels]);
            if (got > 0U) {
                done += static_cast<std::size_t>(got);
                restarted = false;
            } else if (restarted || (drmp3_seek_to_pcm_frame(&decoder_, 0U) == 0U)) {
                std::fill(scratch_.begin() + static_cast<std::ptrdiff_t>(done * decoder_.channels), scratch_.end(), static_cast<std::int16_t>(0));
                break;              // silence for the rest of the block
            } else {
                restarted = true;
            }
        }
        std::memcpy(out, scratch_.data(), frames * frameBytes);   // the guest is little endian, like the PCM format of the ring
    }

    void rewind() override { static_cast<void>(drmp3_seek_to_pcm_frame(&decoder_, 0U)); }
    double seconds() const noexcept override { return static_cast<double>(frames_) / static_cast<double>(decoder_.sampleRate); }
    const char* kind() const noexcept override { return "MP3"; }

private:
    std::vector<std::uint8_t> file_;
    std::vector<std::int16_t> scratch_;
    drmp3 decoder_{};
    drmp3_uint64 frames_{0U};
    bool open_{false};
};

/* See PcmSource::title(). */
std::string titleFor(const std::string& path)
{
    const std::size_t slash = path.find_last_of('/');
    const std::string name = (slash == std::string::npos) ? path : path.substr(slash + 1U);
    const std::size_t dot = name.find_last_of('.');
    const std::string stem = (dot == std::string::npos) ? name : name.substr(0U, dot);
    std::ifstream sidecar(path.substr(0U, path.size() - (name.size() - stem.size())) + ".title");
    std::string line;
    if (sidecar && std::getline(sidecar, line)) {
        while (!line.empty() && ((line.back() == '\r') || (line.back() == ' '))) {
            line.pop_back();
        }
        if (!line.empty()) {
            return line.substr(0U, kMaxTitle);
        }
    }
    std::string title = stem.substr(0U, kMaxTitle);
    std::replace(title.begin(), title.end(), '-', ' ');
    std::replace(title.begin(), title.end(), '_', ' ');
    if (!title.empty()) {
        title[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(title[0])));
    }
    return title;
}

}  // namespace

std::unique_ptr<PcmSource> openPcmSource(const std::string& path)
{
    if (hasExtension(path, ".mp3")) {
        auto source = std::make_unique<Mp3Source>();
        if (source->load(path)) {
            source->setTitle(titleFor(path));
            return source;
        }
    } else if (hasExtension(path, ".wav")) {
        auto source = std::make_unique<WavSource>();
        if (source->load(path)) {
            source->setTitle(titleFor(path));
            return source;
        }
    } else {
        std::cerr << "lx_audio: " << path << ": only .wav and .mp3 files are supported\n";
        return nullptr;
    }
    std::cerr << "lx_audio: cannot load " << path << '\n';
    return nullptr;
}

}  // namespace sdv::guest
