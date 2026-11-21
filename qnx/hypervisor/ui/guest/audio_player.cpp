/* See audio_player.hpp. */
#include "audio_player.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <vector>

namespace sdv::guest {

namespace {

constexpr std::size_t kBlockBytes = 4096U;     // bytes written per step, a multiple of 64
constexpr std::uint64_t kAheadBytes = 16384U;  // bytes kept queued ahead of the host (about 93 ms at 44.1 kHz stereo)
constexpr std::size_t kUnitBytes = 64U;
constexpr std::size_t kMaxAnalyses = 64U;      // about 1.5 s of blocks at 44.1 kHz; older ones are dropped

}  // namespace

AudioPlayer::~AudioPlayer()
{
    stop_ = true;
    if (thread_.joinable()) {
        thread_.join();
    }
}

bool AudioPlayer::start(shm_audio_ring* ring, const std::string& trackPath)
{
    source_ = openPcmSource(trackPath);   // says why on stderr if it cannot
    if (!source_) {
        return false;
    }
    ring_ = ring;
    ring->head = 0U;
    ring->tail = 0U;
    ring->playing = 0U;
    ring->volume = 0U;
    ring->underruns = 0U;
    ring->rate = source_->rate();
    ring->channels = source_->channels();
    ring->cap = SHM_AUDIO_CAP;
    std::atomic_thread_fence(std::memory_order_seq_cst);
    ring->magic = SHM_AUDIO_MAGIC;
    analyser_.configure(source_->rate(), source_->channels());
    thread_ = std::thread(&AudioPlayer::run, this);
    std::cout << "lx_audio: " << trackPath << ", " << source_->rate() << " Hz, " << source_->channels() << " channels" << std::endl;
    return true;
}

void AudioPlayer::set(bool playing, double volume, int track) noexcept
{
    const double v = (volume < 0.0) ? 0.0 : ((volume > 1.0) ? 100.0 : (volume * 100.0));
    volume_ = static_cast<int>(v + 0.5);
    track_ = track;
    playing_ = playing;
}

std::string AudioPlayer::kind() const
{
    std::ostringstream text;
    text << source_->kind() << ", " << std::fixed << std::setprecision(1) << (static_cast<double>(source_->rate()) / 1000.0) << " kHz, "
         << ((source_->channels() == 1U) ? "mono" : "stereo");
    return text.str();
}

ui::Spectrum AudioPlayer::spectrum(double delayMs)
{
    const std::lock_guard<std::mutex> lock(analysisLock_);
    if (!playing_.load()) {   // paused or closed: nothing is being heard soon
        analyses_.clear();
        shown_ = ui::Spectrum{};
        return shown_;
    }
    const auto now = std::chrono::steady_clock::now() - std::chrono::microseconds(static_cast<std::int64_t>(delayMs * 1000.0));
    while (!analyses_.empty() && (analyses_.front().audible <= now)) {
        shown_ = analyses_.front().levels;
        analyses_.pop_front();
    }
    return shown_;
}

void AudioPlayer::run()
{
    std::array<std::uint8_t, kBlockBytes> block{};
    std::vector<std::int16_t> samples(kBlockBytes / 2U);
    const double bytesPerSecond = static_cast<double>(source_->rate()) * 2.0 * static_cast<double>(source_->channels());
    while (!stop_) {
        ring_->volume = static_cast<std::uint32_t>(volume_.load());
        ring_->playing = playing_.load() ? 1U : 0U;
        if (track_.load() != currentTrack_) {   // one track for now: a new selection starts it again
            currentTrack_ = track_.load();
            source_->rewind();
        }
        if (playing_.load() && ((ring_->head - ring_->tail) <= kAheadBytes)) {
            source_->read(block.data(), kBlockBytes);   // one block; the source loops at the end of the track
            std::memcpy(samples.data(), block.data(), kBlockBytes);   // the guest is little endian, like the PCM format of the ring
            const ui::Spectrum levels = analyser_.analyse(samples.data(), kBlockBytes / (2U * source_->channels()));
            const std::uint64_t head = ring_->head;
            const std::uint64_t tail = ring_->tail;
            const double queuedSeconds = (head >= tail) ? (static_cast<double>(std::min<std::uint64_t>(head - tail, SHM_AUDIO_CAP)) / bytesPerSecond) : 0.0;
            {
                const std::lock_guard<std::mutex> lock(analysisLock_);
                analyses_.push_back({std::chrono::steady_clock::now() + std::chrono::microseconds(static_cast<std::int64_t>(queuedSeconds * 1.0e6)), levels});
                while (analyses_.size() > kMaxAnalyses) {
                    analyses_.pop_front();
                }
            }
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
