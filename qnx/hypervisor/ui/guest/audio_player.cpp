/* See audio_player.hpp. */
#include "audio_player.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>

namespace sdv::guest {

namespace {

constexpr std::size_t kBlockBytes = 4096U;     // bytes written per step, a multiple of 64
constexpr std::uint64_t kAheadBytes = 16384U;  // bytes kept queued ahead of the host (about 93 ms at 44.1 kHz stereo)
constexpr std::size_t kUnitBytes = 64U;

std::uint32_t le32(const std::array<char, 8>& b, std::size_t at) noexcept
{
    std::uint32_t v = 0U;
    for (std::size_t i = 0; i < 4U; ++i) {
        v |= static_cast<std::uint32_t>(static_cast<unsigned char>(b[at + i])) << (8U * i);
    }
    return v;
}

std::uint32_t le16(const std::array<char, 16>& b, std::size_t at) noexcept
{
    return static_cast<std::uint32_t>(static_cast<unsigned char>(b[at])) | (static_cast<std::uint32_t>(static_cast<unsigned char>(b[at + 1U])) << 8U);
}

}  // namespace

AudioPlayer::~AudioPlayer()
{
    stop_ = true;
    if (thread_.joinable()) {
        thread_.join();
    }
}

/* Read a RIFF/WAVE file with 16-bit PCM into memory: walk the chunks until "data". */
bool AudioPlayer::loadWav(const std::string& path, std::uint32_t& rate, std::uint32_t& channels)
{
    std::ifstream in(path, std::ios::binary);
    std::array<char, 12> head{};
    if (!in.read(head.data(), 12) || (std::memcmp(head.data(), "RIFF", 4U) != 0) || (std::memcmp(&head[8], "WAVE", 4U) != 0)) {
        return false;
    }
    bool formatOk = false;
    for (;;) {
        std::array<char, 8> chunk{};
        if (!in.read(chunk.data(), 8)) {
            return false;
        }
        const std::uint32_t length = le32(chunk, 4U);
        const std::streamoff skip = static_cast<std::streamoff>(length) + static_cast<std::streamoff>(length & 1U);
        if ((std::memcmp(chunk.data(), "fmt ", 4U) == 0) && (length >= 16U)) {
            std::array<char, 16> fmt{};
            if (!in.read(fmt.data(), 16)) {
                return false;
            }
            const std::uint32_t tag = le16(fmt, 0U);
            channels = le16(fmt, 2U);
            const std::array<char, 8> rateBytes{{fmt[4], fmt[5], fmt[6], fmt[7], 0, 0, 0, 0}};
            rate = le32(rateBytes, 0U);
            formatOk = (tag == 1U) && (le16(fmt, 14U) == 16U) && (channels >= 1U) && (channels <= 2U);
            in.seekg(skip - 16, std::ios::cur);
        } else if (std::memcmp(chunk.data(), "data", 4U) == 0) {
            if (!formatOk) {
                return false;
            }
            pcm_.resize(length);
            in.read(reinterpret_cast<char*>(pcm_.data()), static_cast<std::streamsize>(length));   // deviation from rule 8.2.5: bytes as chars
            pcm_.resize(static_cast<std::size_t>(in.gcount()));
            pcm_.resize(pcm_.size() - (pcm_.size() % (2U * channels)));
            return !pcm_.empty();
        } else {
            in.seekg(skip, std::ios::cur);
        }
    }
}

bool AudioPlayer::start(shm_audio_ring* ring, const std::string& wavPath)
{
    std::uint32_t rate = 0U;
    std::uint32_t channels = 0U;
    if (!loadWav(wavPath, rate, channels)) {
        std::cerr << "lx_audio: cannot load " << wavPath << '\n';
        return false;
    }
    ring_ = ring;
    ring->head = 0U;
    ring->tail = 0U;
    ring->playing = 0U;
    ring->volume = 0U;
    ring->underruns = 0U;
    ring->rate = rate;
    ring->channels = channels;
    ring->cap = SHM_AUDIO_CAP;
    std::atomic_thread_fence(std::memory_order_seq_cst);
    ring->magic = SHM_AUDIO_MAGIC;
    thread_ = std::thread(&AudioPlayer::run, this);
    std::cout << "lx_audio: " << wavPath << ", " << rate << " Hz, " << channels << " channels, " << pcm_.size() << " bytes" << std::endl;
    return true;
}

void AudioPlayer::set(bool playing, double volume, int track) noexcept
{
    const double v = (volume < 0.0) ? 0.0 : ((volume > 1.0) ? 100.0 : (volume * 100.0));
    volume_ = static_cast<int>(v + 0.5);
    track_ = track;
    playing_ = playing;
}

void AudioPlayer::run()
{
    std::array<std::uint8_t, kBlockBytes> block{};
    while (!stop_) {
        ring_->volume = static_cast<std::uint32_t>(volume_.load());
        ring_->playing = playing_.load() ? 1U : 0U;
        if (track_.load() != currentTrack_) {   // one track for now: a new selection starts it again
            currentTrack_ = track_.load();
            position_ = 0U;
        }
        if (playing_.load() && ((ring_->head - ring_->tail) <= kAheadBytes)) {
            for (std::size_t i = 0U; i < kBlockBytes;) {   // take one block, looping at the end of the track
                const std::size_t n = std::min(pcm_.size() - position_, kBlockBytes - i);
                std::memcpy(&block[i], &pcm_[position_], n);
                i += n;
                position_ += n;
                if (position_ >= pcm_.size()) {
                    position_ = 0U;
                }
            }
            const std::uint64_t head = ring_->head;
            for (std::size_t o = 0U; o < kBlockBytes; o += kUnitBytes) {
                std::memcpy(&ring_->pcm[(head + o) % SHM_AUDIO_CAP], &block[o], kUnitBytes);
            }
            std::atomic_thread_fence(std::memory_order_seq_cst);
            ring_->head = head + kBlockBytes;   // published only after the data is in
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
}

}  // namespace sdv::guest
