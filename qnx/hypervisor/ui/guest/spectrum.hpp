/* The music application's visualiser takes its bars from the sound itself (docs/studies/S11, S13; C++17). SpectrumAnalyser turns the 16-bit PCM
 * that the audio player writes into kSpectrumBands levels between 0 and 1: a Hann-windowed FFT over the last 2048 mono samples, the power
 * of the bins grouped into bands spaced evenly on a logarithmic frequency scale (60 Hz up to 16 kHz), converted to decibels relative to full
 * scale and mapped to 0..1. No operating-system calls, so the same code runs in the guest and in the self test on the laptop. */
#ifndef SDV_GUEST_SPECTRUM_HPP
#define SDV_GUEST_SPECTRUM_HPP
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace sdv::ui {

constexpr int kSpectrumBands = 28;
using Spectrum = std::array<float, static_cast<std::size_t>(kSpectrumBands)>;

class SpectrumAnalyser {
public:
    /* Sample rate in Hz and channel count (1 or 2) of what analyse() is given. Call before analyse(); it can be called again for a new format. */
    void configure(std::uint32_t rate, std::uint32_t channels);

    /* `samples` is `frames` frames of interleaved 16-bit samples. Returns the levels for the last 2048 frames seen so far (the first call has
     * fewer, the missing ones count as silence). */
    Spectrum analyse(const std::int16_t* samples, std::size_t frames);

    /* The edges of band b in Hz (b = 0 .. kSpectrumBands), for the self test. */
    double bandEdgeHz(int band) const noexcept;

private:
    struct Range {
        std::size_t first{0U};   // first FFT bin of the band
        std::size_t last{1U};    // one past the last
        float tiltDb{0.0F};      // the correction that makes music's falling spectrum use all the bars
    };

    void fft();

    std::uint32_t rate_{44100U};
    std::uint32_t channels_{2U};
    std::vector<float> window_;          // Hann
    std::vector<float> history_;         // the last kWindow mono samples
    std::vector<float> re_;
    std::vector<float> im_;
    std::vector<float> cosTable_;
    std::vector<float> sinTable_;
    std::vector<std::size_t> reversed_;  // bit-reversed index
    std::array<Range, static_cast<std::size_t>(kSpectrumBands)> bands_{};
    std::array<double, static_cast<std::size_t>(kSpectrumBands) + 1U> edgesHz_{};
};

}  // namespace sdv::ui
#endif
