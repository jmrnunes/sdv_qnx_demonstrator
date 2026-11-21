/* See spectrum.hpp. */
#include "spectrum.hpp"

#include <algorithm>
#include <cmath>

namespace sdv::ui {

namespace {

constexpr std::size_t kWindow = 2048U;        // FFT size, a power of two
constexpr double kLowestHz = 60.0;
constexpr double kHighestHz = 16000.0;
constexpr float kPi = 3.14159265358979F;
// The mapping of the band level (decibels relative to full scale) to 0..1, and the tilt that raises the higher bands: music has much
// more energy at low frequencies, and without a tilt the right half of the bars would hardly move. Values chosen with the
// self test on the real track (S13).
constexpr float kFloorDb = -60.0F;
constexpr float kCeilDb = -8.0F;
constexpr float kTiltDbPerOctave = 6.0F;
constexpr double kTiltReferenceHz = 200.0;

}  // namespace

void SpectrumAnalyser::configure(std::uint32_t rate, std::uint32_t channels)
{
    rate_ = (rate > 0U) ? rate : 44100U;
    channels_ = (channels == 1U) ? 1U : 2U;
    window_.resize(kWindow);
    history_.assign(kWindow, 0.0F);
    re_.assign(kWindow, 0.0F);
    im_.assign(kWindow, 0.0F);
    cosTable_.resize(kWindow / 2U);
    sinTable_.resize(kWindow / 2U);
    reversed_.resize(kWindow);
    for (std::size_t i = 0U; i < kWindow; ++i) {
        window_[i] = 0.5F - (0.5F * std::cos((2.0F * kPi * static_cast<float>(i)) / static_cast<float>(kWindow)));
    }
    for (std::size_t i = 0U; i < (kWindow / 2U); ++i) {
        const float angle = (-2.0F * kPi * static_cast<float>(i)) / static_cast<float>(kWindow);
        cosTable_[i] = std::cos(angle);
        sinTable_[i] = std::sin(angle);
    }
    std::size_t bits = 0U;
    while ((static_cast<std::size_t>(1U) << bits) < kWindow) {
        ++bits;
    }
    for (std::size_t i = 0U; i < kWindow; ++i) {
        std::size_t r = 0U;
        for (std::size_t b = 0U; b < bits; ++b) {
            r |= ((i >> b) & 1U) << (bits - 1U - b);
        }
        reversed_[i] = r;
    }
    // Band edges evenly spaced on a log scale; each band has at least one bin (the lowest bands are narrower than a bin at this size,
    // so neighbouring low bars can show the same bin).
    const double highest = std::min(kHighestHz, 0.45 * static_cast<double>(rate_));
    const double binHz = static_cast<double>(rate_) / static_cast<double>(kWindow);
    for (std::size_t b = 0U; b <= static_cast<std::size_t>(kSpectrumBands); ++b) {
        edgesHz_[b] = kLowestHz * std::pow(highest / kLowestHz, static_cast<double>(b) / static_cast<double>(kSpectrumBands));
    }
    for (std::size_t b = 0U; b < static_cast<std::size_t>(kSpectrumBands); ++b) {
        const std::size_t first = std::max<std::size_t>(1U, static_cast<std::size_t>(std::lround(edgesHz_[b] / binHz)));
        const std::size_t last = std::min<std::size_t>(kWindow / 2U, std::max(first + 1U, static_cast<std::size_t>(std::lround(edgesHz_[b + 1U] / binHz))));
        bands_[b].first = std::min(first, (kWindow / 2U) - 1U);
        bands_[b].last = std::max(last, bands_[b].first + 1U);
        const double centre = std::sqrt(edgesHz_[b] * edgesHz_[b + 1U]);
        bands_[b].tiltDb = kTiltDbPerOctave * static_cast<float>(std::log2(centre / kTiltReferenceHz));
    }
}

double SpectrumAnalyser::bandEdgeHz(int band) const noexcept
{
    return edgesHz_[static_cast<std::size_t>(std::clamp(band, 0, kSpectrumBands))];
}

/* In-place radix-2 FFT of re_ + i im_. */
void SpectrumAnalyser::fft()
{
    for (std::size_t i = 0U; i < kWindow; ++i) {
        const std::size_t j = reversed_[i];
        if (j > i) {
            std::swap(re_[i], re_[j]);
            std::swap(im_[i], im_[j]);
        }
    }
    for (std::size_t size = 2U; size <= kWindow; size *= 2U) {
        const std::size_t half = size / 2U;
        const std::size_t step = kWindow / size;
        for (std::size_t start = 0U; start < kWindow; start += size) {
            for (std::size_t k = 0U; k < half; ++k) {
                const float wr = cosTable_[k * step];
                const float wi = sinTable_[k * step];
                const std::size_t a = start + k;
                const std::size_t b = a + half;
                const float tr = (re_[b] * wr) - (im_[b] * wi);
                const float ti = (re_[b] * wi) + (im_[b] * wr);
                re_[b] = re_[a] - tr;
                im_[b] = im_[a] - ti;
                re_[a] += tr;
                im_[a] += ti;
            }
        }
    }
}

Spectrum SpectrumAnalyser::analyse(const std::int16_t* samples, std::size_t frames)
{
    const std::size_t keep = (frames >= kWindow) ? 0U : (kWindow - frames);   // old samples that stay
    if (keep > 0U) {
        std::copy(history_.begin() + static_cast<std::ptrdiff_t>(kWindow - keep), history_.end(), history_.begin());
    }
    const std::size_t used = std::min(frames, kWindow);                       // newest frames that fit
    const std::size_t skip = frames - used;
    for (std::size_t i = 0U; i < used; ++i) {
        const std::size_t at = (skip + i) * channels_;
        float mono = static_cast<float>(samples[at]);
        if (channels_ == 2U) {
            mono = 0.5F * (mono + static_cast<float>(samples[at + 1U]));
        }
        history_[keep + i] = mono / 32768.0F;
    }
    for (std::size_t i = 0U; i < kWindow; ++i) {
        re_[i] = history_[i] * window_[i];
        im_[i] = 0.0F;
    }
    fft();
    // A full-scale sine has |X| = N/4 after the Hann window, which makes 0 dB; a band's level is the mean power of its bins.
    constexpr float norm = 4.0F / static_cast<float>(kWindow);
    Spectrum out{};
    for (std::size_t b = 0U; b < static_cast<std::size_t>(kSpectrumBands); ++b) {
        float power = 0.0F;
        for (std::size_t k = bands_[b].first; k < bands_[b].last; ++k) {
            power += (re_[k] * re_[k]) + (im_[k] * im_[k]);
        }
        power = (power / static_cast<float>(bands_[b].last - bands_[b].first)) * norm * norm;
        const float db = (10.0F * std::log10(power + 1.0e-12F)) + bands_[b].tiltDb;
        out[b] = std::clamp((db - kFloorDb) / (kCeilDb - kFloorDb), 0.0F, 1.0F);
    }
    return out;
}

}  // namespace sdv::ui
